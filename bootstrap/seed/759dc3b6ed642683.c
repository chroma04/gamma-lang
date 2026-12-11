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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; void * f1; } gm_t22qobfhrnoif;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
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
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
_Static_assert(sizeof(gm_t22qobfhrnoif) == 16 && _Alignof(gm_t22qobfhrnoif) == 8 && offsetof(gm_t22qobfhrnoif, f0) == 0 && offsetof(gm_t22qobfhrnoif, f1) == 8, "layout of `(i: usize, x: ^Pat)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_tl874t2atnlh3 f0; uint32_t f1; uint8_t f2; uint8_t pe[3]; } gm_t3u9hrtrhq8ch;
typedef struct { gm_b16_8 f0; gm_tf5srh4mp4b3i f1; gm_b16_8 f2; } gm_t5nari8e8p9vm;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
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
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tg7vhj0u1ia0c;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; } gm_thognv9odov03;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t pe[5]; } gm_tjj52lfbd8c7h;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tllos8achgacq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tqirj3ij6h0r0;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; union { gm_tqs5p4n2tq19v v0; } f1; } gm_tspaqmk183cri;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_tl874t2atnlh3 f4; uint8_t f5; uint8_t pe[3]; } gm_ttdo9s41hoeoa;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
typedef struct { gm_tf5srh4mp4b3i f0; gm_b16_8 f1; uint64_t f2; void * f3; } gm_tvmb861t99i52;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
_Static_assert(sizeof(gm_t3u9hrtrhq8ch) == 20 && _Alignof(gm_t3u9hrtrhq8ch) == 4 && offsetof(gm_t3u9hrtrhq8ch, f0) == 0 && offsetof(gm_t3u9hrtrhq8ch, f1) == 12 && offsetof(gm_t3u9hrtrhq8ch, f2) == 16, "layout of `Held`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
typedef struct { gm_tqirj3ij6h0r0 f0; gm_tqirj3ij6h0r0 f1; } gm_t5dajn7de3crl;
_Static_assert(sizeof(gm_t5nari8e8p9vm) == 48 && _Alignof(gm_t5nari8e8p9vm) == 8 && offsetof(gm_t5nari8e8p9vm, f0) == 0 && offsetof(gm_t5nari8e8p9vm, f1) == 16 && offsetof(gm_t5nari8e8p9vm, f2) == 32, "layout of `DvLoc`");
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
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
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; uint8_t f2; uint8_t p3[7]; gm_tqirj3ij6h0r0 f3; gm_tqirj3ij6h0r0 f4; gm_trqfvmjtt4sij f5; } gm_tbru0016hm4f3;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { uint64_t f0; gm_tf1bjg81u0glv f1; } gm_td38of7a349nj;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; } gm_td7pkamr64l0c;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(i: usize, x: string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tg7vhj0u1ia0c) == 40 && _Alignof(gm_tg7vhj0u1ia0c) == 8 && offsetof(gm_tg7vhj0u1ia0c, f0) == 0 && offsetof(gm_tg7vhj0u1ia0c, f1) == 16 && offsetof(gm_tg7vhj0u1ia0c, f2) == 32, "layout of `DvSummary`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thognv9odov03) == 40 && _Alignof(gm_thognv9odov03) == 8 && offsetof(gm_thognv9odov03, f0) == 0 && offsetof(gm_thognv9odov03, f1) == 8 && offsetof(gm_thognv9odov03, f2) == 24, "layout of `ForeignFn`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjj52lfbd8c7h) == 40 && _Alignof(gm_tjj52lfbd8c7h) == 8 && offsetof(gm_tjj52lfbd8c7h, f0) == 0 && offsetof(gm_tjj52lfbd8c7h, f1) == 16 && offsetof(gm_tjj52lfbd8c7h, f2) == 32 && offsetof(gm_tjj52lfbd8c7h, f3) == 33 && offsetof(gm_tjj52lfbd8c7h, f4) == 34, "layout of `DvScan`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { void * f0; void * f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; uint8_t f9; uint8_t p10[7]; void * f10; uint8_t f11; uint8_t p12[7]; gm_tqirj3ij6h0r0 f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; uint8_t f15; uint8_t p16[7]; gm_b16_8 f16; gm_tg7vhj0u1ia0c f17; gm_trqfvmjtt4sij f18; } gm_tl2f45q9s1ud9;
_Static_assert(sizeof(gm_tllos8achgacq) == 64 && _Alignof(gm_tllos8achgacq) == 8 && offsetof(gm_tllos8achgacq, f0) == 0 && offsetof(gm_tllos8achgacq, f1) == 16 && offsetof(gm_tllos8achgacq, f2) == 32 && offsetof(gm_tllos8achgacq, f3) == 48, "layout of `DvError`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tqirj3ij6h0r0) == 32 && _Alignof(gm_tqirj3ij6h0r0) == 8 && offsetof(gm_tqirj3ij6h0r0, f0) == 0 && offsetof(gm_tqirj3ij6h0r0, f1) == 8 && offsetof(gm_tqirj3ij6h0r0, f2) == 24, "layout of `Slot(string, bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tspaqmk183cri) == 3 && _Alignof(gm_tspaqmk183cri) == 1 && offsetof(gm_tspaqmk183cri, f0) == 0 && offsetof(gm_tspaqmk183cri, f1) == 1, "layout of `DvExit`");
_Static_assert(sizeof(gm_ttdo9s41hoeoa) == 80 && _Alignof(gm_ttdo9s41hoeoa) == 8 && offsetof(gm_ttdo9s41hoeoa, f0) == 0 && offsetof(gm_ttdo9s41hoeoa, f1) == 16 && offsetof(gm_ttdo9s41hoeoa, f2) == 32 && offsetof(gm_ttdo9s41hoeoa, f3) == 48 && offsetof(gm_ttdo9s41hoeoa, f4) == 64 && offsetof(gm_ttdo9s41hoeoa, f5) == 76, "layout of `DvFinding`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
typedef struct { uint64_t f0; gm_tmb01slovb6mb f1; } gm_tv6kfc58ckdtk;
_Static_assert(sizeof(gm_tvmb861t99i52) == 48 && _Alignof(gm_tvmb861t99i52) == 8 && offsetof(gm_tvmb861t99i52, f0) == 0 && offsetof(gm_tvmb861t99i52, f1) == 16 && offsetof(gm_tvmb861t99i52, f2) == 32 && offsetof(gm_tvmb861t99i52, f3) == 40, "layout of `DvContract`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t5dajn7de3crl) == 64 && _Alignof(gm_t5dajn7de3crl) == 8 && offsetof(gm_t5dajn7de3crl, f0) == 0 && offsetof(gm_t5dajn7de3crl, f1) == 32, "layout of `(pass: DvState, fail: DvState)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tbru0016hm4f3) == 128 && _Alignof(gm_tbru0016hm4f3) == 8 && offsetof(gm_tbru0016hm4f3, f0) == 0 && offsetof(gm_tbru0016hm4f3, f1) == 8 && offsetof(gm_tbru0016hm4f3, f2) == 16 && offsetof(gm_tbru0016hm4f3, f3) == 24 && offsetof(gm_tbru0016hm4f3, f4) == 56 && offsetof(gm_tbru0016hm4f3, f5) == 88, "layout of `DvLoop`");
_Static_assert(sizeof(gm_td38of7a349nj) == 32 && _Alignof(gm_td38of7a349nj) == 8 && offsetof(gm_td38of7a349nj, f0) == 0 && offsetof(gm_td38of7a349nj, f1) == 8, "layout of `(i: usize, x: IterPre)`");
_Static_assert(sizeof(gm_td7pkamr64l0c) == 80 && _Alignof(gm_td7pkamr64l0c) == 8 && offsetof(gm_td7pkamr64l0c, f0) == 0 && offsetof(gm_td7pkamr64l0c, f1) == 40, "layout of `(q: List(u32), r: List(u32))`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(i: usize, x: ParamInfo)`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint8_t p3[4]; gm_ttu09lij36f8c f3; uint8_t f4; uint8_t pe[7]; } gm_tj0ci0orfvb0u;
_Static_assert(sizeof(gm_tl2f45q9s1ud9) == 456 && _Alignof(gm_tl2f45q9s1ud9) == 8 && offsetof(gm_tl2f45q9s1ud9, f0) == 0 && offsetof(gm_tl2f45q9s1ud9, f1) == 8 && offsetof(gm_tl2f45q9s1ud9, f2) == 16 && offsetof(gm_tl2f45q9s1ud9, f3) == 24 && offsetof(gm_tl2f45q9s1ud9, f4) == 40 && offsetof(gm_tl2f45q9s1ud9, f5) == 56 && offsetof(gm_tl2f45q9s1ud9, f6) == 96 && offsetof(gm_tl2f45q9s1ud9, f7) == 136 && offsetof(gm_tl2f45q9s1ud9, f8) == 176 && offsetof(gm_tl2f45q9s1ud9, f9) == 216 && offsetof(gm_tl2f45q9s1ud9, f10) == 224 && offsetof(gm_tl2f45q9s1ud9, f11) == 232 && offsetof(gm_tl2f45q9s1ud9, f12) == 240 && offsetof(gm_tl2f45q9s1ud9, f13) == 272 && offsetof(gm_tl2f45q9s1ud9, f14) == 312 && offsetof(gm_tl2f45q9s1ud9, f15) == 352 && offsetof(gm_tl2f45q9s1ud9, f16) == 360 && offsetof(gm_tl2f45q9s1ud9, f17) == 376 && offsetof(gm_tl2f45q9s1ud9, f18) == 416, "layout of `DvWalk`");
typedef struct { gm_td7pkamr64l0c f0; uint8_t f1; uint8_t pe[7]; } gm_tq5ukvv3h57pl;
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_tbru0016hm4f3 f0; uint8_t f1; uint8_t pe[7]; } gm_tsvu5eek2lp0f;
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
_Static_assert(sizeof(gm_tv6kfc58ckdtk) == 48 && _Alignof(gm_tv6kfc58ckdtk) == 8 && offsetof(gm_tv6kfc58ckdtk, f0) == 0 && offsetof(gm_tv6kfc58ckdtk, f1) == 8, "layout of `(i: usize, x: LocalDecl)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tj0ci0orfvb0u f2; } gm_t1gm0d09su5rk;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
typedef struct { uint64_t f0; gm_tj0ci0orfvb0u f1; } gm_tb770k8naoe7c;
_Static_assert(sizeof(gm_tj0ci0orfvb0u) == 72 && _Alignof(gm_tj0ci0orfvb0u) == 8 && offsetof(gm_tj0ci0orfvb0u, f0) == 0 && offsetof(gm_tj0ci0orfvb0u, f1) == 12 && offsetof(gm_tj0ci0orfvb0u, f2) == 16 && offsetof(gm_tj0ci0orfvb0u, f3) == 24 && offsetof(gm_tj0ci0orfvb0u, f4) == 64, "layout of `DvKill`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tq5ukvv3h57pl) == 88 && _Alignof(gm_tq5ukvv3h57pl) == 8 && offsetof(gm_tq5ukvv3h57pl, f0) == 0 && offsetof(gm_tq5ukvv3h57pl, f1) == 80, "layout of `?DvScope`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_tsvu5eek2lp0f) == 136 && _Alignof(gm_tsvu5eek2lp0f) == 8 && offsetof(gm_tsvu5eek2lp0f, f0) == 0 && offsetof(gm_tsvu5eek2lp0f, f1) == 128, "layout of `?DvLoop`");
typedef struct { gm_tj0ci0orfvb0u f0; uint8_t f1; uint8_t pe[7]; } gm_ttm6jath7u5a6;
_Static_assert(sizeof(gm_t1gm0d09su5rk) == 96 && _Alignof(gm_t1gm0d09su5rk) == 8 && offsetof(gm_t1gm0d09su5rk, f0) == 0 && offsetof(gm_t1gm0d09su5rk, f1) == 16 && offsetof(gm_t1gm0d09su5rk, f2) == 24, "layout of `DvFact`");
_Static_assert(sizeof(gm_tb770k8naoe7c) == 80 && _Alignof(gm_tb770k8naoe7c) == 8 && offsetof(gm_tb770k8naoe7c, f0) == 0 && offsetof(gm_tb770k8naoe7c, f1) == 8, "layout of `DvLogged`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_ttm6jath7u5a6) == 80 && _Alignof(gm_ttm6jath7u5a6) == 8 && offsetof(gm_ttm6jath7u5a6, f0) == 0 && offsetof(gm_ttm6jath7u5a6, f1) == 72, "layout of `?DvKill`");
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_adt_name_h7mjik7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_check_dead_values_26sda9g {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* errors */
    gm_tjj52lfbd8c7h l6; /* scan */
    gm_tl2f45q9s1ud9 l7; /* w */
    gm_trqfvmjtt4sij l8; /* seen */
    gm_tllos8achgacq l11; /* e */
    gm_t4gut2c9fj1kt l12; /* d */
    gm_b0_1 ret;
};
struct gm_fr_dv_allocates_lmho7ge {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_ancestor_v1p31o8 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_dv_arg_ho7oghn {
    gm_frame h;
    gm_t5nari8e8p9vm l6; /* loc */
    gm_t5nari8e8p9vm ret;
};
struct gm_fr_dv_assign_uj2e6nd {
    gm_frame h;
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_bare_5ldso5e {
    gm_frame h;
    void * ret;
};
struct gm_fr_dv_bind_spmohq8 {
    gm_frame h;
    void * l0; /* w */
    gm_tqirj3ij6h0r0 l4; /* st */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_block_pt8cvuf {
    gm_frame h;
    gm_t5nari8e8p9vm l23; /* loc */
    gm_trqfvmjtt4sij l42; /* leaves */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_call_fdfjnhr {
    gm_frame h;
    gm_tvmb861t99i52 l7; /* k */
    gm_t5nari8e8p9vm l24; /* loc */
    gm_trqfvmjtt4sij l27; /* path */
    gm_trqfvmjtt4sij l38; /* path */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_check_leaves_kgt1i86 {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* held */
    gm_ttm6jath7u5a6 l7; /* found */
    gm_tb770k8naoe7c l13; /* x */
    gm_tj0ci0orfvb0u l14; /* why */
    gm_b0_1 ret;
};
struct gm_fr_dv_cond_v62q81n {
    gm_frame h;
    gm_t5dajn7de3crl ret;
};
struct gm_fr_dv_contract_unqgt56 {
    gm_frame h;
    gm_tvmb861t99i52 l3; /* out */
    gm_t5v0c8ia6a5mo l8; /* p */
    gm_tvmb861t99i52 ret;
};
struct gm_fr_dv_declare_sre3n63 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_dv_declared_inval_laje1uj {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_t5v0c8ia6a5mo l6; /* p */
    gm_thognv9odov03 l9; /* q */
    gm_b16_8 ret;
};
struct gm_fr_dv_exact_j55sbec {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_dv_exact_root_ku4sa2a {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_dv_expr_6g5847r {
    gm_frame h;
    void * l0; /* w */
    gm_tqirj3ij6h0r0 l4; /* st */
    gm_tsth9qu1dv0g3 l35; /* callee */
    gm_t5nari8e8p9vm l54; /* loc */
    gm_trqfvmjtt4sij l70; /* ll */
    gm_t5dajn7de3crl l79; /* r */
    gm_t710lsrq1m8gk l96; /* l */
    gm_t710lsrq1m8gk l97; /* x */
    gm_trqfvmjtt4sij l106; /* owned */
    gm_tbru0016hm4f3 l113; /* top */
    gm_trqfvmjtt4sij l116; /* leaves */
    gm_trqfvmjtt4sij l121; /* leaves */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_forget_assigned_ieqr833 {
    gm_frame h;
    void * l0; /* w */
    gm_tqirj3ij6h0r0 l3; /* st */
    gm_t710lsrq1m8gk l6; /* x */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_forget_r56nvhf {
    gm_frame h;
    gm_t1gm0d09su5rk l7; /* f */
    gm_trqfvmjtt4sij l12; /* kept */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_freed_snfc04u {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_frees_pp4nfs6 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_fresh_27hvp75 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_dv_inexact_gg1p973 {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_inter_30896h5 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_inval_text_vdd29fa {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_thognv9odov03 l5; /* q */
    gm_b16_8 ret;
};
struct gm_fr_dv_is_allocator_bs4h227 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_is_exact_tmhdsbq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_is_owned_0t91hdo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_join_k22s4ur {
    gm_frame h;
    gm_t1gm0d09su5rk l6; /* fa */
    gm_t1gm0d09su5rk l7; /* fb */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_jump_nssacsf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_dv_kill_cu5foc1 {
    gm_frame h;
    gm_tj0ci0orfvb0u l3; /* why */
    gm_t1gm0d09su5rk l11; /* f */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_kill_label_7vk6mov {
    gm_frame h;
    gm_tj0ci0orfvb0u l1; /* why */
    gm_b16_8 ret;
};
struct gm_fr_dv_leaf_r78ejok {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_dv_leave_1818jld {
    gm_frame h;
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_leave_one_foiufvd {
    gm_frame h;
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_local_hgv746c {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_dv_local_of_0ob1arj {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_dv_locate_auhkc9n {
    gm_frame h;
    gm_t5nari8e8p9vm l7; /* b */
    gm_trqfvmjtt4sij l8; /* path */
    gm_t5nari8e8p9vm ret;
};
struct gm_fr_dv_loop_8lcks0v {
    gm_frame h;
    gm_t710lsrq1m8gk l1; /* l */
    gm_t5dajn7de3crl l7; /* r */
    gm_tbru0016hm4f3 l9; /* top */
    gm_tqirj3ij6h0r0 ret;
};
struct gm_fr_dv_must_5r0vlrh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_dv_named_fpdegd8 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_names_local_c73alim {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_one_pe4rln6 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_own_d8ld1g0 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_dv_owned_at_gjbdejg {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_dv_owned_below_c6hkk3m {
    gm_frame h;
    gm_t5nari8e8p9vm l1; /* loc */
    gm_b16_8 ret;
};
struct gm_fr_dv_owned_id_kat185r {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_dv_owned_under_b0d8s2n {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_param_k55mc8m {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_dv_param_name_71qd3qp {
    gm_frame h;
    gm_t5v0c8ia6a5mo l5; /* p */
    gm_b16_8 ret;
};
struct gm_fr_dv_place_uhntgn1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_dv_points_into_3b4li4a {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_ptrish_e8g348i {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_read_jr5vj00 {
    gm_frame h;
    gm_t1gm0d09su5rk l4; /* f */
    gm_b0_1 ret;
};
struct gm_fr_dv_report_1o1rklt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_dv_same_m9o7lnn {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_same_set_3d5edhg {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_scan_arg_1jof8hk {
    gm_frame h;
    void * l0; /* s */
    void * l2; /* out */
    gm_b0_1 ret;
};
struct gm_fr_dv_scan_expr_bapnqta {
    gm_frame h;
    void * l0; /* s */
    void * l2; /* out */
    gm_tsth9qu1dv0g3 l12; /* callee */
    gm_tvmb861t99i52 l17; /* k */
    gm_b0_1 ret;
};
struct gm_fr_dv_scan_oh6757d {
    gm_frame h;
    gm_tjj52lfbd8c7h l4; /* out */
    gm_tmb01slovb6mb l8; /* l */
    gm_tmb01slovb6mb l13; /* l */
    gm_tjj52lfbd8c7h ret;
};
struct gm_fr_dv_scope_of_ie7t5o5 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_dv_subset_b73dr8c {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dv_template_7a1e1ms {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_dv_token_tp78otl {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_dv_union_h8e7je5 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_upvar_assigns_s2aqro2 {
    gm_frame h;
    void * l0; /* s */
    uint64_t l1; /* j */
    gm_b16_8 l3; /* out */
    gm_closure l4; /* mark */
    gm_t710lsrq1m8gk l9; /* x */
    gm_b0_1 ret;
};
struct gm_fr_dv_upvar_root_3srnicj {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_dv_upvar_writes_2783q4v {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_value_l5vht6r {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* leaves */
    gm_b16_8 ret;
};
struct gm_fr_dv_walk_body_54ku5mu {
    gm_frame h;
    gm_tjj52lfbd8c7h l2; /* scan */
    gm_tl2f45q9s1ud9 l6; /* w */
    gm_trqfvmjtt4sij l8; /* facts */
    gm_trqfvmjtt4sij l15; /* leaves */
    gm_tl2f45q9s1ud9 ret;
};
struct gm_fr_dv_whole_7vjpktg {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dv_without_outlived_7f3manl {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* held */
    gm_trqfvmjtt4sij l6; /* drop */
    gm_trqfvmjtt4sij l11; /* kept */
    gm_b16_8 ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_53pnvls {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5t0gmcc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6amj79h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7kgdlk1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_cd3tuvg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fdjr8ki {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g6vsdcn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hnufvkq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_i0ticdn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jbu9fo3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jd3ua0g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_phshrum {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qmvfcs2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rmvvsvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tta3fht {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_m02qla0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_ua6flvk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_2nn2gc3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_5ltjs9t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_5o9j3vf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_79pdi7k {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_i5atrhl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ko4v3nr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ui9jb42 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_0jd2rfq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_202lhic {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2068mj7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5liq8re {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_76r9pev {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_91p2vd2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_baob0pv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c41jmdl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c79chbu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_faehmr0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h4jcodi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mgucbq7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p3vnl30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rb3lu63 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u46o56u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uuncd9s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_1cqolga {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_1g0dcao {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7reejra {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ecrdldp {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_gl18gl1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hddcdrs {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_i5g1tv2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_iksr98r {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_mjdikm0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_q1ac2iq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_q9mqhsa {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_qro7sdc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_urufktd {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_rhi4b3r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_0i2d5kd {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_pop_duuo7tj {
    gm_frame h;
    gm_tbru0016hm4f3 l2; /* x */
    gm_tsvu5eek2lp0f ret;
};
struct gm_fr_pop_fkltajb {
    gm_frame h;
    gm_td7pkamr64l0c l2; /* x */
    gm_tq5ukvv3h57pl ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_1m5b57g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_4cfa0sl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_5fj4298 {
    gm_frame h;
    gm_tbru0016hm4f3 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7bg4m8o {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_828477r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_8one8c3 {
    gm_frame h;
    gm_tb770k8naoe7c l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_980e68v {
    gm_frame h;
    gm_tllos8achgacq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_bi2v8bv {
    gm_frame h;
    gm_ttdo9s41hoeoa l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_gvs1cja {
    gm_frame h;
    gm_t1gm0d09su5rk l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kiclmcn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_muti2k5 {
    gm_frame h;
    gm_td7pkamr64l0c l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_u2m2ar0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_u46i39f {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_37on176 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_anr8136 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_cvnrri9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_d3e9td5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ea9vbei {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_kp8g08c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_lpcfnq2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_p94b0bk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_q7kpg21 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_tl17i4a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_tt1ofl1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ulad2mk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_hanv2vc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmts_4h5i87r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_hb2ll8a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_ut568hj {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq454mmfkqbo(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_adt_name_h7mjik7(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_dead_values_26sda9g(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_d_held_nduio4j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_d_root_a9vujp4(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_dupe_41tmivs(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_dv_allocates_lmho7ge(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dv_ancestor_v1p31o8(void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_dv_arg_ho7oghn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_dv_assign_uj2e6nd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void * gm_f_dv_bare_5ldso5e(void * a0);
__attribute__((aligned(4))) void gm_f_dv_bind_spmohq8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_dv_block_pt8cvuf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_dv_call_fdfjnhr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, const void * a4, void * a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_check_leaves_kgt1i86(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) void gm_f_dv_cond_v62q81n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_dv_contract_unqgt56(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tvmb861t99i52 gm_f_dv_contract_unqgt56_c(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dv_declare_sre3n63(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_declared_inval_laje1uj(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_dv_exact_j55sbec(uint64_t a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_dv_exact_root_ku4sa2a(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dv_expr_6g5847r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_dv_forget_assigned_ieqr833(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_dv_forget_r56nvhf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_freed_snfc04u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_dv_frees_pp4nfs6(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_fresh_27hvp75(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_inexact_gg1p973(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_inter_30896h5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_inval_text_vdd29fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_dv_is_allocator_bs4h227(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_dv_is_exact_tmhdsbq(uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_dv_is_owned_0t91hdo(uint64_t a0);
__attribute__((aligned(4))) void gm_f_dv_join_k22s4ur(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_jump_nssacsf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_te9hrk0u35rev a1, const void * a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_dv_kill_cu5foc1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_kill_label_7vk6mov(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dv_leaf_r78ejok(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_dv_leave_1818jld(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, gm_tspaqmk183cri a3);
__attribute__((aligned(4))) void gm_f_dv_leave_one_foiufvd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, gm_tspaqmk183cri a3);
inline __attribute__((aligned(4))) uint64_t gm_f_dv_local_hgv746c(uint32_t a0);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dv_local_of_0ob1arj(uint64_t a0);
__attribute__((aligned(4))) void gm_f_dv_locate_auhkc9n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_dv_loop_8lcks0v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, void * a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_must_5r0vlrh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_dv_named_fpdegd8(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_dv_names_local_c73alim(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_note_kills_ti5qe4b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_note_place_n3m4bbk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_note_returned_mcpeefd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_one_pe4rln6(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint64_t gm_f_dv_own_d8ld1g0(uint32_t a0);
__attribute__((aligned(4))) uint64_t gm_f_dv_owned_at_gjbdejg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_owned_below_c6hkk3m(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_dv_owned_id_kat185r(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_owned_under_b0d8s2n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_dv_param_k55mc8m(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_param_name_71qd3qp(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_place_uhntgn1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_dv_points_into_3b4li4a(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_dv_ptrish_e8g348i(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_read_jr5vj00(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_report_1o1rklt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) uint8_t gm_f_dv_same_m9o7lnn(void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_dv_same_m9o7lnn_c(void * a0, gm_tqirj3ij6h0r0 a1, gm_tqirj3ij6h0r0 a2);
__attribute__((aligned(4))) uint8_t gm_f_dv_same_set_3d5edhg(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_dv_scan_arg_1jof8hk(void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_dv_scan_expr_bapnqta(void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_dv_scan_oh6757d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_dv_scope_of_ie7t5o5(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_dv_subset_b73dr8c(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_dv_template_7a1e1ms(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_dv_token_tp78otl(uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_union_h8e7je5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_upvar_assigns_s2aqro2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_t736djc66po0l gm_f_dv_upvar_root_3srnicj(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_upvar_writes_2783q4v(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_value_l5vht6r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_dv_walk_body_54ku5mu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, uint8_t a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_whole_7vjpktg(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_without_outlived_7f3manl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_53pnvls(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5t0gmcc(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6amj79h(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7kgdlk1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cd3tuvg(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fdjr8ki(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g6vsdcn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hnufvkq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jd3ua0g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_phshrum(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmvfcs2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rmvvsvu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tta3fht(void);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_m02qla0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ua6flvk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_2nn2gc3(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_5ltjs9t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_5o9j3vf(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_79pdi7k(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_i5atrhl(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ko4v3nr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ui9jb42(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0jd2rfq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_202lhic(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2068mj7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5liq8re(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_76r9pev(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_baob0pv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c41jmdl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c79chbu(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_faehmr0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgucbq7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rb3lu63(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u46o56u(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uuncd9s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) uint8_t gm_f_holds_pointer_1dahvp2(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_1cqolga(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1g0dcao(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7reejra(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ecrdldp(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_gl18gl1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hddcdrs(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_i5g1tv2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_iksr98r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mjdikm0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_q1ac2iq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_q9mqhsa(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qro7sdc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_6j075c3(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mark_rhi4b3r(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_0i2d5kd(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_duuo7tj(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_fkltajb(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1m5b57g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_4cfa0sl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_5fj4298(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7bg4m8o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgtub0v94d5u5 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_828477r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8one8c3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_980e68v(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bi2v8bv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gvs1cja(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_muti2k5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u2m2ar0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_37on176(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_anr8136(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvnrri9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_d3e9td5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ea9vbei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kp8g08c(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lpcfnq2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p94b0bk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tl17i4a(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tt1ofl1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ulad2mk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_root_local_jogho27(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_hanv2vc(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmts_4h5i87r(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_hb2ll8a(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_ut568hj(void * a0, uint64_t a1);
extern uint8_t gm_cdjioq0c058[16] __attribute__((aligned(8)));
extern uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern uint8_t gm_cokm16n19qb[16] __attribute__((aligned(8)));
extern uint8_t gm_cs1qbc2gaqs[16] __attribute__((aligned(8)));
extern uint8_t gm_k1576do9knb[40] __attribute__((aligned(8)));
extern uint8_t gm_k6tfgked4em[40] __attribute__((aligned(8)));
extern uint8_t gm_khjd6iih7d7[40] __attribute__((aligned(8)));
extern uint8_t gm_kj1lccicri4[40] __attribute__((aligned(8)));
extern uint8_t gm_knu5d21t86i[40] __attribute__((aligned(8)));
extern uint8_t gm_ksb8l8v94r8[40] __attribute__((aligned(8)));
extern uint8_t gm_kvf6k475sr8[40] __attribute__((aligned(8)));
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1fgdl7ip6gho[48];
extern const uint8_t gm_s1mlkucsf54h9[66];
extern const uint8_t gm_s1v98b8mab0uo[13];
extern const uint8_t gm_s24a8crr10uks[74];
extern const uint8_t gm_s4eilu97sooh1[10];
extern const uint8_t gm_s549ovfagm2jd[78];
extern const uint8_t gm_s6ufoan0a9t6u[11];
extern const uint8_t gm_s8gkio2134kd6[70];
extern const uint8_t gm_s9i6iljekpsu5[87];
extern const uint8_t gm_sbet19mvij5ct[138];
extern const uint8_t gm_sdrsmlr43jj0a[18];
extern const uint8_t gm_serjhblmoqpk4[15];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sgb0oed9c3voo[5];
extern const uint8_t gm_sgtas2136hsl5[36];
extern const uint8_t gm_shmevjhqofrf3[94];
extern const uint8_t gm_si864rafo584f[17];
extern const uint8_t gm_sivh46n0690a4[4];
extern const uint8_t gm_sk3ds49kbq6g1[81];
extern const uint8_t gm_sk4ro9m1bc5ck[98];
extern const uint8_t gm_sk8llgi7v27a5[127];
extern const uint8_t gm_sm5orhlj9roj4[73];
extern const uint8_t gm_snjpp7e9obf05[10];
extern const uint8_t gm_sp1h1hg79ru76[38];
extern const uint8_t gm_spjaqm9fsqshq[67];
extern const uint8_t gm_sqa5rf17c57e4[5];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcu88u81mgf56v[];
extern const uint8_t gm_srf9bvvbf4gso[5];
extern const uint8_t gm_srpbccplcv3s2[8];
extern const uint8_t gm_srv4cua6q51nq[5];
extern const uint8_t gm_stjcnmhlho5kn[41];
extern const uint8_t gm_suma2jmsqofqr[93];
extern const uint8_t gm_sv8h6uqv71uc1[13];
extern const uint8_t gm_svuaeu33bfvnq[110];
extern const gm_tmpl gm_tpl0hj8n522c0jr;
extern const gm_tmpl gm_tpl24akea6083ka;
extern const gm_tmpl gm_tpl3vt9nasckl6p;
extern const gm_tmpl gm_tpl4mruu7fp92bn;
extern const gm_tmpl gm_tpl5k9cbtln6m3f;
extern const gm_tmpl gm_tpl88ij4e6nvk4u;
extern const gm_tmpl gm_tpl90il9jd672g8;
extern const gm_tmpl gm_tpl9jjhckj7f3cl;
extern const gm_tmpl gm_tplaop1mt2b87qp;
extern const gm_tmpl gm_tplend28usp6tsd;
extern const gm_tmpl gm_tplf96v1giopohr;
extern const gm_tmpl gm_tpljubfenqh4454;
extern const gm_tmpl gm_tpllmseu8g0oa4p;
extern const gm_tmpl gm_tplqrq50fficqgg;
extern const gm_tmpl gm_tplsbqgr9k4itq0;
extern const gm_tmpl gm_tplvtbp1lqj0h61;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq454mmfkqbo(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 4) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) void * gm_f_dv_bare_5ldso5e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_bare_5ldso5e F;
    void * gm_l0; /* e */
    void * gm_l1; /* x */
    GM_STACK_CHECK(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)31ULL));
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = GM_LD(void *, (((((uint8_t *)t4) + 8) + 8) + 8));
            gm_l1 = t7;
            void * t8 = gm_l1;
            void * t9 = gm_f_dv_bare_5ldso5e(t8);
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t10 = gm_l0;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dv_declare_sre3n63(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_dv_declare_sre3n63 F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* l */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 56) + 8));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, (((uint8_t *)t5) + 56));
        uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 56) + 8));
        void * t8 = gm_l0;
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 56) + 8));
        uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 844, 36);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t12, t7, gm_srcu88u81mgf56v, 844, 27);
        void * t13 = (void *)(((uint8_t *)t6) + (uintptr_t)t12 * 80);
        uint32_t t14 = gm_l1;
        gm_b0_1 t15 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t13, t14);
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
inline __attribute__((aligned(4))) uint64_t gm_f_dv_exact_j55sbec(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_exact_j55sbec F;
    uint64_t gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 n3 = (unsigned __int128)((uint64_t)3ULL);
    if (n3 >= 64) gm_trap_shift((uint64_t)n3, "u64", gm_srcu88u81mgf56v, 41, 35);
    uint64_t r4 = (uint64_t)((uint64_t)t2 << (int)n3);
    bool o5 = (uint64_t)(r4 >> (int)n3) != t2;
    if (o5) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 41, 35);
    uint64_t t6 = r4;
    uint64_t t7 = (uint64_t)(t6 | ((uint64_t)5ULL));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_fresh_27hvp75(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_dv_fresh_27hvp75 F;
    void * gm_l0; /* w */
    void * gm_l1; /* e */
    GM_STACK_CHECK(&F, 150u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t4));
    uint8_t t6 = gm_f_dv_ptrish_e8g348i(t3, GM_CONV(gm_csguankko4lmhd, t5));
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        gm_b16_8 t8 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l1;
    uint64_t t11 = (uintptr_t)t10;
    uint64_t t12 = gm_f_dv_token_tp78otl(t11);
    gm_b16_8 t13 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_dv_is_exact_tmhdsbq(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_is_exact_tmhdsbq F;
    uint64_t gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)(t2 & ((uint64_t)7ULL));
    uint8_t t4 = ((t3 == ((uint64_t)5ULL)));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_dv_is_owned_0t91hdo(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_is_owned_0t91hdo F;
    uint64_t gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)(t2 & ((uint64_t)7ULL));
    uint8_t t4 = ((t3 == ((uint64_t)4ULL)));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dv_leaf_r78ejok(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_dv_leaf_r78ejok F;
    void * gm_l0; /* out */
    void * gm_l1; /* e */
    gm_b16_8 gm_l2; /* anchors */
    void * gm_l3; /* o */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l0)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
            gm_l3 = t5;
            void * t6 = gm_l3;
            void * t7 = gm_l1;
            gm_b16_8 t8 = gm_l2;
            gm_tkaapcii86udk t9;
            GM_ST(void *, ((uint8_t *)&t9 + 0), t7);
            GM_ST(gm_b16_8, ((uint8_t *)&t9 + 8), t8);
            gm_b0_1 t10 = gm_f_push_u2m2ar0((void *)NULL, cx, NULL, t6, &t9);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) uint64_t gm_f_dv_local_hgv746c(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_local_hgv746c F;
    uint32_t gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    unsigned __int128 n4 = (unsigned __int128)((uint64_t)3ULL);
    if (n4 >= 64) gm_trap_shift((uint64_t)n4, "u64", gm_srcu88u81mgf56v, 30, 34);
    uint64_t r5 = (uint64_t)((uint64_t)t3 << (int)n4);
    bool o6 = (uint64_t)(r5 >> (int)n4) != t3;
    if (o6) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 30, 34);
    uint64_t t7 = r5;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dv_local_of_0ob1arj(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_local_of_0ob1arj F;
    uint64_t gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 77u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)(t2 & ((uint64_t)7ULL));
    uint8_t t4 = (!(t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_t9805qtonbsag t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    uint64_t t6 = gm_l0;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)3ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srcu88u81mgf56v, 95, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint32_t t9 = (uint32_t)t8;
    gm_t9805qtonbsag t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t10), t9);
    ((uint8_t *)&t10)[4] = 1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_dv_named_fpdegd8(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_named_fpdegd8 F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK_SHALLOW(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1f440st4mnkp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(1));
    uint8_t t4 = gm_f_starts_with_6vvt01e(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        gm_l1 = ((uint8_t)1);
    } else {
        gm_b16_8 t6 = gm_l0;
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)gm_cs1qbc2gaqs));
        uint8_t t8 = (gm_eq0iqiubfm7e(((uint8_t *)&t6), ((uint8_t *)&t7)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_one_pe4rln6(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_dv_one_pe4rln6 F;
    uint64_t gm_l0; /* a */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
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
inline __attribute__((aligned(4))) uint64_t gm_f_dv_own_d8ld1g0(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_own_d8ld1g0 F;
    uint32_t gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    unsigned __int128 n4 = (unsigned __int128)((uint64_t)3ULL);
    if (n4 >= 64) gm_trap_shift((uint64_t)n4, "u64", gm_srcu88u81mgf56v, 36, 33);
    uint64_t r5 = (uint64_t)((uint64_t)t3 << (int)n4);
    bool o6 = (uint64_t)(r5 >> (int)n4) != t3;
    if (o6) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 36, 33);
    uint64_t t7 = r5;
    uint64_t t8 = (uint64_t)(t7 | ((uint64_t)3ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_owned_below_c6hkk3m(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_dv_owned_below_c6hkk3m F;
    void * gm_l0; /* w */
    uint64_t gm_l2; /* r */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = (uint8_t)(((((uint8_t *)a1) + 16))[8] != 0);
    if (t2) {
        uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
        gm_l2 = t3;
    } else {
        gm_b16_8 t4 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        F.ret = t5;
        goto gm_fret;
    }
    void * t6 = gm_l0;
    uint64_t t7 = gm_l2;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 32));
    gm_b16_8 t9 = gm_f_dv_owned_under_b0d8s2n((void *)NULL, cx, NULL, t6, t7, t8);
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
inline __attribute__((aligned(4))) uint64_t gm_f_dv_owned_id_kat185r(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_owned_id_kat185r F;
    uint64_t gm_l0; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    unsigned __int128 n4 = (unsigned __int128)((uint64_t)3ULL);
    if (n4 >= 64) gm_trap_shift((uint64_t)n4, "u64", gm_srcu88u81mgf56v, 38, 41);
    uint64_t r5 = (uint64_t)((uint64_t)t3 << (int)n4);
    bool o6 = (uint64_t)(r5 >> (int)n4) != t3;
    if (o6) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 38, 41);
    uint64_t t7 = r5;
    uint64_t t8 = (uint64_t)(t7 | ((uint64_t)4ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_dv_param_k55mc8m(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_param_k55mc8m F;
    uint32_t gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    unsigned __int128 n4 = (unsigned __int128)((uint64_t)3ULL);
    if (n4 >= 64) gm_trap_shift((uint64_t)n4, "u64", gm_srcu88u81mgf56v, 34, 35);
    uint64_t r5 = (uint64_t)((uint64_t)t3 << (int)n4);
    bool o6 = (uint64_t)(r5 >> (int)n4) != t3;
    if (o6) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 34, 35);
    uint64_t t7 = r5;
    uint64_t t8 = (uint64_t)(t7 | ((uint64_t)2ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_place_uhntgn1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_dv_place_uhntgn1 F;
    void * gm_l0; /* w */
    void * gm_l1; /* p */
    void * gm_l2; /* st */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t5nari8e8p9vm gm_l3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    void * t4 = gm_l2;
    gm_f_dv_locate_auhkc9n((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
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
inline __attribute__((aligned(4))) uint32_t gm_f_dv_template_7a1e1ms(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_template_7a1e1ms F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* c */
    gm_tiilmfd16v3fc gm_l2; /* inst */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 344));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 344) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcu88u81mgf56v, 1180, 13);
    uint8_t t6 = (uint8_t)((((((uint8_t *)t3) + (uintptr_t)t5 * 200) + 96))[24] != 0);
    if (t6) {
        memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t3) + (uintptr_t)t5 * 200) + 96), 24);
    } else {
        uint32_t t7 = gm_l1;
        F.ret = t7;
        goto gm_fret;
    }
    uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_dv_token_tp78otl(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_token_tp78otl F;
    uint64_t gm_l0; /* site */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    unsigned __int128 n4 = (unsigned __int128)((uint64_t)3ULL);
    if (n4 >= 64) gm_trap_shift((uint64_t)n4, "u64", gm_srcu88u81mgf56v, 32, 40);
    uint64_t r5 = (uint64_t)((uint64_t)t3 << (int)n4);
    bool o6 = (uint64_t)(r5 >> (int)n4) != t3;
    if (o6) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 32, 40);
    uint64_t t7 = r5;
    uint64_t t8 = (uint64_t)(t7 | ((uint64_t)1ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_value_l5vht6r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_dv_value_l5vht6r F;
    void * gm_l0; /* w */
    void * gm_l1; /* e */
    void * gm_l2; /* st */
    GM_STACK_CHECK(&F, 216u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_i5g1tv2((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = gm_l2;
        void * t4 = gm_l0;
        void * t5 = gm_l1;
        void * t6 = gm_l2;
        void * t7 = (void *)((uint8_t *)&F.l3);
        gm_tqirj3ij6h0r0 t8;
        gm_f_dv_expr_6g5847r((void *)&t8, (void *)NULL, cx, NULL, t4, t5, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)t6)), t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)t3), t8);
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    gm_b16_8 t11 = gm_f_dv_must_5r0vlrh((void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_whole_7vjpktg(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_dv_whole_7vjpktg F;
    uint64_t gm_l0; /* a */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = (void *)((uint8_t *)&F.l1);
    uint64_t t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l1);
    uint64_t t7 = gm_l0;
    uint64_t t8 = gm_f_dv_exact_j55sbec(t7);
    gm_b0_1 t9 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t6, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_53pnvls(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_53pnvls F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5t0gmcc(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_5t0gmcc F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6amj79h(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6amj79h F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7kgdlk1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7kgdlk1 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 96)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_84b0b46 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cd3tuvg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_cd3tuvg F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fdjr8ki(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fdjr8ki F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g6vsdcn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g6vsdcn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hnufvkq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hnufvkq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 20)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_i0ticdn F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jbu9fo3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jd3ua0g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jd3ua0g F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_phshrum(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_phshrum F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmvfcs2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qmvfcs2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 12)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rmvvsvu(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_rmvvsvu F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 64)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tta3fht(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tta3fht F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t15 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t15 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_m02qla0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_m02qla0 F;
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
        gm_b0_1 t15 = gm_f_regrow_tl17i4a((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 24);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ua6flvk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ua6flvk F;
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
        gm_b0_1 t15 = gm_f_regrow_p94b0bk((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 64)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 64);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_2nn2gc3(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_2nn2gc3 F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_forget_assigned_ieqr833 *)((&F.h)->up))->l0));
        void * t3 = gm_l0;
        gm_tqirj3ij6h0r0 t4;
        gm_f_dv_forget_assigned_ieqr833((void *)&t4, (void *)NULL, cx, NULL, t2, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&((struct gm_fr_dv_forget_assigned_ieqr833 *)((&F.h)->up))->l3)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&((struct gm_fr_dv_forget_assigned_ieqr833 *)((&F.h)->up))->l3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_5ltjs9t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_5ltjs9t F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_scan_expr_bapnqta *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_scan_expr_bapnqta *)((&F.h)->up))->l2));
    gm_f_dv_scan_expr_bapnqta(t2, t3, t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_5o9j3vf(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_5o9j3vf F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l0));
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l3));
    gm_b0_1 t6 = gm_f_dv_upvar_assigns_s2aqro2((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_79pdi7k(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_79pdi7k F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_scan_arg_1jof8hk *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_scan_arg_1jof8hk *)((&F.h)->up))->l2));
    gm_f_dv_scan_expr_bapnqta(t2, t3, t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_i5atrhl(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_i5atrhl F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_scan_arg_1jof8hk *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_scan_arg_1jof8hk *)((&F.h)->up))->l2));
    gm_f_dv_scan_expr_bapnqta(t2, t3, t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ko4v3nr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_ko4v3nr F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_expr_6g5847r *)((&F.h)->up))->l0));
        void * t3 = gm_l0;
        gm_tqirj3ij6h0r0 t4;
        gm_f_dv_expr_6g5847r((void *)&t4, (void *)NULL, cx, NULL, t2, t3, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&((struct gm_fr_dv_expr_6g5847r *)((&F.h)->up))->l4)), ((void *)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&((struct gm_fr_dv_expr_6g5847r *)((&F.h)->up))->l4), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ui9jb42(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_ui9jb42 F;
    void * gm_l0; /* q */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_bind_spmohq8 *)((&F.h)->up))->l0));
        void * t3 = gm_l0;
        gm_tqirj3ij6h0r0 t4 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&((struct gm_fr_dv_bind_spmohq8 *)((&F.h)->up))->l4));
        gm_b16_8 t5 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
        gm_tqirj3ij6h0r0 t7;
        gm_f_dv_bind_spmohq8((void *)&t7, (void *)NULL, cx, NULL, t2, &t4, t3, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&((struct gm_fr_dv_bind_spmohq8 *)((&F.h)->up))->l4), t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0jd2rfq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0jd2rfq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp1h1hg79ru76));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl88ij4e6nvk4u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_202lhic(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_202lhic F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svuaeu33bfvnq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(109));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0hj8n522c0jr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2068mj7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2068mj7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_serjhblmoqpk4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplend28usp6tsd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5liq8re(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5liq8re F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk3ds49kbq6g1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplaop1mt2b87qp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_76r9pev(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_76r9pev F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spjaqm9fsqshq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvtbp1lqj0h61), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_91p2vd2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_91p2vd2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1fgdl7ip6gho));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9jjhckj7f3cl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_baob0pv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_baob0pv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sm5orhlj9roj4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(72));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl90il9jd672g8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c41jmdl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_c41jmdl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbet19mvij5ct));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(137));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpllmseu8g0oa4p), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c79chbu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c79chbu F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgtas2136hsl5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqrq50fficqgg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_faehmr0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_faehmr0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk8llgi7v27a5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(126));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl24akea6083ka), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mgucbq7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mgucbq7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stjcnmhlho5kn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf96v1giopohr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p3vnl30(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p3vnl30 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s549ovfagm2jd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(77));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5k9cbtln6m3f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rb3lu63(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rb3lu63 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_suma2jmsqofqr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(92));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3vt9nasckl6p), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u46o56u(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u46o56u F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1mlkucsf54h9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4mruu7fp92bn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uuncd9s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_uuncd9s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s24a8crr10uks));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljubfenqh4454), t3);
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
inline __attribute__((aligned(4))) void gm_f_list_1cqolga(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1cqolga F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g6vsdcn();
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
inline __attribute__((aligned(4))) void gm_f_list_1g0dcao(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1g0dcao F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cd3tuvg();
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
inline __attribute__((aligned(4))) void gm_f_list_7reejra(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7reejra F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qmvfcs2();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_ecrdldp(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ecrdldp F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_53pnvls();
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
inline __attribute__((aligned(4))) void gm_f_list_gl18gl1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_gl18gl1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5t0gmcc();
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
inline __attribute__((aligned(4))) void gm_f_list_hddcdrs(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hddcdrs F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hnufvkq();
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
inline __attribute__((aligned(4))) void gm_f_list_i5g1tv2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_i5g1tv2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fdjr8ki();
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
inline __attribute__((aligned(4))) void gm_f_list_iksr98r(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_iksr98r F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_tta3fht();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_mjdikm0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mjdikm0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6amj79h();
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
inline __attribute__((aligned(4))) void gm_f_list_q1ac2iq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_q1ac2iq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_phshrum();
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
inline __attribute__((aligned(4))) void gm_f_list_q9mqhsa(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_q9mqhsa F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7kgdlk1();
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
inline __attribute__((aligned(4))) void gm_f_list_qro7sdc(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qro7sdc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rmvvsvu();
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
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_urufktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i0ticdn();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_0i2d5kd(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_0i2d5kd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* x */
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
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t7) + (uintptr_t)t12 * 16));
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
    gm_b16_8 t26 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t26);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_duuo7tj(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_duuo7tj F;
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
        memset(&(*(gm_tsvu5eek2lp0f *)gm_out), 0, sizeof (*(gm_tsvu5eek2lp0f *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 128), 128);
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
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 128)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t13), t24);
    {
        gm_tbru0016hm4f3 t25 = GM_LD(gm_tbru0016hm4f3, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsvu5eek2lp0f *)gm_out) + 129, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsvu5eek2lp0f *)gm_out) + 130, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsvu5eek2lp0f *)gm_out) + 132, 0);
        GM_ST(gm_tbru0016hm4f3, ((uint8_t *)&(*(gm_tsvu5eek2lp0f *)gm_out)), t25);
        ((uint8_t *)&(*(gm_tsvu5eek2lp0f *)gm_out))[128] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_fkltajb(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_fkltajb F;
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
        memset(&(*(gm_tq5ukvv3h57pl *)gm_out), 0, sizeof (*(gm_tq5ukvv3h57pl *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 80), 80);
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
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t13), t24);
    {
        gm_td7pkamr64l0c t25 = GM_LD(gm_td7pkamr64l0c, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tq5ukvv3h57pl *)gm_out) + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tq5ukvv3h57pl *)gm_out) + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tq5ukvv3h57pl *)gm_out) + 84, 0);
        GM_ST(gm_td7pkamr64l0c, ((uint8_t *)&(*(gm_tq5ukvv3h57pl *)gm_out)), t25);
        ((uint8_t *)&(*(gm_tq5ukvv3h57pl *)gm_out))[80] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    uint64_t t22 = r20;
    uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1m5b57g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_1m5b57g F;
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
        gm_b16_8 t9 = gm_f_empty_slice_53pnvls();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_lpcfnq2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_4cfa0sl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_4cfa0sl F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qmvfcs2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_d3e9td5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_5fj4298(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_5fj4298 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6amj79h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ea9vbei((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 128), ((uint8_t *)a1), 128);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7bg4m8o(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tgtub0v94d5u5 a1) {
    struct gm_fr_push_7bg4m8o F;
    void * gm_l0; /* l */
    gm_tgtub0v94d5u5 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_phshrum();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_anr8136((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tgtub0v94d5u5 t15 = gm_l1;
    GM_ST(gm_tgtub0v94d5u5, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_828477r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_828477r F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g6vsdcn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ulad2mk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8one8c3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8one8c3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_tta3fht();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tt1ofl1((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_980e68v(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_980e68v F;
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
        gm_b16_8 t9 = gm_f_empty_slice_rmvvsvu();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p94b0bk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bi2v8bv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bi2v8bv F;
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
        gm_b16_8 t9 = gm_f_empty_slice_cd3tuvg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_37on176((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_gvs1cja(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_gvs1cja F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7kgdlk1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kp8g08c((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)a1), 96);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_muti2k5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_muti2k5 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_5t0gmcc();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cvnrri9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u2m2ar0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u2m2ar0 F;
    void * gm_l0; /* l */
    gm_tkaapcii86udk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fdjr8ki();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tl17i4a((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u46i39f F;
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
        gm_b16_8 t9 = gm_f_empty_slice_i0ticdn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q7kpg21((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_37on176(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_37on176 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_anr8136(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_anr8136 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvnrri9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cvnrri9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_d3e9td5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_d3e9td5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ea9vbei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ea9vbei F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)128ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kp8g08c(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kp8g08c F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_lpcfnq2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_lpcfnq2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p94b0bk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p94b0bk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q7kpg21 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tl17i4a(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tl17i4a F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tt1ofl1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tt1ofl1 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ulad2mk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ulad2mk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_hanv2vc(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_with_hanv2vc F;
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
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    gm_b16_8 t10 = gm_l1;
    uint8_t t11 = (gm_eq454mmfkqbo(((uint8_t *)&t9), ((uint8_t *)&t10)));
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_hb2ll8a(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_hb2ll8a F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
inline __attribute__((aligned(4))) void gm_f_truncate_ut568hj(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_ut568hj F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_dead_values_26sda9g(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_dead_values_26sda9g F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l2; /* writes */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 911u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_qro7sdc((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t18;
    }
    void * t19 = gm_l0;
    gm_b16_8 t20 = gm_f_dv_upvar_writes_2783q4v((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t20;
    gm_l4 = ((uint64_t)0ULL);
    void * t21 = gm_l0;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 384) + 8));
    gm_l3 = t22;
    {
        for (;;) {
            uint64_t t23 = gm_l4;
            uint64_t t24 = gm_l3;
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t26 = gm_l4;
                        gm_l5 = t26;
                        void * t27 = gm_l0;
                        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 344));
                        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 344) + 8));
                        uint64_t t30 = gm_l5;
                        if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srcu88u81mgf56v, 248, 12);
                        {
                            {
                                uint8_t t31 = (uint8_t)((((((uint8_t *)t28) + (uintptr_t)t30 * 200) + 96))[24] != 0);
                                if (t31) {
                                    goto gm_lb7;
                                }
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 248, 12);
                        }
gm_lb6:;
                        uint8_t t32 = gm_l14;
                        if (t32) {
                            gm_l13 = ((uint8_t)1);
                        } else {
                            void * t33 = gm_l0;
                            void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
                            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 384) + 8));
                            uint64_t t36 = gm_l5;
                            if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcu88u81mgf56v, 248, 45);
                            {
                                {
                                    uint8_t t37 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 40)) != 0);
                                    if (t37) {
                                        goto gm_lb10;
                                    }
                                    gm_l15 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l15 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 248, 45);
                            }
gm_lb9:;
                            uint8_t t38 = gm_l15;
                            gm_l13 = t38;
                        }
                        uint8_t t39 = gm_l13;
                        if (t39) {
                            goto gm_lb3;
                        }
                        {
                            void * t40 = gm_l0;
                            uint64_t t41 = gm_l5;
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t44 = gm_l5;
                            if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcu88u81mgf56v, 249, 31);
                            gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 40));
                            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                            gm_f_dv_scan_oh6757d((void *)&F.l6, (void *)NULL, cx, NULL, t40, t41, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 32));
                        uint8_t t48 = (uint8_t)!t47;
                        if (t48) {
                            goto gm_lb3;
                        }
                        {
                            void * t49 = gm_l0;
                            uint64_t t50 = gm_l5;
                            gm_tjj52lfbd8c7h t51 = GM_LD(gm_tjj52lfbd8c7h, ((uint8_t *)&F.l6));
                            gm_b16_8 t52 = gm_f_empty_slice_jd3ua0g();
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                            gm_f_dv_walk_body_54ku5mu((void *)&F.l7, (void *)NULL, cx, NULL, t49, t50, &t51, ((uint8_t)0), t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t54 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 136));
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                        gm_b0_1 t57 = gm_f_extend_ua6flvk((void *)NULL, cx, NULL, t54, t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 247, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t58 = gm_l4;
            uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
            uint64_t t61 = r59;
            gm_l4 = t61;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t62;
        gm_f_list_7s4om10((void *)&t62, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t62;
    }
    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_l9 = t63;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t64 = gm_l10;
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb12;
            }
            {
                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t69 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t67) + (uintptr_t)t69 * 64), 64);
                        }
                        gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l11));
                        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                        uint8_t t72 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t71) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t71))) + i * 12, ((uint8_t *)&t70))) { t72 = 1; break; }
                        uint8_t t73 = (uint8_t)(t72);
                        if (t73) {
                            goto gm_lb14;
                        }
                        void * t74 = (void *)((uint8_t *)&F.l8);
                        gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l11));
                        gm_b0_1 t76 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t74, t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l11));
                            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 16));
                            gm_t4gut2c9fj1kt t79;
                            gm_f_error_s6hn871((void *)&t79, (void *)NULL, cx, NULL, t77, t78);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l12 = t79;
                        }
                        gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 32));
                        gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint8_t t82 = (!gm_eqff85ac10o3(((uint8_t *)&t80), ((uint8_t *)&t81)));
                        if (t82) {
                            void * t83 = (void *)((uint8_t *)&F.l12);
                            gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 32));
                            gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 48));
                            gm_b0_1 t86 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t83, t84, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t87 = gm_l0;
                            gm_b0_1 t88 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t87, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l12)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 257, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t89 = gm_l10;
            uint64_t r90; bool o91 = __builtin_add_overflow(t89, ((uint64_t)1ULL), &r90);
            uint64_t t92 = r90;
            gm_l10 = t92;
        }
    }
gm_lb12:;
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
inline __attribute__((aligned(4))) uint8_t gm_f_dv_allocates_lmho7ge(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_allocates_lmho7ge F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* t */
    gm_tiilmfd16v3fc gm_l3; /* inst */
    void * gm_l4; /* sig */
    GM_STACK_CHECK_SHALLOW(&F, 359u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t4 = gm_l1;
    gm_l2 = t4;
    {
        {
            void * t5 = gm_l0;
            void * t6 = GM_LD(void *, (((uint8_t *)t5) + 344));
            uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 344) + 8));
            uint32_t t8 = gm_l1;
            if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srcu88u81mgf56v, 1249, 17);
            uint8_t t9 = (uint8_t)((((((uint8_t *)t6) + (uintptr_t)t8 * 200) + 96))[24] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t6) + (uintptr_t)t8 * 200) + 96), 24);
            uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
            gm_l2 = t10;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 344));
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 344) + 8));
    uint32_t t14 = gm_l2;
    if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srcu88u81mgf56v, 1250, 13);
    void * t15 = (void *)(((uint8_t *)t12) + (uintptr_t)t14 * 200);
    gm_l4 = t15;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 200));
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 200) + 8));
    void * t20 = gm_l4;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 32));
    if ((uintptr_t)t21 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t21, t19, gm_srcu88u81mgf56v, 1251, 12);
    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t18) + (uintptr_t)t21 * 184) + 112));
    uint8_t t23 = (uint8_t)!t22;
    if (t23) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t24 = gm_l4;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)t24));
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sivh46n0690a4));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(3));
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sgb0oed9c3voo));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(4));
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(gm_snjpp7e9obf05));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(9));
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sv8h6uqv71uc1));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(12));
    gm_b16_8 t30;
    GM_ST(void *, (uint8_t *)&t30, (void *)(gm_srf9bvvbf4gso));
    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(4));
    gm_tud7oovfvnf43 t31;
    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t26);
    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 16), t27);
    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 32), t28);
    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 48), t29);
    GM_ST(gm_b16_8, ((uint8_t *)&t31 + 64), t30);
    uint8_t t32 = 0;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t31) + 0, ((uint8_t *)&t25))) t32 = 1;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t31) + 16, ((uint8_t *)&t25))) t32 = 1;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t31) + 32, ((uint8_t *)&t25))) t32 = 1;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t31) + 48, ((uint8_t *)&t25))) t32 = 1;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t31) + 64, ((uint8_t *)&t25))) t32 = 1;
    uint8_t t33 = (uint8_t)(t32);
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dv_ancestor_v1p31o8(void * a0, uint64_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_ancestor_v1p31o8 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* j */
    uint32_t gm_l2; /* levels */
    uint32_t gm_l3; /* k */
    uint32_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t gm_l6;
    uint64_t t7 = gm_l1;
    if (!((uint64_t)(t7) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcu88u81mgf56v, 451, 10);
    uint32_t t8 = (uint32_t)t7;
    gm_l3 = t8;
    gm_l5 = ((uint32_t)0ULL);
    uint32_t t9 = gm_l2;
    gm_l4 = t9;
    {
        for (;;) {
            uint32_t t10 = gm_l5;
            uint32_t t11 = gm_l4;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 384) + 8));
                        uint32_t t16 = gm_l3;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcu88u81mgf56v, 453, 13);
                        uint8_t t17 = (uint8_t)((((((uint8_t *)t14) + (uintptr_t)t16 * 64) + 48))[4] != 0);
                        if (t17) {
                            uint32_t t18 = GM_LD(uint32_t, ((((uint8_t *)t14) + (uintptr_t)t16 * 64) + 48));
                            gm_l6 = t18;
                        } else {
                            gm_t9805qtonbsag t19;
                            memset(&t19, 0, sizeof t19);
                            F.ret = t19;
                            goto gm_fret;
                        }
                        uint32_t t20 = gm_l6;
                        gm_l3 = t20;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 452, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint32_t t21 = gm_l5;
            uint32_t r22; bool o23 = __builtin_add_overflow(t21, ((uint32_t)1ULL), &r22);
            uint32_t t24 = r22;
            gm_l5 = t24;
        }
    }
gm_lb1:;
    uint32_t t25 = gm_l3;
    gm_t9805qtonbsag t26;
    GM_ST(uint8_t, (uint8_t *)&t26 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t26 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t26), t25);
    ((uint8_t *)&t26)[4] = 1;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_dv_arg_ho7oghn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_dv_arg_ho7oghn F;
    void * gm_l0; /* w */
    void * gm_l1; /* x */
    void * gm_l2; /* st */
    void * gm_l3; /* b */
    void * gm_l4; /* p */
    void * gm_l5; /* p */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* a */
    GM_STACK_CHECK(&F, 390u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t15 = gm_l1;
    void * t16 = gm_f_dv_bare_5ldso5e(t15);
    gm_l3 = t16;
    void * t17 = gm_l3;
    {
        {
            {
                {
                    uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)23ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    void * t20 = GM_LD(void *, ((((uint8_t *)t17) + 8) + 8));
                    gm_l4 = t20;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)24ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    void * t23 = GM_LD(void *, ((((uint8_t *)t17) + 8) + 8));
                    gm_l4 = t23;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            {
                void * t24 = gm_l0;
                void * t25 = gm_l4;
                void * t26 = gm_l2;
                gm_f_dv_locate_auhkc9n((void *)&F.l6, (void *)NULL, cx, NULL, t24, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    void * t27 = gm_l4;
                    uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)14ULL));
                    if (!t29) {
                        goto gm_lb7;
                    }
                    uint32_t t30 = GM_LD(uint32_t, ((((uint8_t *)t27) + 8) + 8));
                    gm_l7 = t30;
                    uint32_t t31 = gm_l7;
                    uint64_t t32 = gm_f_dv_local_hgv746c(t31);
                    gm_b16_8 t33 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tf5srh4mp4b3i t34 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)&F.l6) + 16));
                    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 32));
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t33);
                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t34);
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t35);
                    goto gm_fdone;
                }
gm_lb7:;
            }
gm_lb6:;
            {
                memmove(gm_out, ((uint8_t *)&F.l6), 48);
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
                    if (!t37) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)18ULL));
                    if (!t39) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)19ULL));
                    if (!t41) {
                        goto gm_lb12;
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                goto gm_lb8;
            }
gm_lb9:;
            void * t42 = gm_l0;
            void * t43 = GM_LD(void *, ((uint8_t *)t42));
            void * t44 = gm_l3;
            gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
            uint8_t t46 = gm_f_dv_ptrish_e8g348i(t43, GM_CONV(gm_csguankko4lmhd, t45));
            uint8_t t47 = (uint8_t)!t46;
            if (t47) {
                void * t48 = gm_l0;
                void * t49 = gm_l3;
                void * t50 = gm_l2;
                gm_f_dv_locate_auhkc9n((void *)&(*(gm_t5nari8e8p9vm *)gm_out), (void *)NULL, cx, NULL, t48, t49, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            goto gm_lb1;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1270, 5);
    }
gm_lb1:;
    void * t51 = gm_l0;
    void * t52 = gm_l1;
    void * t53 = gm_l2;
    gm_b16_8 t54 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t51, t52, t53);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t54;
    gm_b16_8 t55 = gm_l8;
    gm_b16_8 t56 = gm_l8;
    gm_tf5srh4mp4b3i t57 = gm_f_dv_exact_root_ku4sa2a(t56);
    gm_b16_8 t58 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t55);
    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t57);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t59);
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
inline __attribute__((aligned(4))) void gm_f_dv_assign_uj2e6nd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2, gm_b16_8 a3) {
    struct gm_fr_dv_assign_uj2e6nd F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l1; /* st */
    uint32_t gm_l2; /* l */
    gm_b16_8 gm_l3; /* anchors */
    gm_b16_8 gm_l4; /* facts */
    GM_STACK_CHECK(&F, 399u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l5;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, (((uint8_t *)t4) + 24));
        uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 24) + 8));
        uint32_t t7 = gm_l2;
        if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srcu88u81mgf56v, 548, 27);
        uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)t7 * 1));
        uint8_t t9 = (uint8_t)!t8;
        gm_l5 = t9;
    }
    uint8_t t10 = gm_l5;
    if (t10) {
        memmove(gm_out, ((uint8_t *)&gm_l1), 32);
        goto gm_fdone;
    }
    {
        gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t12 = gm_f_dupe_41tmivs((void *)NULL, cx, NULL, t11, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksb8l8v94r8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t12;
    }
    {
        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint32_t t15 = gm_l2;
        if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcu88u81mgf56v, 550, 5);
        gm_b16_8 t16 = gm_l3;
        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint32_t t19 = gm_l2;
        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcu88u81mgf56v, 550, 59);
        gm_tj0ci0orfvb0u t20 = GM_LD(gm_tj0ci0orfvb0u, ((((uint8_t *)t17) + (uintptr_t)t19 * 96) + 24));
        gm_t1gm0d09su5rk t21;
        GM_ST(uint8_t, (uint8_t *)&t21 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t21 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t21 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t16);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 16), ((uint8_t)0));
        GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&t21 + 24), t20);
        GM_ST(gm_t1gm0d09su5rk, (((uint8_t *)t13) + (uintptr_t)t15 * 96), t21);
    }
    {
        gm_b16_8 t22 = gm_l4;
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 24));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 28, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 0), ((uint8_t)1));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 8), t23);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 24), t24);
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
extern __attribute__((aligned(4))) void * gm_f_dv_bare_5ldso5e(void * a0);
inline __attribute__((aligned(4))) void gm_f_dv_bind_spmohq8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_dv_bind_spmohq8 F;
    gm_tqirj3ij6h0r0 gm_l1; /* st0 */
    void * gm_l2; /* p */
    gm_b16_8 gm_l3; /* anchors */
    uint32_t gm_l5; /* l */
    gm_b16_8 gm_l6; /* a */
    void * gm_l7; /* q */
    void * gm_l8; /* q */
    gm_b16_8 gm_l9; /* alts */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    void * gm_l12; /* q */
    GM_STACK_CHECK(&F, 558u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l1), 32);
    }
    void * t15 = gm_l2;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
            if (!t17) {
                goto gm_lb2;
            }
            uint32_t t18 = GM_LD(uint32_t, ((((uint8_t *)t15) + 8) + 8));
            gm_l5 = t18;
            void * t19 = F.l0;
            uint32_t t20 = gm_l5;
            gm_b0_1 t21 = gm_f_dv_declare_sre3n63((void *)NULL, cx, NULL, t19, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t23 = (t22 > ((uint64_t)0ULL));
            if (t23) {
                gm_b16_8 t24 = gm_l3;
                gm_l6 = t24;
            } else {
                uint32_t t25 = gm_l5;
                uint64_t t26 = gm_f_dv_own_d8ld1g0(t25);
                gm_b16_8 t27 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t27;
            }
            {
                void * t28 = F.l0;
                uint32_t t29 = gm_l5;
                gm_b16_8 t30 = gm_l6;
                gm_tqirj3ij6h0r0 t31 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l4));
                gm_f_dv_assign_uj2e6nd((void *)&(*(gm_tqirj3ij6h0r0 *)gm_out), (void *)NULL, cx, NULL, t28, &t31, t29, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)5ULL));
                    if (!t33) {
                        goto gm_lb5;
                    }
                    void * t34 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
                    gm_l7 = t34;
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)6ULL));
                    if (!t36) {
                        goto gm_lb6;
                    }
                    void * t37 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
                    gm_l7 = t37;
                    goto gm_lb4;
                }
gm_lb6:;
                goto gm_lb3;
            }
gm_lb4:;
            {
                void * t38 = F.l0;
                void * t39 = gm_l7;
                gm_b16_8 t40 = gm_l3;
                gm_tqirj3ij6h0r0 t41 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l4));
                gm_f_dv_bind_spmohq8((void *)&(*(gm_tqirj3ij6h0r0 *)gm_out), (void *)NULL, cx, NULL, t38, &t41, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)10ULL));
            if (!t43) {
                goto gm_lb7;
            }
            gm_b16_8 t44 = GM_LD(gm_b16_8, ((((uint8_t *)t15) + 8) + 8));
            gm_l9 = t44;
            gm_b16_8 t45 = gm_l9;
            gm_l10 = t45;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t47 = gm_l11;
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb8;
                    }
                    {
                        void * t50 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t52 = gm_l11;
                        {
                            {
                                void * t53 = GM_LD(void *, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                                gm_l12 = t53;
                                {
                                    void * t54 = F.l0;
                                    void * t55 = gm_l12;
                                    gm_b16_8 t56 = gm_l3;
                                    gm_tqirj3ij6h0r0 t57;
                                    gm_f_dv_bind_spmohq8((void *)&t57, (void *)NULL, cx, NULL, t54, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t55, t56);
                                    if (gm_unw.kind) {
                                        goto gm_ll46;
                                    }
                                    F.l4 = t57;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 858, 13);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t58 = gm_l11;
                    uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                    uint64_t t61 = r59;
                    gm_l11 = t61;
                }
            }
            goto gm_ls62;
gm_ll46:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb8; }
                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb10; }
            }
            goto gm_lad;
gm_ls62:;
gm_lb8:;
            memmove(gm_out, ((uint8_t *)&F.l4), 32);
            goto gm_fdone;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 850, 5);
    }
gm_lb1:;
    void * t63 = gm_l2;
    gm_closure t64 = ((gm_closure){(void *)gm_f_fn_ui9jb42, (void *)&F.h, cx});
    gm_f_for_each_subpat_arlrtrm(t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 32);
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
__attribute__((aligned(4))) void gm_f_dv_block_pt8cvuf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3) {
    struct gm_fr_dv_block_pt8cvuf F;
    void * gm_l0; /* w */
    void * gm_l1; /* b */
    gm_tqirj3ij6h0r0 gm_l2; /* st0 */
    void * gm_l3; /* out */
    gm_tqirj3ij6h0r0 gm_l4; /* st */
    uint64_t gm_l5; /* depth */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_trcmmd12cefb1 gm_l8; /* x */
    uint32_t gm_l9; /* l */
    uint32_t gm_l10; /* l */
    void * gm_l11; /* init */
    gm_b16_8 gm_l12; /* a */
    gm_b16_8 gm_l13; /* ls */
    void * gm_l14; /* init */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_t9805qtonbsag gm_l17; /* id */
    uint32_t gm_l18; /* l */
    void * gm_l19; /* place */
    void * gm_l20; /* value */
    uint32_t gm_l21; /* l */
    gm_b16_8 gm_l22; /* a */
    gm_b16_8 gm_l24; /* places */
    void * gm_l25; /* value */
    gm_b16_8 gm_l26; /* forget */
    gm_b16_8 gm_l27; /* <tmp> */
    uint64_t gm_l28; /* <tmp> */
    void * gm_l29; /* p */
    void * gm_l30; /* px */
    void * gm_l31; /* px */
    uint32_t gm_l32; /* l */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    void * gm_l36; /* p */
    void * gm_l37; /* px */
    uint32_t gm_l38; /* l */
    void * gm_l39; /* e */
    uint8_t gm_l40; /* is_err */
    void * gm_l41; /* body */
    void * gm_l43; /* t */
    void * gm_l44; /* r */
    uint8_t gm_l45; /* is_root */
    void * gm_l46; /* o */
    GM_STACK_CHECK(&F, 3140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    uint8_t gm_l47;
    gm_t22qobfhrnoif gm_l48;
    {
        memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l2), 32);
        void * t49 = gm_l0;
        void * t50 = (void *)(((uint8_t *)t49) + 56);
        gm_trqfvmjtt4sij t51;
        gm_f_list_go2qg0b((void *)&t51, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t52;
        gm_f_list_q1ac2iq((void *)&t52, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_td7pkamr64l0c t53;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t53 + 0), t51);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t53 + 40), t52);
        gm_b0_1 t54 = gm_f_push_muti2k5((void *)NULL, cx, NULL, t50, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t55 = gm_l0;
        uint64_t t56 = GM_LD(uint64_t, ((((uint8_t *)t55) + 56) + 8));
        uint64_t r57; bool o58 = __builtin_sub_overflow(t56, ((uint64_t)1ULL), &r57);
        if (o58) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 1427, 14);
        uint64_t t59 = r57;
        gm_l5 = t59;
        void * t60 = gm_l1;
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)t60));
        gm_l6 = t61;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t62 = gm_l7;
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t64 = (t62 < t63);
                    if (!t64) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t65 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t67 = gm_l7;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t65) + (uintptr_t)t67 * 32), 32);
                                            uint8_t t68 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
                                            uint8_t t69 = (uint8_t)!t68;
                                            if (t69) {
                                                goto gm_lb1;
                                            }
                                            {
                                                {
                                                    {
                                                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                        uint8_t t71 = (uint8_t)(t70 == ((uint8_t)0ULL));
                                                        if (!t71) {
                                                            goto gm_lb7;
                                                        }
                                                        uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                                                        gm_l9 = t72;
                                                        uint8_t t73 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l8) + 8) + 8)) != 0);
                                                        if (t73) {
                                                            goto gm_lb7;
                                                        }
                                                        void * t74 = gm_l0;
                                                        uint32_t t75 = gm_l9;
                                                        gm_b0_1 t76 = gm_f_dv_declare_sre3n63((void *)NULL, cx, NULL, t74, t75);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        {
                                                            void * t77 = gm_l0;
                                                            uint32_t t78 = gm_l9;
                                                            uint32_t t79 = gm_l9;
                                                            gm_tqirj3ij6h0r0 t80 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                                                            uint64_t t81 = gm_f_dv_own_d8ld1g0(t79);
                                                            gm_b16_8 t82 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t81);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tqirj3ij6h0r0 t83;
                                                            gm_f_dv_assign_uj2e6nd((void *)&t83, (void *)NULL, cx, NULL, t77, &t80, t78, t82);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l4 = t83;
                                                        }
                                                        goto gm_lb6;
                                                    }
gm_lb7:;
                                                    {
                                                        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                        uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
                                                        if (!t85) {
                                                            goto gm_lb8;
                                                        }
                                                        uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
                                                        gm_l10 = t86;
                                                        uint8_t t87 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l8) + 8) + 8)) != 0);
                                                        if (!t87) {
                                                            goto gm_lb8;
                                                        }
                                                        void * t88 = GM_LD(void *, ((((uint8_t *)&gm_l8) + 8) + 8));
                                                        gm_l11 = t88;
                                                        void * t89 = gm_l0;
                                                        void * t90 = gm_l11;
                                                        void * t91 = (void *)((uint8_t *)&gm_l4);
                                                        gm_b16_8 t92 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t89, t90, t91);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l12 = t92;
                                                        void * t93 = gm_l0;
                                                        uint32_t t94 = gm_l10;
                                                        gm_b0_1 t95 = gm_f_dv_declare_sre3n63((void *)NULL, cx, NULL, t93, t94);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                                        uint8_t t97 = ((t96 == ((uint64_t)0ULL)));
                                                        if (t97) {
                                                            uint32_t t98 = gm_l10;
                                                            uint64_t t99 = gm_f_dv_own_d8ld1g0(t98);
                                                            gm_b16_8 t100 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t99);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l12 = t100;
                                                        }
                                                        {
                                                            void * t101 = gm_l0;
                                                            uint32_t t102 = gm_l10;
                                                            gm_b16_8 t103 = gm_l12;
                                                            gm_tqirj3ij6h0r0 t104;
                                                            gm_f_dv_assign_uj2e6nd((void *)&t104, (void *)NULL, cx, NULL, t101, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), t102, t103);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l4 = t104;
                                                        }
                                                        goto gm_lb6;
                                                    }
gm_lb8:;
                                                    {
                                                        uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                        uint8_t t106 = (uint8_t)(t105 == ((uint8_t)1ULL));
                                                        if (!t106) {
                                                            goto gm_lb9;
                                                        }
                                                        gm_b16_8 t107 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                                                        gm_l13 = t107;
                                                        void * t108 = GM_LD(void *, ((((uint8_t *)&gm_l8) + 8) + 16));
                                                        gm_l14 = t108;
                                                        {
                                                            void * t109 = gm_l0;
                                                            void * t110 = gm_l14;
                                                            gm_tqirj3ij6h0r0 t111;
                                                            gm_f_dv_expr_6g5847r((void *)&t111, (void *)NULL, cx, NULL, t109, t110, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), ((void *)0));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l4 = t111;
                                                        }
                                                        gm_b16_8 t112 = gm_l13;
                                                        gm_l15 = t112;
                                                        gm_l16 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t113 = gm_l16;
                                                                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                uint8_t t115 = (t113 < t114);
                                                                if (!t115) {
                                                                    goto gm_lb10;
                                                                }
                                                                {
                                                                    void * t116 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                                    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                    uint64_t t118 = gm_l16;
                                                                    {
                                                                        {
                                                                            gm_t9805qtonbsag t119 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t116) + (uintptr_t)t118 * 8));
                                                                            gm_l17 = t119;
                                                                            {
                                                                                {
                                                                                    uint8_t t120 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
                                                                                    if (!t120) {
                                                                                        goto gm_lb16;
                                                                                    }
                                                                                    uint32_t t121 = GM_LD(uint32_t, ((uint8_t *)&gm_l17));
                                                                                    gm_l18 = t121;
                                                                                    void * t122 = gm_l0;
                                                                                    uint32_t t123 = gm_l18;
                                                                                    gm_b0_1 t124 = gm_f_dv_declare_sre3n63((void *)NULL, cx, NULL, t122, t123);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    {
                                                                                        void * t125 = gm_l0;
                                                                                        uint32_t t126 = gm_l18;
                                                                                        uint32_t t127 = gm_l18;
                                                                                        gm_tqirj3ij6h0r0 t128 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                                                                                        uint64_t t129 = gm_f_dv_own_d8ld1g0(t127);
                                                                                        gm_b16_8 t130 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t129);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_tqirj3ij6h0r0 t131;
                                                                                        gm_f_dv_assign_uj2e6nd((void *)&t131, (void *)NULL, cx, NULL, t125, &t128, t126, t130);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_l4 = t131;
                                                                                    }
                                                                                    goto gm_lb15;
                                                                                }
gm_lb16:;
                                                                            }
gm_lb15:;
                                                                            goto gm_lb13;
                                                                        }
gm_lb14:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1443, 17);
                                                                    }
gm_lb13:;
                                                                }
gm_lb12:;
                                                                uint64_t t132 = gm_l16;
                                                                uint64_t r133; bool o134 = __builtin_add_overflow(t132, ((uint64_t)1ULL), &r133);
                                                                uint64_t t135 = r133;
                                                                gm_l16 = t135;
                                                            }
                                                        }
gm_lb10:;
                                                        goto gm_lb6;
                                                    }
gm_lb9:;
                                                }
                                                {
                                                    {
                                                        uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                        uint8_t t137 = (uint8_t)(t136 == ((uint8_t)2ULL));
                                                        if (!t137) {
                                                            goto gm_lb17;
                                                        }
                                                        void * t138 = GM_LD(void *, (((uint8_t *)&gm_l8) + 8));
                                                        gm_l19 = t138;
                                                        void * t139 = GM_LD(void *, ((((uint8_t *)&gm_l8) + 8) + 8));
                                                        gm_l20 = t139;
                                                        {
                                                            {
                                                                void * t140 = gm_l19;
                                                                uint8_t t141 = GM_LD(uint8_t, ((((uint8_t *)t140) + 8) + 0));
                                                                uint8_t t142 = (uint8_t)(t141 == ((uint8_t)14ULL));
                                                                if (!t142) {
                                                                    goto gm_lb19;
                                                                }
                                                                uint32_t t143 = GM_LD(uint32_t, ((((uint8_t *)t140) + 8) + 8));
                                                                gm_l21 = t143;
                                                                void * t144 = gm_l0;
                                                                void * t145 = GM_LD(void *, (((uint8_t *)t144) + 24));
                                                                uint64_t t146 = GM_LD(uint64_t, ((((uint8_t *)t144) + 24) + 8));
                                                                uint32_t t147 = gm_l21;
                                                                if ((uintptr_t)t147 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t147, t146, gm_srcu88u81mgf56v, 1451, 48);
                                                                uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)t145) + (uintptr_t)t147 * 1));
                                                                if (!t148) {
                                                                    goto gm_lb19;
                                                                }
                                                                void * t149 = gm_l0;
                                                                uint32_t t150 = gm_l21;
                                                                void * t151 = gm_l20;
                                                                void * t152 = gm_l0;
                                                                void * t153 = gm_l20;
                                                                void * t154 = (void *)((uint8_t *)&gm_l4);
                                                                gm_b16_8 t155 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t152, t153, t154);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t156 = gm_f_dv_without_outlived_7f3manl((void *)NULL, cx, NULL, t149, t150, t151, t155);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l22 = t156;
                                                                uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                uint8_t t158 = ((t157 == ((uint64_t)0ULL)));
                                                                if (t158) {
                                                                    void * t159 = gm_l20;
                                                                    uint64_t t160 = (uintptr_t)t159;
                                                                    uint64_t t161 = gm_f_dv_token_tp78otl(t160);
                                                                    gm_b16_8 t162 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t161);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l22 = t162;
                                                                }
                                                                {
                                                                    void * t163 = gm_l0;
                                                                    uint32_t t164 = gm_l21;
                                                                    gm_b16_8 t165 = gm_l22;
                                                                    gm_tqirj3ij6h0r0 t166;
                                                                    gm_f_dv_assign_uj2e6nd((void *)&t166, (void *)NULL, cx, NULL, t163, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), t164, t165);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l4 = t166;
                                                                }
                                                                goto gm_lb18;
                                                            }
gm_lb19:;
                                                            {
                                                                void * t167 = gm_l0;
                                                                void * t168 = gm_l19;
                                                                void * t169 = (void *)((uint8_t *)&gm_l4);
                                                                gm_f_dv_locate_auhkc9n((void *)&F.l23, (void *)NULL, cx, NULL, t167, t168, t169);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            {
                                                                void * t170 = gm_l0;
                                                                void * t171 = gm_l20;
                                                                gm_tqirj3ij6h0r0 t172;
                                                                gm_f_dv_expr_6g5847r((void *)&t172, (void *)NULL, cx, NULL, t170, t171, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), ((void *)0));
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l4 = t172;
                                                            }
                                                            {
                                                                void * t173 = gm_l0;
                                                                void * t174 = gm_l0;
                                                                gm_tqirj3ij6h0r0 t175 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                                                                gm_b16_8 t176 = gm_f_dv_owned_below_c6hkk3m((void *)NULL, cx, NULL, t174, &(*(gm_t5nari8e8p9vm *)((uint8_t *)&F.l23)));
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_tqirj3ij6h0r0 t177;
                                                                gm_f_dv_forget_r56nvhf((void *)&t177, (void *)NULL, cx, NULL, t173, &t175, t176);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l4 = t177;
                                                            }
                                                        }
gm_lb18:;
                                                        goto gm_lb6;
                                                    }
gm_lb17:;
                                                    {
                                                        uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                        uint8_t t179 = (uint8_t)(t178 == ((uint8_t)3ULL));
                                                        if (!t179) {
                                                            goto gm_lb20;
                                                        }
                                                        gm_b16_8 t180 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                                                        gm_l24 = t180;
                                                        void * t181 = GM_LD(void *, ((((uint8_t *)&gm_l8) + 8) + 16));
                                                        gm_l25 = t181;
                                                        gm_b16_8 t182 = gm_f_empty_slice_84b0b46();
                                                        gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                                        gm_l26 = t183;
                                                        gm_b16_8 t184 = gm_l24;
                                                        gm_l27 = t184;
                                                        gm_l28 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t185 = gm_l28;
                                                                uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                uint8_t t187 = (t185 < t186);
                                                                if (!t187) {
                                                                    goto gm_lb21;
                                                                }
                                                                {
                                                                    void * t188 = GM_LD(void *, ((uint8_t *)&gm_l27));
                                                                    uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                                    uint64_t t190 = gm_l28;
                                                                    {
                                                                        {
                                                                            void * t191 = GM_LD(void *, (((uint8_t *)t188) + (uintptr_t)t190 * 8));
                                                                            gm_l29 = t191;
                                                                            {
                                                                                {
                                                                                    uint8_t t192 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l29)) != 0);
                                                                                    if (!t192) {
                                                                                        goto gm_lb27;
                                                                                    }
                                                                                    void * t193 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                                                    gm_l30 = t193;
                                                                                    void * t194 = gm_l30;
                                                                                    {
                                                                                        {
                                                                                            uint8_t t195 = GM_LD(uint8_t, ((((uint8_t *)t194) + 8) + 0));
                                                                                            uint8_t t196 = (uint8_t)(t195 == ((uint8_t)14ULL));
                                                                                            if (!t196) {
                                                                                                goto gm_lb29;
                                                                                            }
                                                                                            gm_l47 = ((uint8_t)0);
                                                                                            goto gm_lb28;
                                                                                        }
gm_lb29:;
                                                                                        {
                                                                                            gm_l47 = ((uint8_t)1);
                                                                                            goto gm_lb28;
                                                                                        }
gm_lb30:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1465, 37);
                                                                                    }
gm_lb28:;
                                                                                    uint8_t t197 = gm_l47;
                                                                                    if (!t197) {
                                                                                        goto gm_lb27;
                                                                                    }
                                                                                    gm_b16_8 t198 = gm_l26;
                                                                                    void * t199 = gm_l0;
                                                                                    void * t200 = gm_l0;
                                                                                    void * t201 = gm_l30;
                                                                                    void * t202 = (void *)((uint8_t *)&gm_l4);
                                                                                    gm_t5nari8e8p9vm t203;
                                                                                    gm_f_dv_locate_auhkc9n((void *)&t203, (void *)NULL, cx, NULL, t200, t201, t202);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_b16_8 t204 = gm_f_dv_owned_below_c6hkk3m((void *)NULL, cx, NULL, t199, &t203);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_b16_8 t205 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t198, t204);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_l26 = t205;
                                                                                    goto gm_lb26;
                                                                                }
gm_lb27:;
                                                                            }
gm_lb26:;
                                                                            {
                                                                                {
                                                                                    uint8_t t206 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l29)) != 0);
                                                                                    if (!t206) {
                                                                                        goto gm_lb32;
                                                                                    }
                                                                                    void * t207 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                                                                    gm_l31 = t207;
                                                                                    void * t208 = gm_l31;
                                                                                    uint8_t t209 = GM_LD(uint8_t, ((((uint8_t *)t208) + 8) + 0));
                                                                                    uint8_t t210 = (uint8_t)(t209 == ((uint8_t)14ULL));
                                                                                    if (!t210) {
                                                                                        goto gm_lb32;
                                                                                    }
                                                                                    uint32_t t211 = GM_LD(uint32_t, ((((uint8_t *)t208) + 8) + 8));
                                                                                    gm_l32 = t211;
                                                                                    void * t212 = gm_l0;
                                                                                    void * t213 = GM_LD(void *, (((uint8_t *)t212) + 24));
                                                                                    uint64_t t214 = GM_LD(uint64_t, ((((uint8_t *)t212) + 24) + 8));
                                                                                    uint32_t t215 = gm_l32;
                                                                                    if ((uintptr_t)t215 >= (uintptr_t)(t214)) gm_trap_index((uintptr_t)t215, t214, gm_srcu88u81mgf56v, 1466, 66);
                                                                                    uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)t213) + (uintptr_t)t215 * 1));
                                                                                    uint8_t t217 = (uint8_t)!t216;
                                                                                    if (!t217) {
                                                                                        goto gm_lb32;
                                                                                    }
                                                                                    gm_b16_8 t218 = gm_l26;
                                                                                    void * t219 = gm_l0;
                                                                                    uint32_t t220 = gm_l32;
                                                                                    uint64_t t221 = gm_f_dv_local_hgv746c(t220);
                                                                                    gm_b16_8 t222 = gm_f_empty_slice_d914i5u();
                                                                                    gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&t222));
                                                                                    gm_b16_8 t224 = gm_f_dv_owned_under_b0d8s2n((void *)NULL, cx, NULL, t219, t221, t223);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_b16_8 t225 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t218, t224);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_l26 = t225;
                                                                                    goto gm_lb31;
                                                                                }
gm_lb32:;
                                                                            }
gm_lb31:;
                                                                            goto gm_lb24;
                                                                        }
gm_lb25:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1464, 17);
                                                                    }
gm_lb24:;
                                                                }
gm_lb23:;
                                                                uint64_t t226 = gm_l28;
                                                                uint64_t r227; bool o228 = __builtin_add_overflow(t226, ((uint64_t)1ULL), &r227);
                                                                uint64_t t229 = r227;
                                                                gm_l28 = t229;
                                                            }
                                                        }
gm_lb21:;
                                                        {
                                                            void * t230 = gm_l0;
                                                            void * t231 = gm_l25;
                                                            gm_tqirj3ij6h0r0 t232;
                                                            gm_f_dv_expr_6g5847r((void *)&t232, (void *)NULL, cx, NULL, t230, t231, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), ((void *)0));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l4 = t232;
                                                        }
                                                        {
                                                            void * t233 = gm_l0;
                                                            gm_b16_8 t234 = gm_l26;
                                                            gm_tqirj3ij6h0r0 t235;
                                                            gm_f_dv_forget_r56nvhf((void *)&t235, (void *)NULL, cx, NULL, t233, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), t234);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l4 = t235;
                                                        }
                                                        gm_b16_8 t236 = gm_l24;
                                                        gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&t236));
                                                        gm_l33 = t237;
                                                        gm_l34 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t238 = gm_l34;
                                                                uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                uint8_t t240 = (t238 < t239);
                                                                if (!t240) {
                                                                    goto gm_lb33;
                                                                }
                                                                {
                                                                    uint64_t t241 = gm_l34;
                                                                    void * t242 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                    uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                    uint64_t t244 = gm_l34;
                                                                    void * t245 = GM_LD(void *, (((uint8_t *)t242) + (uintptr_t)t244 * 8));
                                                                    gm_t22qobfhrnoif t246;
                                                                    GM_ST(uint64_t, ((uint8_t *)&t246 + 0), t241);
                                                                    GM_ST(void *, ((uint8_t *)&t246 + 8), t245);
                                                                    gm_l48 = t246;
                                                                    {
                                                                        {
                                                                            uint64_t t247 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
                                                                            gm_l35 = t247;
                                                                            void * t248 = GM_LD(void *, (((uint8_t *)&gm_l48) + 8));
                                                                            gm_l36 = t248;
                                                                            {
                                                                                {
                                                                                    uint8_t t249 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l36)) != 0);
                                                                                    if (!t249) {
                                                                                        goto gm_lb39;
                                                                                    }
                                                                                    void * t250 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                                                    gm_l37 = t250;
                                                                                    void * t251 = gm_l37;
                                                                                    uint8_t t252 = GM_LD(uint8_t, ((((uint8_t *)t251) + 8) + 0));
                                                                                    uint8_t t253 = (uint8_t)(t252 == ((uint8_t)14ULL));
                                                                                    if (!t253) {
                                                                                        goto gm_lb39;
                                                                                    }
                                                                                    uint32_t t254 = GM_LD(uint32_t, ((((uint8_t *)t251) + 8) + 8));
                                                                                    gm_l38 = t254;
                                                                                    {
                                                                                        void * t255 = gm_l0;
                                                                                        uint32_t t256 = gm_l38;
                                                                                        void * t257 = gm_l25;
                                                                                        gm_tqirj3ij6h0r0 t258 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                                                                                        uint64_t t259 = (uintptr_t)t257;
                                                                                        uint64_t t260 = gm_l35;
                                                                                        uint64_t r261; bool o262 = __builtin_add_overflow(t259, t260, &r261);
                                                                                        if (o262) gm_trap("integer overflow in `+`", gm_srcu88u81mgf56v, 1471, 100);
                                                                                        uint64_t t263 = r261;
                                                                                        uint64_t t264 = gm_f_dv_token_tp78otl(t263);
                                                                                        gm_b16_8 t265 = gm_f_dv_one_pe4rln6((void *)NULL, cx, NULL, t264);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_tqirj3ij6h0r0 t266;
                                                                                        gm_f_dv_assign_uj2e6nd((void *)&t266, (void *)NULL, cx, NULL, t255, &t258, t256, t265);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        gm_l4 = t266;
                                                                                    }
                                                                                    goto gm_lb38;
                                                                                }
gm_lb39:;
                                                                            }
gm_lb38:;
                                                                            goto gm_lb36;
                                                                        }
gm_lb37:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1470, 17);
                                                                    }
gm_lb36:;
                                                                }
gm_lb35:;
                                                                uint64_t t267 = gm_l34;
                                                                uint64_t r268; bool o269 = __builtin_add_overflow(t267, ((uint64_t)1ULL), &r268);
                                                                uint64_t t270 = r268;
                                                                gm_l34 = t270;
                                                            }
                                                        }
gm_lb33:;
                                                        goto gm_lb6;
                                                    }
gm_lb20:;
                                                }
                                                {
                                                    {
                                                        uint8_t t271 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                        uint8_t t272 = (uint8_t)(t271 == ((uint8_t)4ULL));
                                                        if (!t272) {
                                                            goto gm_lb40;
                                                        }
                                                        void * t273 = GM_LD(void *, (((uint8_t *)&gm_l8) + 8));
                                                        gm_l39 = t273;
                                                        {
                                                            void * t274 = gm_l0;
                                                            void * t275 = gm_l39;
                                                            gm_tqirj3ij6h0r0 t276;
                                                            gm_f_dv_expr_6g5847r((void *)&t276, (void *)NULL, cx, NULL, t274, t275, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), ((void *)0));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l4 = t276;
                                                        }
                                                        goto gm_lb6;
                                                    }
gm_lb40:;
                                                    {
                                                        uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                                        uint8_t t278 = (uint8_t)(t277 == ((uint8_t)5ULL));
                                                        if (!t278) {
                                                            goto gm_lb41;
                                                        }
                                                        uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 8));
                                                        gm_l40 = t279;
                                                        void * t280 = GM_LD(void *, ((((uint8_t *)&gm_l8) + 8) + 8));
                                                        gm_l41 = t280;
                                                        void * t281 = gm_l0;
                                                        void * t282 = GM_LD(void *, (((uint8_t *)t281) + 56));
                                                        uint64_t t283 = GM_LD(uint64_t, ((((uint8_t *)t281) + 56) + 8));
                                                        uint64_t t284 = gm_l5;
                                                        if ((uintptr_t)t284 >= (uintptr_t)(t283)) gm_trap_index((uintptr_t)t284, t283, gm_srcu88u81mgf56v, 1475, 37);
                                                        void * t285 = (void *)((((uint8_t *)t282) + (uintptr_t)t284 * 80) + 40);
                                                        uint8_t t286 = gm_l40;
                                                        void * t287 = gm_l41;
                                                        gm_tgtub0v94d5u5 t288;
                                                        GM_ST(uint8_t, (uint8_t *)&t288 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t288 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t288 + 4, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t288 + 0), t286);
                                                        GM_ST(void *, ((uint8_t *)&t288 + 8), t287);
                                                        gm_b0_1 t289 = gm_f_push_7bg4m8o((void *)NULL, cx, NULL, t285, t288);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb6;
                                                    }
gm_lb41:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1430, 9);
                                                }
                                            }
gm_lb6:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1428, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t290 = gm_l7;
                    uint64_t r291; bool o292 = __builtin_add_overflow(t290, ((uint64_t)1ULL), &r291);
                    uint64_t t293 = r291;
                    gm_l7 = t293;
                }
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t294;
        gm_f_list_i5g1tv2((void *)&t294, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l42 = t294;
        {
            {
                void * t295 = gm_l1;
                uint8_t t296 = (uint8_t)(GM_LD(void *, (((uint8_t *)t295) + 16)) != 0);
                if (!t296) {
                    goto gm_lb43;
                }
                void * t297 = GM_LD(void *, (((uint8_t *)t295) + 16));
                gm_l43 = t297;
                {
                    void * t298 = gm_l0;
                    void * t299 = gm_l43;
                    void * t300 = (void *)((uint8_t *)&F.l42);
                    gm_tqirj3ij6h0r0 t301;
                    gm_f_dv_expr_6g5847r((void *)&t301, (void *)NULL, cx, NULL, t298, t299, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), t300);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l4 = t301;
                }
                goto gm_lb42;
            }
gm_lb43:;
        }
gm_lb42:;
        uint8_t t302 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
        if (t302) {
            {
                {
                    void * t303 = gm_l0;
                    uint8_t t304 = (uint8_t)(GM_LD(void *, (((uint8_t *)t303) + 224)) != 0);
                    if (!t304) {
                        goto gm_lb45;
                    }
                    void * t305 = GM_LD(void *, (((uint8_t *)t303) + 224));
                    gm_l44 = t305;
                    void * t306 = gm_l44;
                    void * t307 = gm_l1;
                    uint8_t t308 = ((t306 == t307));
                    gm_l45 = t308;
                    goto gm_lb44;
                }
gm_lb45:;
                gm_l45 = ((uint8_t)0);
            }
gm_lb44:;
            void * t309 = gm_l0;
            GM_ST(uint8_t, (((uint8_t *)t309) + 216), ((uint8_t)1));
            void * t310 = gm_l0;
            void * t311 = (void *)(((uint8_t *)t310) + 176);
            gm_f_truncate_ut568hj(t311, ((uint64_t)0ULL));
            {
                void * t312 = gm_l0;
                uint64_t t313 = gm_l5;
                gm_tspaqmk183cri t314;
                GM_ST(uint8_t, (uint8_t *)&t314 + 1, 0);
                GM_ST(uint8_t, (uint8_t *)&t314 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t314 + 0), ((uint8_t)0ULL));
                gm_tqirj3ij6h0r0 t315;
                gm_f_dv_leave_one_foiufvd((void *)&t315, (void *)NULL, cx, NULL, t312, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)), t313, t314);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t315;
            }
            void * t316 = gm_l0;
            GM_ST(uint8_t, (((uint8_t *)t316) + 216), ((uint8_t)0));
            uint8_t t317 = gm_l45;
            uint8_t t318 = (uint8_t)!t317;
            if (t318) {
                void * t319 = gm_l0;
                gm_b16_8 t320 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                gm_b16_8 t321 = GM_LD(gm_b16_8, ((uint8_t *)&t320));
                gm_t9qkh0rsooc8d t322;
                GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)0ULL));
                gm_b0_1 t323 = gm_f_dv_check_leaves_kgt1i86((void *)NULL, cx, NULL, t319, t321, t322);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        void * t324 = gm_l0;
        void * t325 = (void *)(((uint8_t *)t324) + 56);
        gm_tq5ukvv3h57pl t326;
        gm_f_pop_fkltajb((void *)&t326, t325);
        {
            {
                uint8_t t327 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                if (!t327) {
                    goto gm_lb47;
                }
                void * t328 = GM_LD(void *, ((uint8_t *)&gm_l3));
                gm_l46 = t328;
                void * t329 = gm_l46;
                gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
                gm_b0_1 t332 = gm_f_extend_m02qla0((void *)NULL, cx, NULL, t329, t331);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb46;
            }
gm_lb47:;
        }
gm_lb46:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l4), 32);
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
__attribute__((aligned(4))) void gm_f_dv_call_fdfjnhr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, const void * a4, void * a5) {
    struct gm_fr_dv_call_fdfjnhr F;
    void * gm_l0; /* w */
    void * gm_l1; /* e */
    uint32_t gm_l2; /* c */
    gm_b16_8 gm_l3; /* args */
    gm_tqirj3ij6h0r0 gm_l4; /* st0 */
    void * gm_l5; /* out */
    gm_tqirj3ij6h0r0 gm_l6; /* st */
    void * gm_l8; /* inferred */
    void * gm_l9; /* sum */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tf1bjg81u0glv gm_l12; /* x */
    gm_b16_8 gm_l13; /* result */
    gm_b16_8 gm_l14; /* killed */
    gm_b16_8 gm_l15; /* forget */
    gm_tf5srh4mp4b3i gm_l16; /* first_inval */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    uint64_t gm_l20; /* t */
    uint8_t gm_l21; /* is_tied */
    uint8_t gm_l22; /* inval */
    uint8_t gm_l23; /* is_const */
    gm_b16_8 gm_l25; /* owned */
    uint64_t gm_l26; /* r */
    void * gm_l28; /* sum */
    gm_b16_8 gm_l29; /* places */
    uint8_t gm_l30; /* whole */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    gm_tf1bjg81u0glv gm_l33; /* x */
    uint64_t gm_l34; /* r */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    gm_tf1bjg81u0glv gm_l37; /* x */
    uint64_t gm_l39; /* r */
    uint64_t gm_l40; /* i */
    GM_STACK_CHECK(&F, 3040u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&gm_l4, a4, sizeof gm_l4);
    gm_l5 = a5;
    uint8_t gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    gm_t53at80pfdus3 gm_l45;
    gm_b16_8 gm_l46;
    uint8_t gm_l47;
    gm_b16_8 gm_l48;
    uint8_t gm_l49;
    uint8_t gm_l50;
    {
        memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l4), 32);
        void * t64 = gm_l0;
        void * t65 = GM_LD(void *, ((uint8_t *)t64));
        uint32_t t66 = gm_l2;
        gm_f_dv_contract_unqgt56((void *)&F.l7, t65, t66);
        gm_l8 = ((void *)0);
        {
            {
                void * t67 = gm_l0;
                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t67) + 352));
                if (!t68) {
                    goto gm_lb2;
                }
                {
                    {
                        uint8_t t69 = (uint8_t)((((uint8_t *)&F.l7))[8] != 0);
                        if (t69) {
                            goto gm_lb4;
                        }
                        gm_l41 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l41 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1289, 18);
                }
gm_lb3:;
                uint8_t t70 = gm_l41;
                if (!t70) {
                    goto gm_lb2;
                }
                uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
                uint8_t t72 = ((t71 == ((uint64_t)0ULL)));
                if (!t72) {
                    goto gm_lb2;
                }
                void * t73 = gm_l0;
                void * t74 = GM_LD(void *, ((uint8_t *)t73));
                uint32_t t75 = gm_l2;
                uint32_t t76 = gm_f_dv_template_7a1e1ms(t74, t75);
                uint64_t t77 = (uint64_t)t76;
                void * t78 = gm_l0;
                uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t78) + 360) + 8));
                uint8_t t80 = (t77 < t79);
                if (!t80) {
                    goto gm_lb2;
                }
                void * t81 = gm_l0;
                void * t82 = GM_LD(void *, (((uint8_t *)t81) + 360));
                uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 360) + 8));
                void * t84 = gm_l0;
                void * t85 = GM_LD(void *, ((uint8_t *)t84));
                uint32_t t86 = gm_l2;
                uint32_t t87 = gm_f_dv_template_7a1e1ms(t85, t86);
                if ((uintptr_t)t87 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t87, t83, gm_srcu88u81mgf56v, 1290, 17);
                void * t88 = (void *)(((uint8_t *)t82) + (uintptr_t)t87 * 40);
                gm_l9 = t88;
                void * t89 = gm_l9;
                {
                    {
                        uint8_t t90 = (uint8_t)(((((uint8_t *)t89) + 16))[8] != 0);
                        if (t90) {
                            goto gm_lb7;
                        }
                        gm_l43 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l43 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1291, 12);
                }
gm_lb6:;
                uint8_t t91 = gm_l43;
                if (t91) {
                    gm_l42 = ((uint8_t)1);
                } else {
                    void * t92 = gm_l9;
                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t92) + 8));
                    uint8_t t94 = (t93 > ((uint64_t)0ULL));
                    gm_l42 = t94;
                }
                uint8_t t95 = gm_l42;
                if (t95) {
                    void * t96 = gm_l9;
                    gm_l8 = t96;
                    void * t97 = gm_l9;
                    gm_tf5srh4mp4b3i t98 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)t97) + 16));
                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&F.l7), t98);
                    void * t99 = gm_l9;
                    gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)t99));
                    gm_l10 = t100;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t101 = gm_l11;
                            uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t103 = (t101 < t102);
                            if (!t103) {
                                goto gm_lb9;
                            }
                            {
                                void * t104 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t106 = gm_l11;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)t104) + (uintptr_t)t106 * 24), 24);
                                        uint64_t t107 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                                        uint8_t t108 = (t107 < ((uint64_t)64ULL));
                                        if (t108) {
                                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
                                            uint64_t t110 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                                            uint32_t t111 = (uint32_t)t110;
                                            unsigned __int128 n112 = (unsigned __int128)t111;
                                            if (n112 >= 64) gm_trap_shift((uint64_t)n112, "u64", gm_srcu88u81mgf56v, 1295, 50);
                                            uint64_t r113 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n112);
                                            bool o114 = (uint64_t)(r113 >> (int)n112) != ((uint64_t)1ULL);
                                            if (o114) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 1295, 50);
                                            uint64_t t115 = r113;
                                            uint64_t t116 = (uint64_t)(t109 | t115);
                                            GM_ST(uint64_t, (((uint8_t *)&F.l7) + 32), t116);
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1294, 13);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t117 = gm_l11;
                            uint64_t r118; bool o119 = __builtin_add_overflow(t117, ((uint64_t)1ULL), &r118);
                            uint64_t t120 = r118;
                            gm_l11 = t120;
                        }
                    }
gm_lb9:;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t121 = gm_l0;
        void * t122 = gm_l1;
        gm_b16_8 t123 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t121, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t123;
        gm_b16_8 t124 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&t124));
        gm_l14 = t125;
        gm_b16_8 t126 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
        gm_l15 = t127;
        gm_tf5srh4mp4b3i t128;
        memset(&t128, 0, sizeof t128);
        gm_l16 = t128;
        gm_l18 = ((uint64_t)0ULL);
        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        gm_l17 = t129;
        {
            for (;;) {
                {
                    uint64_t t130 = gm_l18;
                    uint64_t t131 = gm_l17;
                    uint8_t t132 = (t130 < t131);
                    if (!t132) {
                        goto gm_lb14;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t133 = gm_l18;
                                        gm_l19 = t133;
                                        {
                                            {
                                                uint8_t t134 = (uint8_t)((((uint8_t *)&F.l7))[8] != 0);
                                                if (!t134) {
                                                    goto gm_lb20;
                                                }
                                                uint64_t t135 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                                                gm_l20 = t135;
                                                uint64_t t136 = gm_l20;
                                                uint64_t t137 = gm_l19;
                                                uint8_t t138 = ((t136 == t137));
                                                gm_l21 = t138;
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_l21 = ((uint8_t)0);
                                        }
gm_lb19:;
                                        uint64_t t139 = gm_l19;
                                        uint8_t t140 = (t139 < ((uint64_t)64ULL));
                                        if (t140) {
                                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 32));
                                            uint64_t t142 = gm_l19;
                                            unsigned __int128 n143 = (unsigned __int128)t142;
                                            if (n143 >= 64) gm_trap_shift((uint64_t)n143, "u64", gm_srcu88u81mgf56v, 1305, 46);
                                            uint64_t r144 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n143);
                                            bool o145 = (uint64_t)(r144 >> (int)n143) != ((uint64_t)1ULL);
                                            if (o145) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 1305, 46);
                                            uint64_t t146 = r144;
                                            uint64_t t147 = (uint64_t)(t141 & t146);
                                            uint8_t t148 = (!(t147 == ((uint64_t)0ULL)));
                                            gm_l44 = t148;
                                        } else {
                                            gm_l44 = ((uint8_t)0);
                                        }
                                        uint8_t t149 = gm_l44;
                                        gm_l22 = t149;
                                        {
                                            {
                                                uint8_t t150 = gm_l21;
                                                uint8_t t151 = (uint8_t)!t150;
                                                if (!t151) {
                                                    goto gm_lb22;
                                                }
                                                uint8_t t152 = gm_l22;
                                                uint8_t t153 = (uint8_t)!t152;
                                                if (!t153) {
                                                    goto gm_lb22;
                                                }
                                                {
                                                    {
                                                        {
                                                            void * t154 = gm_l0;
                                                            void * t155 = GM_LD(void *, ((uint8_t *)t154));
                                                            void * t156 = (void *)(((uint8_t *)t155) + 8);
                                                            void * t157 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                            uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                                            uint64_t t159 = gm_l19;
                                                            gm_t88rcucg1b7uk t160 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t157) + (uintptr_t)t159 * 88));
                                                            gm_f_kind_jcnt4hm((void *)&gm_l45, t156, GM_CONV(gm_csguankko4lmhd, t160));
                                                        }
                                                        uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                                                        uint8_t t162 = (uint8_t)(t161 == ((uint8_t)8ULL));
                                                        if (!t162) {
                                                            goto gm_lb24;
                                                        }
                                                        uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 8));
                                                        gm_l23 = t163;
                                                        uint8_t t164 = gm_l23;
                                                        uint8_t t165 = (uint8_t)!t164;
                                                        if (!t165) {
                                                            goto gm_lb24;
                                                        }
                                                        {
                                                            gm_b16_8 t166 = gm_l15;
                                                            void * t167 = gm_l0;
                                                            void * t168 = gm_l0;
                                                            void * t169 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                            uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                                            uint64_t t171 = gm_l19;
                                                            void * t172 = (void *)(((uint8_t *)t169) + (uintptr_t)t171 * 88);
                                                            void * t173 = (void *)((uint8_t *)&gm_l6);
                                                            gm_t5nari8e8p9vm t174;
                                                            gm_f_dv_arg_ho7oghn((void *)&t174, (void *)NULL, cx, NULL, t168, t172, t173);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t175 = gm_f_dv_owned_below_c6hkk3m((void *)NULL, cx, NULL, t167, &t174);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t176 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t166, t175);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l15 = t176;
                                                        }
                                                        goto gm_lb23;
                                                    }
gm_lb24:;
                                                    {
                                                        void * t177 = gm_l0;
                                                        void * t178 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                                        uint64_t t180 = gm_l19;
                                                        void * t181 = (void *)(((uint8_t *)t178) + (uintptr_t)t180 * 88);
                                                        gm_tqirj3ij6h0r0 t182;
                                                        gm_f_dv_expr_6g5847r((void *)&t182, (void *)NULL, cx, NULL, t177, t181, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l6)), ((void *)0));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l6 = t182;
                                                    }
                                                }
gm_lb23:;
                                                goto gm_lb16;
                                            }
gm_lb22:;
                                        }
gm_lb21:;
                                    }
                                    {
                                        void * t183 = gm_l0;
                                        void * t184 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t186 = gm_l19;
                                        void * t187 = (void *)(((uint8_t *)t184) + (uintptr_t)t186 * 88);
                                        void * t188 = (void *)((uint8_t *)&gm_l6);
                                        gm_f_dv_arg_ho7oghn((void *)&F.l24, (void *)NULL, cx, NULL, t183, t187, t188);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        {
                                            {
                                                uint8_t t189 = gm_l21;
                                                if (!t189) {
                                                    goto gm_lb26;
                                                }
                                                void * t190 = gm_l0;
                                                void * t191 = GM_LD(void *, ((uint8_t *)t190));
                                                void * t192 = gm_l1;
                                                gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t192));
                                                uint8_t t194 = gm_f_holds_pointer_1dahvp2(t191, GM_CONV(gm_csguankko4lmhd, t193));
                                                if (!t194) {
                                                    goto gm_lb26;
                                                }
                                                gm_b16_8 t195 = gm_f_empty_slice_84b0b46();
                                                gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&t195));
                                                gm_l25 = t196;
                                                {
                                                    {
                                                        uint8_t t197 = (uint8_t)(((((uint8_t *)&F.l24) + 16))[8] != 0);
                                                        if (!t197) {
                                                            goto gm_lb28;
                                                        }
                                                        uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)&F.l24) + 16));
                                                        gm_l26 = t198;
                                                        gm_trqfvmjtt4sij t199;
                                                        gm_f_list_go2qg0b((void *)&t199, (void *)NULL, cx, NULL);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        F.l27 = t199;
                                                        void * t200 = (void *)((uint8_t *)&F.l27);
                                                        gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)&F.l24) + 32));
                                                        gm_b0_1 t202 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t200, t201);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t203 = (void *)((uint8_t *)&F.l27);
                                                        gm_b16_8 t204 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                                                        gm_b0_1 t205 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t203, t204);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t206 = gm_l0;
                                                        uint64_t t207 = gm_l26;
                                                        gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                                        gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&t208));
                                                        uint64_t t210 = gm_f_dv_owned_at_gjbdejg((void *)NULL, cx, NULL, t206, t207, t209);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t211 = gm_f_dv_one_pe4rln6((void *)NULL, cx, NULL, t210);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l25 = t211;
                                                        goto gm_lb27;
                                                    }
gm_lb28:;
                                                }
gm_lb27:;
                                                {
                                                    {
                                                        uint64_t t212 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 16) + 8));
                                                        uint8_t t213 = ((t212 == ((uint64_t)0ULL)));
                                                        if (!t213) {
                                                            goto gm_lb30;
                                                        }
                                                        void * t214 = gm_l0;
                                                        void * t215 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                                        uint64_t t216 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                                        uint64_t t217 = gm_l19;
                                                        gm_t88rcucg1b7uk t218 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t215) + (uintptr_t)t217 * 88));
                                                        uint8_t t219 = gm_f_dv_points_into_3b4li4a(t214, GM_CONV(gm_csguankko4lmhd, t218));
                                                        if (!t219) {
                                                            goto gm_lb30;
                                                        }
                                                        gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                                        gm_b16_8 t221 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t220);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t222 = gm_l25;
                                                        gm_b16_8 t223 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t221, t222);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l46 = t223;
                                                        goto gm_lb29;
                                                    }
gm_lb30:;
                                                    gm_b16_8 t224 = gm_l25;
                                                    gm_l46 = t224;
                                                }
gm_lb29:;
                                                gm_b16_8 t225 = gm_l46;
                                                gm_l13 = t225;
                                                goto gm_lb25;
                                            }
gm_lb26:;
                                        }
gm_lb25:;
                                    }
                                    {
                                        uint8_t t226 = gm_l22;
                                        if (t226) {
                                            {
                                                {
                                                    uint8_t t227 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                                                    if (!t227) {
                                                        goto gm_lb32;
                                                    }
                                                    void * t228 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                    gm_l28 = t228;
                                                    void * t229 = gm_l28;
                                                    gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)t229));
                                                    gm_l29 = t230;
                                                    goto gm_lb31;
                                                }
gm_lb32:;
                                                void * t231 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                                                gm_b16_8 t232 = gm_f_dv_declared_inval_laje1uj((void *)NULL, cx, NULL, t231);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l29 = t232;
                                            }
gm_lb31:;
                                            {
                                                {
                                                    uint8_t t233 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                                                    if (t233) {
                                                        goto gm_lb34;
                                                    }
                                                    gm_l30 = ((uint8_t)1);
                                                    goto gm_lb33;
                                                }
gm_lb34:;
                                                {
                                                    gm_l30 = ((uint8_t)0);
                                                    goto gm_lb33;
                                                }
gm_lb35:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1334, 22);
                                            }
gm_lb33:;
                                            gm_b16_8 t234 = gm_l29;
                                            gm_l31 = t234;
                                            gm_l32 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t235 = gm_l32;
                                                    uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                    uint8_t t237 = (t235 < t236);
                                                    if (!t237) {
                                                        goto gm_lb36;
                                                    }
                                                    {
                                                        void * t238 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                                        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                                        uint64_t t240 = gm_l32;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&gm_l33), (((uint8_t *)t238) + (uintptr_t)t240 * 24), 24);
                                                                {
                                                                    {
                                                                        uint64_t t241 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                                        uint64_t t242 = gm_l19;
                                                                        uint8_t t243 = ((t241 == t242));
                                                                        if (!t243) {
                                                                            goto gm_lb42;
                                                                        }
                                                                        uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)&gm_l33) + 8) + 8));
                                                                        uint8_t t245 = (t244 > ((uint64_t)0ULL));
                                                                        if (!t245) {
                                                                            goto gm_lb42;
                                                                        }
                                                                        gm_l30 = ((uint8_t)0);
                                                                        goto gm_lb41;
                                                                    }
gm_lb42:;
                                                                }
gm_lb41:;
                                                                goto gm_lb39;
                                                            }
gm_lb40:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1335, 13);
                                                        }
gm_lb39:;
                                                    }
gm_lb38:;
                                                    uint64_t t246 = gm_l32;
                                                    uint64_t r247; bool o248 = __builtin_add_overflow(t246, ((uint64_t)1ULL), &r247);
                                                    uint64_t t249 = r247;
                                                    gm_l32 = t249;
                                                }
                                            }
gm_lb36:;
                                            uint8_t t250 = gm_l30;
                                            uint8_t t251 = (uint8_t)!t250;
                                            if (t251) {
                                                {
                                                    {
                                                        uint8_t t252 = (uint8_t)(((((uint8_t *)&F.l24) + 16))[8] != 0);
                                                        if (!t252) {
                                                            goto gm_lb44;
                                                        }
                                                        uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&F.l24) + 16));
                                                        gm_l34 = t253;
                                                        gm_b16_8 t254 = gm_l29;
                                                        gm_l35 = t254;
                                                        gm_l36 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t255 = gm_l36;
                                                                uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                                uint8_t t257 = (t255 < t256);
                                                                if (!t257) {
                                                                    goto gm_lb45;
                                                                }
                                                                {
                                                                    void * t258 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                                    uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                                    uint64_t t260 = gm_l36;
                                                                    {
                                                                        {
                                                                            {
                                                                                memmove(((uint8_t *)&gm_l37), (((uint8_t *)t258) + (uintptr_t)t260 * 24), 24);
                                                                            }
                                                                            uint64_t t261 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                                                                            uint64_t t262 = gm_l19;
                                                                            uint8_t t263 = (!(t261 == t262));
                                                                            if (t263) {
                                                                                goto gm_lb47;
                                                                            }
                                                                            {
                                                                                gm_trqfvmjtt4sij t264;
                                                                                gm_f_list_go2qg0b((void *)&t264, (void *)NULL, cx, NULL);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                F.l38 = t264;
                                                                            }
                                                                            void * t265 = (void *)((uint8_t *)&F.l38);
                                                                            gm_b16_8 t266 = GM_LD(gm_b16_8, (((uint8_t *)&F.l24) + 32));
                                                                            gm_b0_1 t267 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t265, t266);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t268 = (void *)((uint8_t *)&F.l38);
                                                                            gm_b16_8 t269 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l37) + 8));
                                                                            gm_b0_1 t270 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t268, t269);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t271 = gm_l14;
                                                                            void * t272 = gm_l0;
                                                                            uint64_t t273 = gm_l34;
                                                                            gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                                                                            gm_b16_8 t275 = GM_LD(gm_b16_8, ((uint8_t *)&t274));
                                                                            gm_b16_8 t276 = gm_f_dv_owned_under_b0d8s2n((void *)NULL, cx, NULL, t272, t273, t275);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t277 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t271, t276);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_l14 = t277;
                                                                            void * t278 = gm_l0;
                                                                            uint64_t t279 = gm_l34;
                                                                            gm_b16_8 t280 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                                                                            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                                                                            gm_b0_1 t282 = gm_f_dv_note_place_n3m4bbk((void *)NULL, cx, NULL, t278, t279, t281);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            goto gm_lb48;
                                                                        }
gm_lb49:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1340, 21);
                                                                    }
gm_lb48:;
                                                                }
gm_lb47:;
                                                                uint64_t t283 = gm_l36;
                                                                uint64_t r284; bool o285 = __builtin_add_overflow(t283, ((uint64_t)1ULL), &r284);
                                                                uint64_t t286 = r284;
                                                                gm_l36 = t286;
                                                            }
                                                        }
gm_lb45:;
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                }
gm_lb43:;
                                            } else {
                                                gm_b16_8 t287 = gm_l14;
                                                void * t288 = gm_l0;
                                                gm_b16_8 t289 = gm_f_dv_owned_below_c6hkk3m((void *)NULL, cx, NULL, t288, &(*(gm_t5nari8e8p9vm *)((uint8_t *)&F.l24)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t290 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t287, t289);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l14 = t290;
                                                {
                                                    {
                                                        uint8_t t291 = (uint8_t)(((((uint8_t *)&F.l24) + 16))[8] != 0);
                                                        if (!t291) {
                                                            goto gm_lb51;
                                                        }
                                                        uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&F.l24) + 16));
                                                        gm_l39 = t292;
                                                        void * t293 = gm_l0;
                                                        uint64_t t294 = gm_l39;
                                                        gm_b16_8 t295 = GM_LD(gm_b16_8, (((uint8_t *)&F.l24) + 32));
                                                        gm_b0_1 t296 = gm_f_dv_note_place_n3m4bbk((void *)NULL, cx, NULL, t293, t294, t295);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb50;
                                                    }
gm_lb51:;
                                                }
gm_lb50:;
                                            }
                                            {
                                                {
                                                    uint8_t t297 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                                                    if (t297) {
                                                        goto gm_lb53;
                                                    }
                                                    gm_l47 = ((uint8_t)1);
                                                    goto gm_lb52;
                                                }
gm_lb53:;
                                                {
                                                    gm_l47 = ((uint8_t)0);
                                                    goto gm_lb52;
                                                }
gm_lb54:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1353, 16);
                                            }
gm_lb52:;
                                            uint8_t t298 = gm_l47;
                                            if (t298) {
                                                uint64_t t299 = gm_l19;
                                                gm_tf5srh4mp4b3i t300;
                                                GM_ST(uint8_t, (uint8_t *)&t300 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t300 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t300 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t300), t299);
                                                ((uint8_t *)&t300)[8] = 1;
                                                gm_l16 = t300;
                                            }
                                        }
                                    }
                                    {
                                        goto gm_lb17;
                                    }
                                }
gm_lb18:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1303, 5);
                            }
                        }
gm_lb17:;
                    }
gm_lb16:;
                }
                {
                    uint64_t t301 = gm_l18;
                    uint64_t r302; bool o303 = __builtin_add_overflow(t301, ((uint64_t)1ULL), &r302);
                    uint64_t t304 = r302;
                    gm_l18 = t304;
                }
            }
        }
gm_lb14:;
    }
    {
        void * t305 = gm_l0;
        gm_b16_8 t306 = gm_l15;
        gm_tqirj3ij6h0r0 t307;
        gm_f_dv_forget_r56nvhf((void *)&t307, (void *)NULL, cx, NULL, t305, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l6)), t306);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t307;
        uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
        uint8_t t309 = (t308 > ((uint64_t)0ULL));
        if (t309) {
            uint8_t t310 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (t310) {
                uint64_t t311 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                gm_l40 = t311;
            } else {
                gm_l40 = ((uint64_t)0ULL);
            }
            {
                void * t312 = gm_l0;
                gm_b16_8 t313 = gm_l14;
                void * t314 = gm_l1;
                gm_tl874t2atnlh3 t315 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t314) + 72));
                void * t316 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)t316));
                gm_tqirj3ij6h0r0 t318 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l6));
                {
                    {
                        uint8_t t319 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                        if (t319) {
                            goto gm_lb56;
                        }
                        gm_l49 = ((uint8_t)1);
                        goto gm_lb55;
                    }
gm_lb56:;
                    {
                        gm_l49 = ((uint8_t)0);
                        goto gm_lb55;
                    }
gm_lb57:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1359, 116);
                }
gm_lb55:;
                uint8_t t320 = gm_l49;
                if (t320) {
                    void * t321 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                    void * t322 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                    uint64_t t323 = gm_l40;
                    gm_b16_8 t324 = gm_f_dv_param_name_71qd3qp(t322, t323);
                    gm_b16_8 t325 = gm_f_dv_inval_text_vdd29fa((void *)NULL, cx, NULL, t321, t324);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l48 = t325;
                } else {
                    void * t326 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                    uint64_t t327 = gm_l40;
                    gm_b16_8 t328 = gm_f_dv_param_name_71qd3qp(t326, t327);
                    gm_l48 = t328;
                }
                gm_b16_8 t329 = gm_l48;
                gm_t6j6smj7qoctu t330;
                GM_ST(gm_b16_8, ((uint8_t *)&t330 + 0), t317);
                GM_ST(gm_b16_8, ((uint8_t *)&t330 + 16), t329);
                gm_ttu09lij36f8c t331;
                GM_ST(uint8_t, (uint8_t *)&t331 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&t331 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t331 + 36, 0);
                GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t331), t330);
                ((uint8_t *)&t331)[32] = 1;
                {
                    {
                        uint8_t t332 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                        if (t332) {
                            goto gm_lb59;
                        }
                        gm_l50 = ((uint8_t)0);
                        goto gm_lb58;
                    }
gm_lb59:;
                    {
                        gm_l50 = ((uint8_t)1);
                        goto gm_lb58;
                    }
gm_lb60:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1359, 228);
                }
gm_lb58:;
                uint8_t t333 = gm_l50;
                gm_tj0ci0orfvb0u t334;
                GM_ST(uint8_t, (uint8_t *)&t334 + 13, 0);
                GM_ST(uint16_t, (uint8_t *)&t334 + 14, 0);
                GM_ST(uint32_t, (uint8_t *)&t334 + 20, 0);
                GM_ST(uint8_t, (uint8_t *)&t334 + 65, 0);
                GM_ST(uint16_t, (uint8_t *)&t334 + 66, 0);
                GM_ST(uint32_t, (uint8_t *)&t334 + 68, 0);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t334 + 0), t315);
                GM_ST(uint8_t, ((uint8_t *)&t334 + 12), ((uint8_t)0));
                GM_ST(uint32_t, ((uint8_t *)&t334 + 16), ((uint32_t)0ULL));
                GM_ST(gm_ttu09lij36f8c, ((uint8_t *)&t334 + 24), t331);
                GM_ST(uint8_t, ((uint8_t *)&t334 + 64), t333);
                gm_tqirj3ij6h0r0 t335;
                gm_f_dv_kill_cu5foc1((void *)&t335, (void *)NULL, cx, NULL, t312, &t318, t313, &t334);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t335;
            }
        }
        {
            {
                void * t336 = gm_l0;
                uint64_t t337 = GM_LD(uint64_t, ((((uint8_t *)t336) + 272) + 8));
                uint8_t t338 = (t337 > ((uint64_t)0ULL));
                if (!t338) {
                    goto gm_lb62;
                }
                void * t339 = gm_l0;
                void * t340 = GM_LD(void *, ((uint8_t *)t339));
                uint32_t t341 = gm_l2;
                uint8_t t342 = gm_f_dv_allocates_lmho7ge(t340, t341);
                if (!t342) {
                    goto gm_lb62;
                }
                gm_b16_8 t343 = gm_l13;
                void * t344 = gm_l0;
                void * t345 = GM_LD(void *, (((uint8_t *)t344) + 272));
                uint64_t t346 = GM_LD(uint64_t, ((((uint8_t *)t344) + 272) + 8));
                void * t347 = gm_l0;
                uint64_t t348 = GM_LD(uint64_t, ((((uint8_t *)t347) + 272) + 8));
                uint64_t r349; bool o350 = __builtin_sub_overflow(t348, ((uint64_t)1ULL), &r349);
                if (o350) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 1362, 45);
                uint64_t t351 = r349;
                if ((uintptr_t)t351 >= (uintptr_t)(t346)) gm_trap_index((uintptr_t)t351, t346, gm_srcu88u81mgf56v, 1362, 35);
                gm_b16_8 t352 = GM_LD(gm_b16_8, (((uint8_t *)t345) + (uintptr_t)t351 * 16));
                gm_b16_8 t353 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t343, t352);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t353;
                goto gm_lb61;
            }
gm_lb62:;
        }
gm_lb61:;
    }
    {
        void * t354 = gm_l5;
        void * t355 = gm_l1;
        gm_b16_8 t356 = gm_l13;
        gm_b0_1 t357 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t354, t355, t356);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_check_leaves_kgt1i86(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_dv_check_leaves_kgt1i86 F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* leaves */
    gm_t9qkh0rsooc8d gm_l2; /* how */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tkaapcii86udk gm_l5; /* leaf */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* a */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t6j6smj7qoctu gm_l15; /* c */
    gm_b16_8 gm_l16; /* msg */
    gm_b16_8 gm_l17; /* msg */
    gm_b16_8 gm_l18; /* name */
    gm_b16_8 gm_l19; /* what */
    gm_b16_8 gm_l20; /* msg */
    GM_STACK_CHECK(&F, 1598u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l21;
    {
        void * t34 = gm_l0;
        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t34) + 352));
        if (t35) {
            gm_t9qkh0rsooc8d t36 = gm_l2;
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&t36) + 0));
            uint8_t t38 = (uint8_t)((t37 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)2ULL));
            if (t38) {
                void * t40 = gm_l0;
                gm_b16_8 t41 = gm_l1;
                gm_b0_1 t42 = gm_f_dv_note_returned_mcpeefd((void *)NULL, cx, NULL, t40, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        gm_b16_8 t43 = gm_l1;
        gm_l3 = t43;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t44 = gm_l4;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t46 = (t44 < t45);
                if (!t46) {
                    goto gm_lb1;
                }
                {
                    void * t47 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t49 = gm_l4;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l5), (((uint8_t *)t47) + (uintptr_t)t49 * 24), 24);
                            }
                            gm_t9qkh0rsooc8d t50 = gm_l2;
                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
                            uint8_t t52 = (uint8_t)((t51 == ((uint8_t)2ULL)));
                            gm_t9qkh0rsooc8d t53;
                            GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)2ULL));
                            if (t52) {
                                gm_trqfvmjtt4sij t54;
                                gm_f_list_hddcdrs((void *)&t54, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l6 = t54;
                                void * t55 = gm_l0;
                                void * t56 = GM_LD(void *, ((uint8_t *)t55));
                                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                void * t58 = (void *)((uint8_t *)&F.l6);
                                gm_b0_1 t59 = gm_f_d_held_nduio4j((void *)NULL, cx, NULL, t56, t57, ((uint8_t)0), t58);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                uint8_t t61 = (t60 > ((uint64_t)0ULL));
                                if (t61) {
                                    goto gm_lb3;
                                }
                            }
                            {
                                memset(&F.l7, 0, sizeof F.l7);
                            }
                            gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                            gm_l8 = t62;
                            gm_l9 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t63 = gm_l9;
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint8_t t65 = (t63 < t64);
                                    if (!t65) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint64_t t68 = gm_l9;
                                        {
                                            {
                                                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t66) + (uintptr_t)t68 * 8));
                                                gm_l10 = t69;
                                                {
                                                    {
                                                        uint8_t t70 = (uint8_t)((((uint8_t *)&F.l7))[72] != 0);
                                                        if (t70) {
                                                            goto gm_lb12;
                                                        }
                                                        gm_l21 = ((uint8_t)0);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                    {
                                                        gm_l21 = ((uint8_t)1);
                                                        goto gm_lb11;
                                                    }
gm_lb13:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 705, 16);
                                                }
gm_lb11:;
                                                uint8_t t71 = gm_l21;
                                                if (t71) {
                                                    goto gm_lb6;
                                                }
                                                void * t72 = gm_l0;
                                                gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t72) + 176));
                                                gm_l11 = t73;
                                                gm_l12 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t74 = gm_l12;
                                                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                        uint8_t t76 = (t74 < t75);
                                                        if (!t76) {
                                                            goto gm_lb14;
                                                        }
                                                        {
                                                            void * t77 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                            uint64_t t79 = gm_l12;
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&F.l13), (((uint8_t *)t77) + (uintptr_t)t79 * 80), 80);
                                                                    uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&F.l13));
                                                                    uint64_t t81 = gm_l10;
                                                                    uint8_t t82 = ((t80 == t81));
                                                                    if (t82) {
                                                                        {
                                                                            gm_tj0ci0orfvb0u t83 = GM_LD(gm_tj0ci0orfvb0u, (((uint8_t *)&F.l13) + 8));
                                                                            GM_ST(uint8_t, (uint8_t *)&F.l7 + 73, 0);
                                                                            GM_ST(uint16_t, (uint8_t *)&F.l7 + 74, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&F.l7 + 76, 0);
                                                                            GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&F.l7), t83);
                                                                            ((uint8_t *)&F.l7)[72] = 1;
                                                                        }
                                                                        goto gm_lb14;
                                                                    }
                                                                    goto gm_lb17;
                                                                }
gm_lb18:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 706, 13);
                                                            }
gm_lb17:;
                                                        }
gm_lb16:;
                                                        uint64_t t84 = gm_l12;
                                                        uint64_t r85; bool o86 = __builtin_add_overflow(t84, ((uint64_t)1ULL), &r85);
                                                        uint64_t t87 = r85;
                                                        gm_l12 = t87;
                                                    }
                                                }
gm_lb14:;
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 704, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t88 = gm_l9;
                                    uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                                    uint64_t t91 = r89;
                                    gm_l9 = t91;
                                }
                            }
gm_lb6:;
                            uint8_t t92 = (uint8_t)((((uint8_t *)&F.l7))[72] != 0);
                            if (t92) {
                                memmove(((uint8_t *)&F.l14), ((uint8_t *)&F.l7), 72);
                            } else {
                                goto gm_lb3;
                            }
                            {
                                {
                                    uint8_t t93 = (uint8_t)(((((uint8_t *)&F.l14) + 24))[32] != 0);
                                    if (!t93) {
                                        goto gm_lb20;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l15), (((uint8_t *)&F.l14) + 24), 32);
                                    }
                                    {
                                        {
                                            uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                            uint8_t t95 = (uint8_t)(t94 == ((uint8_t)2ULL));
                                            if (!t95) {
                                                goto gm_lb22;
                                            }
                                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                                            gm_tnpifv20irnph t97;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t96);
                                            gm_b16_8 t98 = gm_f_format_202lhic((void *)NULL, cx, NULL, t97);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l16 = t98;
                                            goto gm_lb21;
                                        }
gm_lb22:;
                                        {
                                            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                                            if (!t100) {
                                                goto gm_lb23;
                                            }
                                            gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                                            gm_tnpifv20irnph t102;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t101);
                                            gm_b16_8 t103 = gm_f_format_c41jmdl((void *)NULL, cx, NULL, t102);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l16 = t103;
                                            goto gm_lb21;
                                        }
gm_lb23:;
                                        {
                                            uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)1ULL));
                                            if (!t105) {
                                                goto gm_lb24;
                                            }
                                            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                                            gm_tnpifv20irnph t107;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t107 + 0), t106);
                                            gm_b16_8 t108 = gm_f_format_faehmr0((void *)NULL, cx, NULL, t107);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l16 = t108;
                                            goto gm_lb21;
                                        }
gm_lb24:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 715, 20);
                                    }
gm_lb21:;
                                    {
                                        void * t109 = gm_l0;
                                        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        gm_tl874t2atnlh3 t111 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t110) + 72));
                                        gm_b16_8 t112 = gm_l16;
                                        gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                                        gm_tl874t2atnlh3 t114 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l14));
                                        gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                                        gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 16));
                                        gm_t6j6smj7qoctu t117;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 0), t115);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t117 + 16), t116);
                                        gm_b16_8 t118 = gm_f_format_c79chbu((void *)NULL, cx, NULL, &t117);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                                        gm_b0_1 t120 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t109, t111, t113, t114, t119);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb3;
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 12));
                            if (t121) {
                                {
                                    {
                                        uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t123 = (uint8_t)(t122 == ((uint8_t)2ULL));
                                        if (!t123) {
                                            goto gm_lb26;
                                        }
                                        gm_b16_8 t124;
                                        GM_ST(void *, (uint8_t *)&t124, (void *)(gm_shmevjhqofrf3));
                                        GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(93));
                                        gm_l17 = t124;
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                    {
                                        uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t126 = (uint8_t)(t125 == ((uint8_t)0ULL));
                                        if (!t126) {
                                            goto gm_lb27;
                                        }
                                        gm_b16_8 t127;
                                        GM_ST(void *, (uint8_t *)&t127, (void *)(gm_sk4ro9m1bc5ck));
                                        GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(97));
                                        gm_l17 = t127;
                                        goto gm_lb25;
                                    }
gm_lb27:;
                                    {
                                        uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t129 = (uint8_t)(t128 == ((uint8_t)1ULL));
                                        if (!t129) {
                                            goto gm_lb28;
                                        }
                                        gm_b16_8 t130;
                                        GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s9i6iljekpsu5));
                                        GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(86));
                                        gm_l17 = t130;
                                        goto gm_lb25;
                                    }
gm_lb28:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 724, 20);
                                }
gm_lb25:;
                                void * t131 = gm_l0;
                                void * t132 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                gm_tl874t2atnlh3 t133 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t132) + 72));
                                gm_b16_8 t134 = gm_l17;
                                gm_tl874t2atnlh3 t135 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l14));
                                gm_b16_8 t136;
                                GM_ST(void *, (uint8_t *)&t136, (void *)(gm_s6ufoan0a9t6u));
                                GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(10));
                                gm_b0_1 t137 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t131, t133, t134, t135, t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
                            void * t138 = gm_l0;
                            void * t139 = GM_LD(void *, (((uint8_t *)t138) + 8));
                            void * t140 = GM_LD(void *, (((uint8_t *)t139) + 24));
                            uint64_t t141 = GM_LD(uint64_t, ((((uint8_t *)t139) + 24) + 8));
                            uint32_t t142 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 16));
                            if ((uintptr_t)t142 >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)t142, t141, gm_srcu88u81mgf56v, 732, 17);
                            gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)t140) + (uintptr_t)t142 * 40));
                            gm_l18 = t143;
                            gm_b16_8 t144 = gm_l18;
                            uint8_t t145 = gm_f_dv_named_fpdegd8(t144);
                            uint8_t t146 = (uint8_t)!t145;
                            if (t146) {
                                goto gm_lb3;
                            }
                            gm_b16_8 t147 = gm_l18;
                            gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)gm_cs1qbc2gaqs));
                            uint8_t t149 = (gm_eq0iqiubfm7e(((uint8_t *)&t147), ((uint8_t *)&t148)));
                            if (t149) {
                                gm_b16_8 t150;
                                GM_ST(void *, (uint8_t *)&t150, (void *)(gm_sdrsmlr43jj0a));
                                GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(17));
                                gm_l19 = t150;
                            } else {
                                gm_b16_8 t151 = gm_l18;
                                gm_tnpifv20irnph t152;
                                GM_ST(gm_b16_8, ((uint8_t *)&t152 + 0), t151);
                                gm_b16_8 t153 = gm_f_format_h4jcodi((void *)NULL, cx, NULL, t152);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                                gm_l19 = t154;
                            }
                            {
                                {
                                    uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t156 = (uint8_t)(t155 == ((uint8_t)2ULL));
                                    if (!t156) {
                                        goto gm_lb30;
                                    }
                                    gm_b16_8 t157 = gm_l19;
                                    gm_b16_8 t158 = gm_l19;
                                    gm_t6j6smj7qoctu t159;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t157);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 16), t158);
                                    gm_b16_8 t160 = gm_f_format_p3vnl30((void *)NULL, cx, NULL, &t159);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l20 = t160;
                                    goto gm_lb29;
                                }
gm_lb30:;
                                {
                                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)0ULL));
                                    if (!t162) {
                                        goto gm_lb31;
                                    }
                                    gm_b16_8 t163 = gm_l19;
                                    gm_tnpifv20irnph t164;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t164 + 0), t163);
                                    gm_b16_8 t165 = gm_f_format_5liq8re((void *)NULL, cx, NULL, t164);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l20 = t165;
                                    goto gm_lb29;
                                }
gm_lb31:;
                                {
                                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)1ULL));
                                    if (!t167) {
                                        goto gm_lb32;
                                    }
                                    gm_b16_8 t168 = gm_l19;
                                    gm_tnpifv20irnph t169;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t169 + 0), t168);
                                    gm_b16_8 t170 = gm_f_format_uuncd9s((void *)NULL, cx, NULL, t169);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l20 = t170;
                                    goto gm_lb29;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 735, 16);
                            }
gm_lb29:;
                            {
                                void * t171 = gm_l0;
                                void * t172 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                gm_tl874t2atnlh3 t173 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t172) + 72));
                                gm_b16_8 t174 = gm_l20;
                                gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&t174));
                                gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l14));
                                void * t177 = gm_l0;
                                gm_b16_8 t178 = gm_f_dv_kill_label_7vk6mov((void *)NULL, cx, NULL, t177, &(*(gm_tj0ci0orfvb0u *)((uint8_t *)&F.l14)), ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t179 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t171, t173, t175, t176, t178);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 695, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t180 = gm_l4;
                uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                uint64_t t183 = r181;
                gm_l4 = t183;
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
inline __attribute__((aligned(4))) void gm_f_dv_cond_v62q81n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_dv_cond_v62q81n F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* cond */
    gm_tqirj3ij6h0r0 gm_l2; /* st */
    gm_tqirj3ij6h0r0 gm_l3; /* pass */
    gm_tqirj3ij6h0r0 gm_l4; /* fail */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tlr9dp305htm7 gm_l7; /* c */
    void * gm_l8; /* x */
    void * gm_l9; /* p */
    void * gm_l10; /* value */
    gm_b16_8 gm_l11; /* a */
    GM_STACK_CHECK(&F, 801u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    {
        memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l2), 32);
    }
    {
        void * t10 = gm_l0;
        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t10) + 240), 32);
    }
    gm_b16_8 t11 = gm_l1;
    gm_l5 = t11;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l6;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t17 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)t15) + (uintptr_t)t17 * 24), 24);
                        {
                            {
                                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                void * t20 = GM_LD(void *, (((uint8_t *)&gm_l7) + 8));
                                gm_l8 = t20;
                                {
                                    void * t21 = gm_l0;
                                    void * t22 = gm_l8;
                                    gm_tqirj3ij6h0r0 t23;
                                    gm_f_dv_expr_6g5847r((void *)&t23, (void *)NULL, cx, NULL, t21, t22, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l3)), ((void *)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l3 = t23;
                                }
                                {
                                    void * t24 = gm_l8;
                                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)3ULL));
                                    if (t26) {
                                        uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 8));
                                        t26 = (uint8_t)(t27 == ((uint8_t)1));
                                    }
                                    uint8_t t28 = (uint8_t)(!t26);
                                    gm_tmun1frmr8p8u t29 = GM_LD(gm_tmun1frmr8p8u, (((uint8_t *)t24) + 8));
                                    gm_tmun1frmr8p8u t30;
                                    memset(&t30, 0, sizeof t30);
                                    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)3ULL));
                                    GM_ST(uint8_t, ((uint8_t *)&t30 + 8), ((uint8_t)1));
                                    if (t28) {
                                        gm_tqirj3ij6h0r0 t31 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                                        gm_tqirj3ij6h0r0 t32 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l3));
                                        gm_f_dv_join_k22s4ur((void *)&gm_l4, (void *)NULL, cx, NULL, &t31, &t32);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)1ULL));
                                if (!t34) {
                                    goto gm_lb8;
                                }
                                void * t35 = GM_LD(void *, (((uint8_t *)&gm_l7) + 8));
                                gm_l9 = t35;
                                void * t36 = GM_LD(void *, ((((uint8_t *)&gm_l7) + 8) + 8));
                                gm_l10 = t36;
                                void * t37 = gm_l0;
                                void * t38 = gm_l10;
                                void * t39 = (void *)((uint8_t *)&gm_l3);
                                gm_b16_8 t40 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t37, t38, t39);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l11 = t40;
                                {
                                    gm_tqirj3ij6h0r0 t41 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                                    gm_tqirj3ij6h0r0 t42 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l3));
                                    gm_f_dv_join_k22s4ur((void *)&gm_l4, (void *)NULL, cx, NULL, &t41, &t42);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t43 = gm_l0;
                                    void * t44 = gm_l9;
                                    gm_b16_8 t45 = gm_l11;
                                    gm_tqirj3ij6h0r0 t46;
                                    gm_f_dv_bind_spmohq8((void *)&t46, (void *)NULL, cx, NULL, t43, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l3)), t44, t45);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l3 = t46;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1383, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1382, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l6;
            uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)1ULL), &r48);
            uint64_t t50 = r48;
            gm_l6 = t50;
        }
    }
gm_lb1:;
    {
        gm_tqirj3ij6h0r0 t51 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l3));
        gm_tqirj3ij6h0r0 t52 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&(*(gm_t5dajn7de3crl *)gm_out) + 0), t51);
        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&(*(gm_t5dajn7de3crl *)gm_out) + 32), t52);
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
__attribute__((aligned(4))) void gm_f_dv_contract_unqgt56(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_contract_unqgt56 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* c */
    void * gm_l2; /* sig */
    uint64_t gm_l4; /* arg */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint32_t gm_l9; /* ti */
    GM_STACK_CHECK_SHALLOW(&F, 605u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l10;
    gm_tgsvmddj3e85e gm_l11;
    uint8_t gm_l12;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 344));
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 344) + 8));
    void * t22 = gm_l0;
    uint32_t t23 = gm_l1;
    uint32_t t24 = gm_f_dv_template_7a1e1ms(t22, t23);
    if ((uintptr_t)t24 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t24, t21, gm_srcu88u81mgf56v, 1185, 13);
    void * t25 = (void *)(((uint8_t *)t20) + (uintptr_t)t24 * 200);
    gm_l2 = t25;
    {
        gm_tf5srh4mp4b3i t26;
        memset(&t26, 0, sizeof t26);
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)gm_cdjioq0c058));
        void * t28 = gm_l2;
        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&F.l3 + 0), t26);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l3 + 16), t27);
        GM_ST(uint64_t, ((uint8_t *)&F.l3 + 32), ((uint64_t)0ULL));
        GM_ST(void *, ((uint8_t *)&F.l3 + 40), t28);
    }
    {
        {
            void * t29 = gm_l2;
            {
                {
                    uint8_t t30 = (uint8_t)(((((uint8_t *)t29) + 132))[4] != 0);
                    if (t30) {
                        goto gm_lb4;
                    }
                    gm_l10 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l10 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1187, 8);
            }
gm_lb3:;
            uint8_t t31 = gm_l10;
            if (!t31) {
                goto gm_lb2;
            }
            void * t32 = gm_l2;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 144));
            uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
            if (!t34) {
                goto gm_lb2;
            }
            memmove(gm_out, ((uint8_t *)&F.l3), 48);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l4 = ((uint64_t)0ULL);
    void * t35 = gm_l2;
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 40));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
    gm_l5 = t37;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l6;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb6;
            }
            {
                {
                    uint64_t t41 = gm_l6;
                    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t44 = gm_l6;
                    gm_t5v0c8ia6a5mo t45 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t42) + (uintptr_t)t44 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l11 + 0), t41);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l11 + 8), t45);
                }
                {
                    {
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                        gm_l7 = t46;
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l11) + 8), 56);
                        {
                            {
                                uint8_t t47 = (uint8_t)(((((uint8_t *)&F.l8) + 40))[4] != 0);
                                if (t47) {
                                    goto gm_lb12;
                                }
                                gm_l12 = ((uint8_t)0);
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                gm_l12 = ((uint8_t)1);
                                goto gm_lb11;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1191, 12);
                        }
gm_lb11:;
                        uint8_t t48 = gm_l12;
                        if (t48) {
                            goto gm_lb8;
                        }
                        {
                            {
                                void * t49 = gm_l2;
                                uint8_t t50 = (uint8_t)(((((uint8_t *)t49) + 132))[4] != 0);
                                if (!t50) {
                                    goto gm_lb15;
                                }
                                uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t49) + 132));
                                gm_l9 = t51;
                                uint32_t t52 = gm_l9;
                                uint64_t t53 = (uint64_t)t52;
                                uint64_t t54 = gm_l7;
                                uint8_t t55 = ((t53 == t54));
                                if (!t55) {
                                    goto gm_lb15;
                                }
                                uint64_t t56 = gm_l4;
                                gm_tf5srh4mp4b3i t57;
                                GM_ST(uint8_t, (uint8_t *)&t57 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t57 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t57 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t57), t56);
                                ((uint8_t *)&t57)[8] = 1;
                                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&F.l3), t57);
                                void * t58 = gm_l2;
                                gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)t58) + 152));
                                GM_ST(gm_b16_8, (((uint8_t *)&F.l3) + 16), t59);
                                goto gm_lb14;
                            }
gm_lb15:;
                        }
gm_lb14:;
                        {
                            {
                                uint64_t t60 = gm_l7;
                                uint8_t t61 = (t60 < ((uint64_t)64ULL));
                                if (!t61) {
                                    goto gm_lb17;
                                }
                                void * t62 = gm_l2;
                                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)t62) + 144));
                                uint64_t t64 = gm_l7;
                                unsigned __int128 n65 = (unsigned __int128)t64;
                                if (n65 >= 64) gm_trap_shift((uint64_t)n65, "u64", gm_srcu88u81mgf56v, 1196, 42);
                                uint64_t r66 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n65);
                                bool o67 = (uint64_t)(r66 >> (int)n65) != ((uint64_t)1ULL);
                                if (o67) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 1196, 42);
                                uint64_t t68 = r66;
                                uint64_t t69 = (uint64_t)(t63 & t68);
                                uint8_t t70 = (!(t69 == ((uint64_t)0ULL)));
                                if (!t70) {
                                    goto gm_lb17;
                                }
                                uint64_t t71 = gm_l4;
                                uint8_t t72 = (t71 < ((uint64_t)64ULL));
                                if (!t72) {
                                    goto gm_lb17;
                                }
                                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 32));
                                uint64_t t74 = gm_l4;
                                unsigned __int128 n75 = (unsigned __int128)t74;
                                if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srcu88u81mgf56v, 1196, 98);
                                uint64_t r76 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n75);
                                bool o77 = (uint64_t)(r76 >> (int)n75) != ((uint64_t)1ULL);
                                if (o77) gm_trap("integer overflow in `<<`", gm_srcu88u81mgf56v, 1196, 98);
                                uint64_t t78 = r76;
                                uint64_t t79 = (uint64_t)(t73 | t78);
                                GM_ST(uint64_t, (((uint8_t *)&F.l3) + 32), t79);
                                goto gm_lb16;
                            }
gm_lb17:;
                        }
gm_lb16:;
                        uint64_t t80 = gm_l4;
                        uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
                        if (o82) gm_trap("integer overflow in `+`", gm_srcu88u81mgf56v, 1197, 9);
                        uint64_t t83 = r81;
                        gm_l4 = t83;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1190, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t84 = gm_l6;
            uint64_t r85; bool o86 = __builtin_add_overflow(t84, ((uint64_t)1ULL), &r85);
            uint64_t t87 = r85;
            gm_l6 = t87;
        }
    }
gm_lb6:;
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 48);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tvmb861t99i52 gm_f_dv_contract_unqgt56_c(void * a0, uint32_t a1) { gm_tvmb861t99i52 gm_r; gm_f_dv_contract_unqgt56(&gm_r, a0, a1); return gm_r; }
extern __attribute__((aligned(4))) gm_b0_1 gm_f_dv_declare_sre3n63(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_declared_inval_laje1uj(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dv_declared_inval_laje1uj F;
    void * gm_l0; /* sig */
    uint64_t gm_l2; /* arg */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 586u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgsvmddj3e85e gm_l10;
    uint8_t gm_l11;
    gm_trqfvmjtt4sij t15;
    gm_f_list_7reejra((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t15;
    gm_l2 = ((uint64_t)0ULL);
    void * t16 = gm_l0;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 40));
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_l3 = t18;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l4;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t22 = gm_l4;
                    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t25 = gm_l4;
                    gm_t5v0c8ia6a5mo t26 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t23) + (uintptr_t)t25 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l10 + 0), t22);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l10 + 8), t26);
                }
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l5 = t27;
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l10) + 8), 56);
                        {
                            {
                                uint8_t t28 = (uint8_t)(((((uint8_t *)&F.l6) + 40))[4] != 0);
                                if (t28) {
                                    goto gm_lb7;
                                }
                                gm_l11 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l11 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1207, 12);
                        }
gm_lb6:;
                        uint8_t t29 = gm_l11;
                        if (t29) {
                            goto gm_lb3;
                        }
                        void * t30 = gm_l0;
                        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 184));
                        gm_l7 = t31;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t32 = gm_l8;
                                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t34 = (t32 < t33);
                                if (!t34) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t37 = gm_l8;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t35) + (uintptr_t)t37 * 40), 40);
                                            uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)&F.l9));
                                            uint64_t t39 = (uint64_t)t38;
                                            uint64_t t40 = gm_l5;
                                            uint8_t t41 = ((t39 == t40));
                                            if (t41) {
                                                void * t42 = (void *)((uint8_t *)&F.l1);
                                                uint64_t t43 = gm_l2;
                                                gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
                                                gm_tf1bjg81u0glv t45;
                                                GM_ST(uint64_t, ((uint8_t *)&t45 + 0), t43);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t45 + 8), t44);
                                                gm_b0_1 t46 = gm_f_push_4cfa0sl((void *)NULL, cx, NULL, t42, &t45);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1208, 9);
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                uint64_t t47 = gm_l8;
                                uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)1ULL), &r48);
                                uint64_t t50 = r48;
                                gm_l8 = t50;
                            }
                        }
gm_lb9:;
                        uint64_t t51 = gm_l2;
                        uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                        if (o53) gm_trap("integer overflow in `+`", gm_srcu88u81mgf56v, 1211, 9);
                        uint64_t t54 = r52;
                        gm_l2 = t54;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1206, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t55 = gm_l4;
            uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
            uint64_t t58 = r56;
            gm_l4 = t58;
        }
    }
gm_lb1:;
    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
    F.ret = t60;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_dv_exact_j55sbec(uint64_t a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_dv_exact_root_ku4sa2a(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_exact_root_ku4sa2a F;
    gm_b16_8 gm_l0; /* a */
    gm_tf5srh4mp4b3i gm_l1; /* found */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i t10;
    memset(&t10, 0, sizeof t10);
    gm_l1 = t10;
    gm_b16_8 t11 = gm_l0;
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
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t15) + (uintptr_t)t17 * 8));
                        gm_l4 = t18;
                        uint64_t t19 = gm_l4;
                        uint8_t t20 = gm_f_dv_is_exact_tmhdsbq(t19);
                        if (t20) {
                            {
                                {
                                    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l1))[8] != 0);
                                    if (t21) {
                                        goto gm_lb7;
                                    }
                                    gm_l5 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l5 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 63, 16);
                            }
gm_lb6:;
                            uint8_t t22 = gm_l5;
                            if (t22) {
                                gm_tf5srh4mp4b3i t23;
                                memset(&t23, 0, sizeof t23);
                                F.ret = t23;
                                goto gm_fret;
                            }
                            uint64_t t24 = gm_l4;
                            unsigned __int128 n25 = (unsigned __int128)((uint64_t)3ULL);
                            if (n25 >= 64) gm_trap_shift((uint64_t)n25, "u64", gm_srcu88u81mgf56v, 64, 21);
                            uint64_t t26 = (uint64_t)(t24 >> (int)n25);
                            gm_tf5srh4mp4b3i t27;
                            GM_ST(uint8_t, (uint8_t *)&t27 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t27 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t27 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t27), t26);
                            ((uint8_t *)&t27)[8] = 1;
                            gm_l1 = t27;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 61, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
            uint64_t t31 = r29;
            gm_l3 = t31;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t32 = gm_l1;
    F.ret = t32;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_dv_expr_6g5847r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3) {
    struct gm_fr_dv_expr_6g5847r F;
    void * gm_l1; /* e */
    gm_tqirj3ij6h0r0 gm_l2; /* st0 */
    void * gm_l3; /* out */
    uint32_t gm_l5; /* l */
    gm_b16_8 gm_l6; /* a */
    void * gm_l7; /* p */
    void * gm_l8; /* p */
    uint32_t gm_l9; /* l */
    void * gm_l10; /* x */
    gm_b16_8 gm_l11; /* a */
    gm_tao63pk3r18v5 gm_l12; /* sl */
    gm_b16_8 gm_l13; /* a */
    void * gm_l14; /* x */
    void * gm_l15; /* x */
    void * gm_l16; /* x */
    void * gm_l17; /* x */
    void * gm_l18; /* x */
    void * gm_l19; /* x */
    void * gm_l20; /* x */
    gm_b16_8 gm_l21; /* a */
    void * gm_l22; /* x */
    gm_t8588ma2cr9d7 gm_l23; /* op */
    gm_b16_8 gm_l24; /* args */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    gm_b16_8 gm_l28; /* a */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* i */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* i */
    gm_b16_8 gm_l36; /* args */
    void * gm_l37; /* f */
    uint32_t gm_l38; /* c */
    gm_b16_8 gm_l39; /* a */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* i */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* x */
    uint32_t gm_l46; /* l */
    gm_b16_8 gm_l47; /* name */
    gm_b16_8 gm_l48; /* what */
    uint32_t gm_l49; /* c */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* i */
    void * gm_l53; /* base */
    gm_b16_8 gm_l55; /* a */
    uint64_t gm_l56; /* r */
    gm_b16_8 gm_l57; /* xs */
    gm_b16_8 gm_l58; /* xs */
    gm_b16_8 gm_l59; /* a */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* i */
    gm_ttggq7ng4kp3p gm_l63; /* v */
    gm_b16_8 gm_l64; /* a */
    void * gm_l65; /* x */
    gm_t083kd7b1kkag gm_l66; /* x */
    gm_b16_8 gm_l67; /* a */
    gm_t3dcoc7077t1q gm_l68; /* x */
    gm_tqirj3ij6h0r0 gm_l69; /* left */
    gm_tqirj3ij6h0r0 gm_l71; /* right */
    uint32_t gm_l72; /* l */
    void * gm_l73; /* o */
    void * gm_l74; /* lhs */
    void * gm_l75; /* rhs */
    gm_tqirj3ij6h0r0 gm_l76; /* left */
    void * gm_l77; /* b */
    gm_trl2khmuphncd gm_l78; /* x */
    uint64_t gm_l80; /* depth */
    gm_tqirj3ij6h0r0 gm_l81; /* t */
    gm_tqirj3ij6h0r0 gm_l82; /* f */
    void * gm_l83; /* el */
    void * gm_l84; /* scrutinee */
    gm_b16_8 gm_l85; /* arms */
    gm_b16_8 gm_l86; /* a */
    gm_tqirj3ij6h0r0 gm_l87; /* entry */
    gm_tqirj3ij6h0r0 gm_l88; /* acc */
    gm_b16_8 gm_l89; /* <tmp> */
    uint64_t gm_l90; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l91; /* arm */
    uint64_t gm_l92; /* depth */
    gm_tqirj3ij6h0r0 gm_l93; /* g */
    void * gm_l94; /* gx */
    gm_tqirj3ij6h0r0 gm_l95; /* b */
    gm_th2lqbo77pvsc gm_l98; /* region */
    gm_b16_8 gm_l99; /* <tmp> */
    uint64_t gm_l100; /* <tmp> */
    gm_t4lnf71mruqpt gm_l101; /* h */
    void * gm_l102; /* v */
    void * gm_l103; /* v */
    void * gm_l104; /* hx */
    gm_b16_8 gm_l105; /* a */
    gm_b16_8 gm_l107; /* <tmp> */
    uint64_t gm_l108; /* <tmp> */
    uint64_t gm_l109; /* y */
    void * gm_l110; /* o */
    gm_b16_8 gm_l111; /* r */
    gm_tqirj3ij6h0r0 gm_l112; /* b */
    void * gm_l114; /* o */
    gm_teo9d4mncjfdu gm_l115; /* b */
    void * gm_l117; /* v */
    gm_te9hrk0u35rev gm_l118; /* t */
    uint32_t gm_l119; /* levels */
    void * gm_l120; /* value */
    gm_tqs5p4n2tq19v gm_l122; /* err */
    void * gm_l123; /* m */
    void * gm_l124; /* c */
    void * gm_l125; /* v */
    GM_STACK_CHECK(&F, 10147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    uint8_t gm_l126;
    gm_t53at80pfdus3 gm_l127;
    uint8_t gm_l128;
    uint8_t gm_l129;
    gm_b16_8 gm_l130;
    uint8_t gm_l131;
    gm_t9805qtonbsag gm_l132;
    uint8_t gm_l133;
    gm_tsvu5eek2lp0f gm_l134;
    gm_t53at80pfdus3 gm_l135;
    gm_tqs5p4n2tq19v gm_l136;
    {
        uint8_t t158 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
        uint8_t t159 = (uint8_t)!t158;
        if (t159) {
            memmove(gm_out, ((uint8_t *)&gm_l2), 32);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l2), 32);
        void * t160 = gm_l1;
        {
            {
                {
                    uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)14ULL));
                    if (!t162) {
                        goto gm_lb2;
                    }
                    uint32_t t163 = GM_LD(uint32_t, ((((uint8_t *)t160) + 8) + 8));
                    gm_l5 = t163;
                    void * t164 = F.l0;
                    uint32_t t165 = gm_l5;
                    void * t166 = gm_l1;
                    gm_tl874t2atnlh3 t167 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t166) + 72));
                    gm_b0_1 t168 = gm_f_dv_read_jr5vj00((void *)NULL, cx, NULL, t164, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t165, t167);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t169 = F.l0;
                    void * t170 = GM_LD(void *, (((uint8_t *)t169) + 24));
                    uint64_t t171 = GM_LD(uint64_t, ((((uint8_t *)t169) + 24) + 8));
                    uint32_t t172 = gm_l5;
                    if ((uintptr_t)t172 >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)t172, t171, gm_srcu88u81mgf56v, 939, 21);
                    uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)t170) + (uintptr_t)t172 * 1));
                    if (t173) {
                        void * t174 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                        uint64_t t175 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 8) + 8));
                        uint32_t t176 = gm_l5;
                        if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srcu88u81mgf56v, 939, 36);
                        gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)t176 * 96));
                        gm_l6 = t177;
                    } else {
                        void * t178 = F.l0;
                        void * t179 = gm_l1;
                        gm_b16_8 t180 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t178, t179);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = t180;
                    }
                    void * t181 = gm_l3;
                    void * t182 = gm_l1;
                    gm_b16_8 t183 = gm_l6;
                    gm_b0_1 t184 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t181, t182, t183);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    {
                        {
                            uint8_t t185 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t186 = (uint8_t)(t185 == ((uint8_t)15ULL));
                            if (!t186) {
                                goto gm_lb5;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            uint8_t t187 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t188 = (uint8_t)(t187 == ((uint8_t)16ULL));
                            if (!t188) {
                                goto gm_lb6;
                            }
                            goto gm_lb4;
                        }
gm_lb6:;
                        goto gm_lb3;
                    }
gm_lb4:;
                    void * t189 = gm_l3;
                    void * t190 = gm_l1;
                    void * t191 = F.l0;
                    void * t192 = gm_l1;
                    gm_b16_8 t193 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t191, t192);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t194 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t189, t190, t193);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    {
                        {
                            uint8_t t195 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t196 = (uint8_t)(t195 == ((uint8_t)23ULL));
                            if (!t196) {
                                goto gm_lb9;
                            }
                            void * t197 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                            gm_l7 = t197;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t198 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t199 = (uint8_t)(t198 == ((uint8_t)24ULL));
                            if (!t199) {
                                goto gm_lb10;
                            }
                            void * t200 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                            gm_l7 = t200;
                            goto gm_lb8;
                        }
gm_lb10:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    void * t201 = gm_l7;
                    {
                        {
                            uint8_t t202 = GM_LD(uint8_t, ((((uint8_t *)t201) + 8) + 0));
                            uint8_t t203 = (uint8_t)(t202 == ((uint8_t)14ULL));
                            if (!t203) {
                                goto gm_lb12;
                            }
                            uint32_t t204 = GM_LD(uint32_t, ((((uint8_t *)t201) + 8) + 8));
                            gm_l9 = t204;
                            uint32_t t205 = gm_l9;
                            uint64_t t206 = gm_f_dv_local_hgv746c(t205);
                            gm_b16_8 t207 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t206);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l11 = t207;
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            uint8_t t208 = GM_LD(uint8_t, ((((uint8_t *)t201) + 8) + 0));
                            uint8_t t209 = (uint8_t)(t208 == ((uint8_t)17ULL));
                            if (!t209) {
                                goto gm_lb13;
                            }
                            void * t210 = GM_LD(void *, ((((uint8_t *)t201) + 8) + 8));
                            gm_l10 = t210;
                            void * t211 = F.l0;
                            void * t212 = gm_l10;
                            void * t213 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t214 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t211, t212, t213);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l11 = t214;
                            goto gm_lb11;
                        }
gm_lb13:;
                        {
                            void * t215 = F.l0;
                            void * t216 = gm_l7;
                            void * t217 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t218 = gm_f_dv_place_uhntgn1((void *)NULL, cx, NULL, t215, t216, t217);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l11 = t218;
                            goto gm_lb11;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 944, 18);
                    }
gm_lb11:;
                    void * t219 = gm_l3;
                    void * t220 = gm_l1;
                    gm_b16_8 t221 = gm_l11;
                    gm_b0_1 t222 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t219, t220, t221);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t223 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t224 = (uint8_t)(t223 == ((uint8_t)20ULL));
                    if (!t224) {
                        goto gm_lb15;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t160) + 8) + 8), 32);
                    }
                    {
                        void * t225 = F.l0;
                        void * t226 = GM_LD(void *, ((uint8_t *)t225));
                        void * t227 = (void *)(((uint8_t *)t226) + 8);
                        void * t228 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        gm_t88rcucg1b7uk t229 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t228));
                        gm_f_kind_jcnt4hm((void *)&gm_l127, t227, GM_CONV(gm_csguankko4lmhd, t229));
                    }
                    {
                        {
                            uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&gm_l127) + 0));
                            uint8_t t231 = (uint8_t)(t230 == ((uint8_t)11ULL));
                            if (!t231) {
                                goto gm_lb17;
                            }
                            gm_l126 = ((uint8_t)1);
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&gm_l127) + 0));
                            uint8_t t233 = (uint8_t)(t232 == ((uint8_t)20ULL));
                            if (!t233) {
                                goto gm_lb18;
                            }
                            gm_l126 = ((uint8_t)1);
                            goto gm_lb16;
                        }
gm_lb18:;
                        {
                            gm_l126 = ((uint8_t)0);
                            goto gm_lb16;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 952, 21);
                    }
gm_lb16:;
                    uint8_t t234 = gm_l126;
                    if (t234) {
                        void * t235 = F.l0;
                        void * t236 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        void * t237 = (void *)((uint8_t *)&F.l4);
                        gm_b16_8 t238 = gm_f_dv_place_uhntgn1((void *)NULL, cx, NULL, t235, t236, t237);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t238;
                    } else {
                        void * t239 = F.l0;
                        void * t240 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        void * t241 = (void *)((uint8_t *)&F.l4);
                        gm_b16_8 t242 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t239, t240, t241);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t243 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t242);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t243;
                    }
                    {
                        {
                            uint8_t t244 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l12) + 8)) != 0);
                            if (!t244) {
                                goto gm_lb21;
                            }
                            void * t245 = GM_LD(void *, (((uint8_t *)&gm_l12) + 8));
                            gm_l14 = t245;
                            {
                                void * t246 = F.l0;
                                void * t247 = gm_l14;
                                gm_tqirj3ij6h0r0 t248;
                                gm_f_dv_expr_6g5847r((void *)&t248, (void *)NULL, cx, NULL, t246, t247, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l4 = t248;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    {
                        {
                            uint8_t t249 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l12) + 16)) != 0);
                            if (!t249) {
                                goto gm_lb23;
                            }
                            void * t250 = GM_LD(void *, (((uint8_t *)&gm_l12) + 16));
                            gm_l15 = t250;
                            {
                                void * t251 = F.l0;
                                void * t252 = gm_l15;
                                gm_tqirj3ij6h0r0 t253;
                                gm_f_dv_expr_6g5847r((void *)&t253, (void *)NULL, cx, NULL, t251, t252, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l4 = t253;
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    void * t254 = gm_l3;
                    void * t255 = gm_l1;
                    gm_b16_8 t256 = gm_l13;
                    gm_b0_1 t257 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t254, t255, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)21ULL));
                    if (!t259) {
                        goto gm_lb24;
                    }
                    void * t260 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                    gm_l16 = t260;
                    void * t261 = gm_l16;
                    void * t262 = gm_f_dv_bare_5ldso5e(t261);
                    {
                        {
                            uint8_t t263 = GM_LD(uint8_t, ((((uint8_t *)t262) + 8) + 0));
                            uint8_t t264 = (uint8_t)(t263 == ((uint8_t)14ULL));
                            if (!t264) {
                                goto gm_lb26;
                            }
                            gm_l128 = ((uint8_t)0);
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            gm_l128 = ((uint8_t)1);
                            goto gm_lb25;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 959, 16);
                    }
gm_lb25:;
                    uint8_t t265 = gm_l128;
                    if (t265) {
                        void * t266 = F.l0;
                        void * t267 = gm_l16;
                        gm_tqirj3ij6h0r0 t268;
                        gm_f_dv_expr_6g5847r((void *)&t268, (void *)NULL, cx, NULL, t266, t267, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t268;
                    }
                    void * t269 = gm_l3;
                    void * t270 = gm_l1;
                    gm_b16_8 t271 = gm_f_empty_slice_84b0b46();
                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&t271));
                    gm_b0_1 t273 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t269, t270, t272);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    {
                        {
                            uint8_t t274 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)22ULL));
                            if (!t275) {
                                goto gm_lb30;
                            }
                            void * t276 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                            gm_l17 = t276;
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            uint8_t t277 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t278 = (uint8_t)(t277 == ((uint8_t)39ULL));
                            if (!t278) {
                                goto gm_lb31;
                            }
                            void * t279 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                            gm_l17 = t279;
                            goto gm_lb29;
                        }
gm_lb31:;
                        {
                            uint8_t t280 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t281 = (uint8_t)(t280 == ((uint8_t)38ULL));
                            if (!t281) {
                                goto gm_lb32;
                            }
                            void * t282 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                            gm_l17 = t282;
                            goto gm_lb29;
                        }
gm_lb32:;
                        {
                            uint8_t t283 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t284 = (uint8_t)(t283 == ((uint8_t)36ULL));
                            if (!t284) {
                                goto gm_lb33;
                            }
                            void * t285 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                            gm_l17 = t285;
                            goto gm_lb29;
                        }
gm_lb33:;
                        goto gm_lb28;
                    }
gm_lb29:;
                    void * t286 = F.l0;
                    void * t287 = gm_l17;
                    void * t288 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t289 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t286, t287, t288);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t289;
                    void * t290 = gm_l3;
                    void * t291 = gm_l1;
                    gm_b16_8 t292 = gm_l21;
                    gm_b0_1 t293 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t290, t291, t292);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t294 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t295 = (uint8_t)(t294 == ((uint8_t)31ULL));
                    if (!t295) {
                        goto gm_lb34;
                    }
                    void * t296 = GM_LD(void *, (((((uint8_t *)t160) + 8) + 8) + 8));
                    gm_l22 = t296;
                    {
                        void * t297 = F.l0;
                        void * t298 = gm_l22;
                        void * t299 = gm_l3;
                        gm_tqirj3ij6h0r0 t300;
                        gm_f_dv_expr_6g5847r((void *)&t300, (void *)NULL, cx, NULL, t297, t298, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t299);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t300;
                    }
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t301 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t302 = (uint8_t)(t301 == ((uint8_t)32ULL));
                    if (!t302) {
                        goto gm_lb35;
                    }
                    gm_t8588ma2cr9d7 t303 = GM_LD(gm_t8588ma2cr9d7, ((((uint8_t *)t160) + 8) + 8));
                    gm_l23 = t303;
                    gm_b16_8 t304 = GM_LD(gm_b16_8, (((((uint8_t *)t160) + 8) + 8) + 16));
                    gm_l24 = t304;
                    {
                        {
                            uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                            uint8_t t306 = (uint8_t)(t305 == ((uint8_t)10ULL));
                            if (!t306) {
                                goto gm_lb37;
                            }
                            uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t308 = ((t307 == ((uint64_t)0ULL)));
                            if (t308) {
                                gm_l129 = ((uint8_t)1);
                            } else {
                                void * t309 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t310)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t310, gm_srcu88u81mgf56v, 971, 61);
                                void * t311 = (void *)(((uint8_t *)t309) + (uintptr_t)((uint64_t)0ULL) * 88);
                                uint8_t t312 = gm_f_dv_names_local_c73alim(t311);
                                uint8_t t313 = (uint8_t)!t312;
                                gm_l129 = t313;
                            }
                            uint8_t t314 = gm_l129;
                            if (t314) {
                                gm_l26 = ((uint64_t)0ULL);
                                uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                gm_l25 = t315;
                                {
                                    for (;;) {
                                        uint64_t t317 = gm_l26;
                                        uint64_t t318 = gm_l25;
                                        uint8_t t319 = (t317 < t318);
                                        if (!t319) {
                                            goto gm_lb38;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t320 = gm_l26;
                                                    gm_l27 = t320;
                                                    {
                                                        void * t321 = F.l0;
                                                        void * t322 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                        uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                        uint64_t t324 = gm_l27;
                                                        void * t325 = (void *)(((uint8_t *)t322) + (uintptr_t)t324 * 88);
                                                        gm_tqirj3ij6h0r0 t326;
                                                        gm_f_dv_expr_6g5847r((void *)&t326, (void *)NULL, cx, NULL, t321, t325, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                                        if (gm_unw.kind) {
                                                            goto gm_ll316;
                                                        }
                                                        F.l4 = t326;
                                                    }
                                                    goto gm_lb41;
                                                }
gm_lb42:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 972, 25);
                                            }
gm_lb41:;
                                        }
gm_lb40:;
                                        uint64_t t327 = gm_l26;
                                        uint64_t r328; bool o329 = __builtin_add_overflow(t327, ((uint64_t)1ULL), &r328);
                                        uint64_t t330 = r328;
                                        gm_l26 = t330;
                                    }
                                }
                                goto gm_ls331;
gm_ll316:;
                                if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                    if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb38; }
                                    if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb40; }
                                }
                                goto gm_lad;
gm_ls331:;
gm_lb38:;
                            }
                            void * t332 = gm_l3;
                            void * t333 = gm_l1;
                            gm_b16_8 t334 = gm_f_empty_slice_84b0b46();
                            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                            gm_b0_1 t336 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t332, t333, t335);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb36;
                        }
gm_lb37:;
                        {
                            {
                                {
                                    uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                                    uint8_t t338 = (uint8_t)(t337 == ((uint8_t)9ULL));
                                    if (!t338) {
                                        goto gm_lb45;
                                    }
                                    goto gm_lb44;
                                }
gm_lb45:;
                                {
                                    uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                                    uint8_t t340 = (uint8_t)(t339 == ((uint8_t)11ULL));
                                    if (!t340) {
                                        goto gm_lb46;
                                    }
                                    goto gm_lb44;
                                }
gm_lb46:;
                                {
                                    uint8_t t341 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                                    uint8_t t342 = (uint8_t)(t341 == ((uint8_t)12ULL));
                                    if (!t342) {
                                        goto gm_lb47;
                                    }
                                    goto gm_lb44;
                                }
gm_lb47:;
                                {
                                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)38ULL));
                                    if (!t344) {
                                        goto gm_lb48;
                                    }
                                    goto gm_lb44;
                                }
gm_lb48:;
                                goto gm_lb43;
                            }
gm_lb44:;
                            gm_b16_8 t345 = gm_f_empty_slice_84b0b46();
                            gm_b16_8 t346 = GM_LD(gm_b16_8, ((uint8_t *)&t345));
                            gm_l28 = t346;
                            gm_l30 = ((uint64_t)0ULL);
                            uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            gm_l29 = t347;
                            {
                                for (;;) {
                                    uint64_t t349 = gm_l30;
                                    uint64_t t350 = gm_l29;
                                    uint8_t t351 = (t349 < t350);
                                    if (!t351) {
                                        goto gm_lb49;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t352 = gm_l30;
                                                gm_l31 = t352;
                                                uint64_t t353 = gm_l31;
                                                uint8_t t354 = ((t353 == ((uint64_t)0ULL)));
                                                if (t354) {
                                                    void * t355 = F.l0;
                                                    void * t356 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                    uint64_t t357 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t357)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t357, gm_srcu88u81mgf56v, 979, 53);
                                                    void * t358 = (void *)(((uint8_t *)t356) + (uintptr_t)((uint64_t)0ULL) * 88);
                                                    void * t359 = (void *)((uint8_t *)&F.l4);
                                                    gm_b16_8 t360 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t355, t358, t359);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll348;
                                                    }
                                                    gm_l28 = t360;
                                                } else {
                                                    void * t361 = F.l0;
                                                    void * t362 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                    uint64_t t363 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                    uint64_t t364 = gm_l31;
                                                    void * t365 = (void *)(((uint8_t *)t362) + (uintptr_t)t364 * 88);
                                                    gm_tqirj3ij6h0r0 t366;
                                                    gm_f_dv_expr_6g5847r((void *)&t366, (void *)NULL, cx, NULL, t361, t365, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll348;
                                                    }
                                                    F.l4 = t366;
                                                }
                                                goto gm_lb52;
                                            }
gm_lb53:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 978, 21);
                                        }
gm_lb52:;
                                    }
gm_lb51:;
                                    uint64_t t367 = gm_l30;
                                    uint64_t r368; bool o369 = __builtin_add_overflow(t367, ((uint64_t)1ULL), &r368);
                                    uint64_t t370 = r368;
                                    gm_l30 = t370;
                                }
                            }
                            goto gm_ls371;
gm_ll348:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb49; }
                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb51; }
                            }
                            goto gm_lad;
gm_ls371:;
gm_lb49:;
                            gm_t8588ma2cr9d7 t372 = gm_l23;
                            uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)&t372) + 0));
                            uint8_t t374 = (uint8_t)(!(t373 == ((uint8_t)9ULL)));
                            gm_t8588ma2cr9d7 t375;
                            GM_ST(uint8_t, (uint8_t *)&t375 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t375 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t375 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t375 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t375 + 0), ((uint8_t)9ULL));
                            if (t374) {
                                gm_b16_8 t376 = gm_l28;
                                gm_b16_8 t377 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t376);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l28 = t377;
                            }
                            void * t378 = gm_l3;
                            void * t379 = gm_l1;
                            void * t380 = F.l0;
                            void * t381 = GM_LD(void *, ((uint8_t *)t380));
                            void * t382 = gm_l1;
                            gm_t88rcucg1b7uk t383 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t382));
                            uint8_t t384 = gm_f_dv_ptrish_e8g348i(t381, GM_CONV(gm_csguankko4lmhd, t383));
                            if (t384) {
                                gm_b16_8 t385 = gm_l28;
                                gm_l130 = t385;
                            } else {
                                gm_b16_8 t386 = gm_f_empty_slice_84b0b46();
                                gm_b16_8 t387 = GM_LD(gm_b16_8, ((uint8_t *)&t386));
                                gm_l130 = t387;
                            }
                            gm_b16_8 t388 = gm_l130;
                            gm_b0_1 t389 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t378, t379, t388);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb36;
                        }
gm_lb43:;
                        {
                            gm_l33 = ((uint64_t)0ULL);
                            uint64_t t390 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            gm_l32 = t390;
                            {
                                for (;;) {
                                    uint64_t t392 = gm_l33;
                                    uint64_t t393 = gm_l32;
                                    uint8_t t394 = (t392 < t393);
                                    if (!t394) {
                                        goto gm_lb55;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t395 = gm_l33;
                                                gm_l34 = t395;
                                                {
                                                    void * t396 = F.l0;
                                                    void * t397 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                    uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                    uint64_t t399 = gm_l34;
                                                    void * t400 = (void *)(((uint8_t *)t397) + (uintptr_t)t399 * 88);
                                                    gm_tqirj3ij6h0r0 t401;
                                                    gm_f_dv_expr_6g5847r((void *)&t401, (void *)NULL, cx, NULL, t396, t400, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll391;
                                                    }
                                                    F.l4 = t401;
                                                }
                                                goto gm_lb58;
                                            }
gm_lb59:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 985, 21);
                                        }
gm_lb58:;
                                    }
gm_lb57:;
                                    uint64_t t402 = gm_l33;
                                    uint64_t r403; bool o404 = __builtin_add_overflow(t402, ((uint64_t)1ULL), &r403);
                                    uint64_t t405 = r403;
                                    gm_l33 = t405;
                                }
                            }
                            goto gm_ls406;
gm_ll391:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb55; }
                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb57; }
                            }
                            goto gm_lad;
gm_ls406:;
gm_lb55:;
                            void * t407 = gm_l3;
                            void * t408 = gm_l1;
                            void * t409 = F.l0;
                            void * t410 = gm_l1;
                            gm_b16_8 t411 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t409, t410);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t412 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t407, t408, t411);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb36;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 968, 13);
                    }
gm_lb36:;
                    goto gm_lb1;
                }
gm_lb35:;
            }
            {
                {
                    uint8_t t413 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t414 = (uint8_t)(t413 == ((uint8_t)33ULL));
                    if (!t414) {
                        goto gm_lb60;
                    }
                    memmove(((uint8_t *)&F.l35), ((((uint8_t *)t160) + 8) + 8), 40);
                    gm_b16_8 t415 = GM_LD(gm_b16_8, (((((uint8_t *)t160) + 8) + 8) + 40));
                    gm_l36 = t415;
                    {
                        {
                            uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                            uint8_t t417 = (uint8_t)(t416 == ((uint8_t)2ULL));
                            if (!t417) {
                                goto gm_lb62;
                            }
                            void * t418 = GM_LD(void *, (((uint8_t *)&F.l35) + 8));
                            gm_l37 = t418;
                            {
                                void * t419 = F.l0;
                                void * t420 = gm_l37;
                                gm_tqirj3ij6h0r0 t421;
                                gm_f_dv_expr_6g5847r((void *)&t421, (void *)NULL, cx, NULL, t419, t420, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l4 = t421;
                            }
                            goto gm_lb61;
                        }
gm_lb62:;
                    }
gm_lb61:;
                    {
                        {
                            uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                            uint8_t t423 = (uint8_t)(t422 == ((uint8_t)0ULL));
                            if (!t423) {
                                goto gm_lb64;
                            }
                            uint32_t t424 = GM_LD(uint32_t, (((uint8_t *)&F.l35) + 8));
                            gm_l38 = t424;
                            void * t425 = F.l0;
                            void * t426 = GM_LD(void *, ((uint8_t *)t425));
                            uint32_t t427 = gm_l38;
                            uint8_t t428 = gm_f_dv_frees_pp4nfs6(t426, t427);
                            if (!t428) {
                                goto gm_lb64;
                            }
                            uint64_t t429 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            uint8_t t430 = (t429 > ((uint64_t)0ULL));
                            if (!t430) {
                                goto gm_lb64;
                            }
                            void * t431 = F.l0;
                            void * t432 = GM_LD(void *, ((uint8_t *)&gm_l36));
                            uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            void * t434 = (void *)(((uint8_t *)t432) + (uintptr_t)((uint64_t)0ULL) * 88);
                            void * t435 = gm_f_dv_bare_5ldso5e(t434);
                            {
                                {
                                    uint8_t t436 = GM_LD(uint8_t, ((((uint8_t *)t435) + 8) + 0));
                                    uint8_t t437 = (uint8_t)(t436 == ((uint8_t)14ULL));
                                    if (!t437) {
                                        goto gm_lb66;
                                    }
                                    gm_l131 = ((uint8_t)1);
                                    goto gm_lb65;
                                }
gm_lb66:;
                                {
                                    gm_l131 = ((uint8_t)0);
                                    goto gm_lb65;
                                }
gm_lb67:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 993, 29);
                            }
gm_lb65:;
                            uint8_t t438 = gm_l131;
                            GM_ST(uint8_t, (((uint8_t *)t431) + 232), t438);
                            void * t439 = F.l0;
                            void * t440 = GM_LD(void *, ((uint8_t *)&gm_l36));
                            uint64_t t441 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            void * t442 = (void *)(((uint8_t *)t440) + (uintptr_t)((uint64_t)0ULL) * 88);
                            void * t443 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t444 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t439, t442, t443);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l39 = t444;
                            void * t445 = F.l0;
                            GM_ST(uint8_t, (((uint8_t *)t445) + 232), ((uint8_t)0));
                            gm_l41 = ((uint64_t)1ULL);
                            uint64_t t446 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            gm_l40 = t446;
                            {
                                for (;;) {
                                    uint64_t t448 = gm_l41;
                                    uint64_t t449 = gm_l40;
                                    uint8_t t450 = (t448 < t449);
                                    if (!t450) {
                                        goto gm_lb68;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t451 = gm_l41;
                                                gm_l42 = t451;
                                                {
                                                    void * t452 = F.l0;
                                                    void * t453 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                    uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                    uint64_t t455 = gm_l42;
                                                    void * t456 = (void *)(((uint8_t *)t453) + (uintptr_t)t455 * 88);
                                                    gm_tqirj3ij6h0r0 t457;
                                                    gm_f_dv_expr_6g5847r((void *)&t457, (void *)NULL, cx, NULL, t452, t456, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll447;
                                                    }
                                                    F.l4 = t457;
                                                }
                                                goto gm_lb71;
                                            }
gm_lb72:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 996, 17);
                                        }
gm_lb71:;
                                    }
gm_lb70:;
                                    uint64_t t458 = gm_l41;
                                    uint64_t r459; bool o460 = __builtin_add_overflow(t458, ((uint64_t)1ULL), &r459);
                                    uint64_t t461 = r459;
                                    gm_l41 = t461;
                                }
                            }
                            goto gm_ls462;
gm_ll447:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb68; }
                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb70; }
                            }
                            goto gm_lad;
gm_ls462:;
gm_lb68:;
                            gm_b16_8 t463 = gm_l39;
                            gm_l43 = t463;
                            gm_l44 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t465 = gm_l44;
                                    uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                    uint8_t t467 = (t465 < t466);
                                    if (!t467) {
                                        goto gm_lb73;
                                    }
                                    {
                                        void * t468 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                        uint64_t t470 = gm_l44;
                                        {
                                            {
                                                uint64_t t471 = GM_LD(uint64_t, (((uint8_t *)t468) + (uintptr_t)t470 * 8));
                                                gm_l45 = t471;
                                                {
                                                    {
                                                        uint64_t t472 = gm_l45;
                                                        gm_t9805qtonbsag t473 = gm_f_dv_local_of_0ob1arj(t472);
                                                        gm_l132 = t473;
                                                        uint8_t t474 = (uint8_t)((((uint8_t *)&gm_l132))[4] != 0);
                                                        if (!t474) {
                                                            goto gm_lb79;
                                                        }
                                                        uint32_t t475 = GM_LD(uint32_t, ((uint8_t *)&gm_l132));
                                                        gm_l46 = t475;
                                                        void * t476 = F.l0;
                                                        void * t477 = GM_LD(void *, (((uint8_t *)t476) + 8));
                                                        void * t478 = GM_LD(void *, (((uint8_t *)t477) + 24));
                                                        uint64_t t479 = GM_LD(uint64_t, ((((uint8_t *)t477) + 24) + 8));
                                                        uint32_t t480 = gm_l46;
                                                        if ((uintptr_t)t480 >= (uintptr_t)(t479)) gm_trap_index((uintptr_t)t480, t479, gm_srcu88u81mgf56v, 999, 33);
                                                        gm_b16_8 t481 = GM_LD(gm_b16_8, (((uint8_t *)t478) + (uintptr_t)t480 * 40));
                                                        gm_l47 = t481;
                                                        gm_b16_8 t482 = gm_l47;
                                                        uint8_t t483 = gm_f_dv_named_fpdegd8(t482);
                                                        if (t483) {
                                                            gm_b16_8 t484 = gm_l47;
                                                            gm_b16_8 t485 = GM_LD(gm_b16_8, ((uint8_t *)gm_cs1qbc2gaqs));
                                                            uint8_t t486 = (gm_eq0iqiubfm7e(((uint8_t *)&t484), ((uint8_t *)&t485)));
                                                            if (t486) {
                                                                gm_b16_8 t487;
                                                                GM_ST(void *, (uint8_t *)&t487, (void *)(gm_sdrsmlr43jj0a));
                                                                GM_ST(uintptr_t, (uint8_t *)&t487 + 8, (uintptr_t)(17));
                                                                gm_l48 = t487;
                                                            } else {
                                                                gm_b16_8 t488 = gm_l47;
                                                                gm_tnpifv20irnph t489;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t489 + 0), t488);
                                                                gm_b16_8 t490 = gm_f_format_2068mj7((void *)NULL, cx, NULL, t489);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll464;
                                                                }
                                                                gm_b16_8 t491 = GM_LD(gm_b16_8, ((uint8_t *)&t490));
                                                                gm_l48 = t491;
                                                            }
                                                            void * t492 = F.l0;
                                                            void * t493 = gm_l1;
                                                            gm_tl874t2atnlh3 t494 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t493) + 72));
                                                            gm_b16_8 t495 = gm_l48;
                                                            gm_tnpifv20irnph t496;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t496 + 0), t495);
                                                            gm_b16_8 t497 = gm_f_format_76r9pev((void *)NULL, cx, NULL, t496);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll464;
                                                            }
                                                            gm_b16_8 t498 = GM_LD(gm_b16_8, ((uint8_t *)&t497));
                                                            gm_tl874t2atnlh3 t499 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                            gm_b16_8 t500;
                                                            GM_ST(void *, (uint8_t *)&t500, (void *)(gm_sr4qbrk6tlgaa));
                                                            GM_ST(uintptr_t, (uint8_t *)&t500 + 8, (uintptr_t)(0));
                                                            gm_b0_1 t501 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t492, t494, t498, t499, t500);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll464;
                                                            }
                                                        }
                                                        goto gm_lb78;
                                                    }
gm_lb79:;
                                                }
gm_lb78:;
                                                goto gm_lb76;
                                            }
gm_lb77:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 997, 17);
                                        }
gm_lb76:;
                                    }
gm_lb75:;
                                    uint64_t t502 = gm_l44;
                                    uint64_t r503; bool o504 = __builtin_add_overflow(t502, ((uint64_t)1ULL), &r503);
                                    uint64_t t505 = r503;
                                    gm_l44 = t505;
                                }
                            }
                            goto gm_ls506;
gm_ll464:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb73; }
                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb75; }
                            }
                            goto gm_lad;
gm_ls506:;
gm_lb73:;
                            {
                                void * t507 = F.l0;
                                void * t508 = F.l0;
                                gm_b16_8 t509 = gm_l39;
                                gm_tqirj3ij6h0r0 t510 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l4));
                                gm_b16_8 t511 = gm_f_dv_freed_snfc04u((void *)NULL, cx, NULL, t508, t509);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t512 = gm_l1;
                                gm_tl874t2atnlh3 t513 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t512) + 72));
                                gm_ttu09lij36f8c t514;
                                memset(&t514, 0, sizeof t514);
                                gm_tj0ci0orfvb0u t515;
                                GM_ST(uint8_t, (uint8_t *)&t515 + 13, 0);
                                GM_ST(uint16_t, (uint8_t *)&t515 + 14, 0);
                                GM_ST(uint32_t, (uint8_t *)&t515 + 20, 0);
                                GM_ST(uint8_t, (uint8_t *)&t515 + 65, 0);
                                GM_ST(uint16_t, (uint8_t *)&t515 + 66, 0);
                                GM_ST(uint32_t, (uint8_t *)&t515 + 68, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t515 + 0), t513);
                                GM_ST(uint8_t, ((uint8_t *)&t515 + 12), ((uint8_t)1));
                                GM_ST(uint32_t, ((uint8_t *)&t515 + 16), ((uint32_t)0ULL));
                                GM_ST(gm_ttu09lij36f8c, ((uint8_t *)&t515 + 24), t514);
                                GM_ST(uint8_t, ((uint8_t *)&t515 + 64), ((uint8_t)0));
                                gm_tqirj3ij6h0r0 t516;
                                gm_f_dv_kill_cu5foc1((void *)&t516, (void *)NULL, cx, NULL, t507, &t510, t511, &t515);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l4 = t516;
                            }
                            void * t517 = gm_l3;
                            void * t518 = gm_l1;
                            void * t519 = F.l0;
                            void * t520 = gm_l1;
                            gm_b16_8 t521 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t519, t520);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t522 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t517, t518, t521);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb63;
                        }
gm_lb64:;
                        {
                            {
                                uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                uint8_t t524 = (uint8_t)(t523 == ((uint8_t)0ULL));
                                if (!t524) {
                                    goto gm_lb81;
                                }
                                uint32_t t525 = GM_LD(uint32_t, (((uint8_t *)&F.l35) + 8));
                                gm_l49 = t525;
                                {
                                    void * t526 = F.l0;
                                    void * t527 = gm_l1;
                                    uint32_t t528 = gm_l49;
                                    gm_b16_8 t529 = gm_l36;
                                    void * t530 = gm_l3;
                                    gm_tqirj3ij6h0r0 t531;
                                    gm_f_dv_call_fdfjnhr((void *)&t531, (void *)NULL, cx, NULL, t526, t527, t528, t529, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t530);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l4 = t531;
                                }
                                goto gm_lb80;
                            }
gm_lb81:;
                            gm_l51 = ((uint64_t)0ULL);
                            uint64_t t532 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            gm_l50 = t532;
                            {
                                for (;;) {
                                    uint64_t t534 = gm_l51;
                                    uint64_t t535 = gm_l50;
                                    uint8_t t536 = (t534 < t535);
                                    if (!t536) {
                                        goto gm_lb82;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t537 = gm_l51;
                                                gm_l52 = t537;
                                                {
                                                    void * t538 = F.l0;
                                                    void * t539 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                                    uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                                    uint64_t t541 = gm_l52;
                                                    void * t542 = (void *)(((uint8_t *)t539) + (uintptr_t)t541 * 88);
                                                    gm_tqirj3ij6h0r0 t543;
                                                    gm_f_dv_expr_6g5847r((void *)&t543, (void *)NULL, cx, NULL, t538, t542, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll533;
                                                    }
                                                    F.l4 = t543;
                                                }
                                                goto gm_lb85;
                                            }
gm_lb86:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1011, 17);
                                        }
gm_lb85:;
                                    }
gm_lb84:;
                                    uint64_t t544 = gm_l51;
                                    uint64_t r545; bool o546 = __builtin_add_overflow(t544, ((uint64_t)1ULL), &r545);
                                    uint64_t t547 = r545;
                                    gm_l51 = t547;
                                }
                            }
                            goto gm_ls548;
gm_ll533:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb82; }
                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb84; }
                            }
                            goto gm_lad;
gm_ls548:;
gm_lb82:;
                            void * t549 = gm_l3;
                            void * t550 = gm_l1;
                            void * t551 = F.l0;
                            void * t552 = gm_l1;
                            gm_b16_8 t553 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t551, t552);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t554 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t549, t550, t553);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb80:;
                    }
gm_lb63:;
                    goto gm_lb1;
                }
gm_lb60:;
            }
            {
                {
                    uint8_t t555 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t556 = (uint8_t)(t555 == ((uint8_t)18ULL));
                    if (!t556) {
                        goto gm_lb87;
                    }
                    void * t557 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                    gm_l53 = t557;
                    void * t558 = F.l0;
                    void * t559 = GM_LD(void *, ((uint8_t *)t558));
                    void * t560 = gm_l1;
                    gm_t88rcucg1b7uk t561 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t560));
                    uint8_t t562 = gm_f_dv_ptrish_e8g348i(t559, GM_CONV(gm_csguankko4lmhd, t561));
                    if (t562) {
                        void * t563 = F.l0;
                        void * t564 = gm_l1;
                        void * t565 = (void *)((uint8_t *)&F.l4);
                        gm_f_dv_locate_auhkc9n((void *)&F.l54, (void *)NULL, cx, NULL, t563, t564, t565);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t566 = F.l0;
                        void * t567 = gm_l1;
                        gm_b16_8 t568 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t566, t567);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l55 = t568;
                        {
                            {
                                uint8_t t569 = (uint8_t)(((((uint8_t *)&F.l54) + 16))[8] != 0);
                                if (!t569) {
                                    goto gm_lb89;
                                }
                                uint64_t t570 = GM_LD(uint64_t, (((uint8_t *)&F.l54) + 16));
                                gm_l56 = t570;
                                gm_b16_8 t571 = gm_l55;
                                void * t572 = F.l0;
                                uint64_t t573 = gm_l56;
                                gm_b16_8 t574 = GM_LD(gm_b16_8, (((uint8_t *)&F.l54) + 32));
                                uint64_t t575 = gm_f_dv_owned_at_gjbdejg((void *)NULL, cx, NULL, t572, t573, t574);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t576 = gm_f_dv_one_pe4rln6((void *)NULL, cx, NULL, t575);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t577 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t571, t576);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l55 = t577;
                                goto gm_lb88;
                            }
gm_lb89:;
                        }
gm_lb88:;
                        void * t578 = gm_l3;
                        void * t579 = gm_l1;
                        gm_b16_8 t580 = gm_l55;
                        gm_b0_1 t581 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t578, t579, t580);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        {
                            void * t582 = F.l0;
                            void * t583 = gm_l53;
                            gm_tqirj3ij6h0r0 t584;
                            gm_f_dv_expr_6g5847r((void *)&t584, (void *)NULL, cx, NULL, t582, t583, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l4 = t584;
                        }
                        void * t585 = gm_l3;
                        void * t586 = gm_l1;
                        void * t587 = F.l0;
                        void * t588 = gm_l1;
                        gm_b16_8 t589 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t587, t588);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t590 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t585, t586, t589);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb87:;
                {
                    {
                        {
                            uint8_t t591 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t592 = (uint8_t)(t591 == ((uint8_t)34ULL));
                            if (!t592) {
                                goto gm_lb92;
                            }
                            gm_b16_8 t593 = GM_LD(gm_b16_8, ((((uint8_t *)t160) + 8) + 8));
                            gm_l57 = t593;
                            goto gm_lb91;
                        }
gm_lb92:;
                        {
                            uint8_t t594 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                            uint8_t t595 = (uint8_t)(t594 == ((uint8_t)35ULL));
                            if (!t595) {
                                goto gm_lb93;
                            }
                            gm_b16_8 t596 = GM_LD(gm_b16_8, ((((uint8_t *)t160) + 8) + 8));
                            gm_l57 = t596;
                            goto gm_lb91;
                        }
gm_lb93:;
                        goto gm_lb90;
                    }
gm_lb91:;
                    gm_b16_8 t597 = gm_f_empty_slice_84b0b46();
                    gm_b16_8 t598 = GM_LD(gm_b16_8, ((uint8_t *)&t597));
                    gm_l59 = t598;
                    gm_l61 = ((uint64_t)0ULL);
                    uint64_t t599 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                    gm_l60 = t599;
                    {
                        for (;;) {
                            uint64_t t601 = gm_l61;
                            uint64_t t602 = gm_l60;
                            uint8_t t603 = (t601 < t602);
                            if (!t603) {
                                goto gm_lb94;
                            }
                            {
                                {
                                    {
                                        uint64_t t604 = gm_l61;
                                        gm_l62 = t604;
                                        gm_b16_8 t605 = gm_l59;
                                        void * t606 = F.l0;
                                        void * t607 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                        uint64_t t608 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                        uint64_t t609 = gm_l62;
                                        void * t610 = (void *)(((uint8_t *)t607) + (uintptr_t)t609 * 88);
                                        void * t611 = (void *)((uint8_t *)&F.l4);
                                        gm_b16_8 t612 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t606, t610, t611);
                                        if (gm_unw.kind) {
                                            goto gm_ll600;
                                        }
                                        gm_b16_8 t613 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t612);
                                        if (gm_unw.kind) {
                                            goto gm_ll600;
                                        }
                                        gm_b16_8 t614 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t605, t613);
                                        if (gm_unw.kind) {
                                            goto gm_ll600;
                                        }
                                        gm_l59 = t614;
                                        goto gm_lb97;
                                    }
gm_lb98:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1029, 13);
                                }
gm_lb97:;
                            }
gm_lb96:;
                            uint64_t t615 = gm_l61;
                            uint64_t r616; bool o617 = __builtin_add_overflow(t615, ((uint64_t)1ULL), &r616);
                            uint64_t t618 = r616;
                            gm_l61 = t618;
                        }
                    }
                    goto gm_ls619;
gm_ll600:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb94; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb96; }
                    }
                    goto gm_lad;
gm_ls619:;
gm_lb94:;
                    void * t620 = gm_l3;
                    void * t621 = gm_l1;
                    gm_b16_8 t622 = gm_l59;
                    gm_b0_1 t623 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t620, t621, t622);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb90:;
            }
            {
                {
                    uint8_t t624 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t625 = (uint8_t)(t624 == ((uint8_t)37ULL));
                    if (!t625) {
                        goto gm_lb99;
                    }
                    gm_ttggq7ng4kp3p t626 = GM_LD(gm_ttggq7ng4kp3p, ((((uint8_t *)t160) + 8) + 8));
                    gm_l63 = t626;
                    gm_b16_8 t627 = gm_f_empty_slice_84b0b46();
                    gm_b16_8 t628 = GM_LD(gm_b16_8, ((uint8_t *)&t627));
                    gm_l64 = t628;
                    {
                        {
                            uint8_t t629 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l63) + 8)) != 0);
                            if (!t629) {
                                goto gm_lb101;
                            }
                            void * t630 = GM_LD(void *, (((uint8_t *)&gm_l63) + 8));
                            gm_l65 = t630;
                            void * t631 = F.l0;
                            void * t632 = gm_l65;
                            void * t633 = (void *)((uint8_t *)&F.l4);
                            gm_b16_8 t634 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t631, t632, t633);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t635 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t634);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l64 = t635;
                            goto gm_lb100;
                        }
gm_lb101:;
                    }
gm_lb100:;
                    void * t636 = gm_l3;
                    void * t637 = gm_l1;
                    gm_b16_8 t638 = gm_l64;
                    gm_b0_1 t639 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t636, t637, t638);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb99:;
                {
                    uint8_t t640 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t641 = (uint8_t)(t640 == ((uint8_t)41ULL));
                    if (!t641) {
                        goto gm_lb102;
                    }
                    memmove(((uint8_t *)&gm_l66), ((((uint8_t *)t160) + 8) + 8), 24);
                    void * t642 = F.l0;
                    void * t643 = GM_LD(void *, ((uint8_t *)&gm_l66));
                    void * t644 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t645 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t642, t643, t644);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l67 = t645;
                    void * t646 = gm_l3;
                    void * t647 = gm_l1;
                    gm_b16_8 t648 = gm_l67;
                    gm_b0_1 t649 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t646, t647, t648);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb102:;
                {
                    uint8_t t650 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t651 = (uint8_t)(t650 == ((uint8_t)40ULL));
                    if (!t651) {
                        goto gm_lb103;
                    }
                    {
                        memmove(((uint8_t *)&gm_l68), ((((uint8_t *)t160) + 8) + 8), 24);
                    }
                    {
                        memmove(((uint8_t *)&gm_l69), ((uint8_t *)&F.l4), 32);
                    }
                    {
                        gm_trqfvmjtt4sij t652;
                        gm_f_list_i5g1tv2((void *)&t652, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l70 = t652;
                    }
                    {
                        void * t653 = F.l0;
                        void * t654 = GM_LD(void *, ((uint8_t *)&gm_l68));
                        void * t655 = (void *)((uint8_t *)&F.l70);
                        gm_tqirj3ij6h0r0 t656 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l69));
                        gm_f_dv_expr_6g5847r((void *)&gm_l69, (void *)NULL, cx, NULL, t653, t654, &t656, t655);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t657 = F.l0;
                        void * t658 = (void *)(((uint8_t *)t657) + 56);
                        gm_trqfvmjtt4sij t659;
                        gm_f_list_go2qg0b((void *)&t659, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_trqfvmjtt4sij t660;
                        gm_f_list_q1ac2iq((void *)&t660, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_td7pkamr64l0c t661;
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t661 + 0), t659);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t661 + 40), t660);
                        gm_b0_1 t662 = gm_f_push_muti2k5((void *)NULL, cx, NULL, t658, &t661);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l71), ((uint8_t *)&gm_l69), 32);
                    }
                    {
                        {
                            uint8_t t663 = (uint8_t)(((((uint8_t *)&gm_l68) + 8))[4] != 0);
                            if (!t663) {
                                goto gm_lb105;
                            }
                            uint32_t t664 = GM_LD(uint32_t, (((uint8_t *)&gm_l68) + 8));
                            gm_l72 = t664;
                            void * t665 = F.l0;
                            uint32_t t666 = gm_l72;
                            gm_b0_1 t667 = gm_f_dv_declare_sre3n63((void *)NULL, cx, NULL, t665, t666);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t668 = F.l0;
                                uint32_t t669 = gm_l72;
                                uint32_t t670 = gm_l72;
                                gm_tqirj3ij6h0r0 t671 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l71));
                                uint64_t t672 = gm_f_dv_own_d8ld1g0(t670);
                                gm_b16_8 t673 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t672);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_dv_assign_uj2e6nd((void *)&gm_l71, (void *)NULL, cx, NULL, t668, &t671, t669, t673);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb104;
                        }
gm_lb105:;
                    }
gm_lb104:;
                    {
                        void * t674 = F.l0;
                        void * t675 = GM_LD(void *, (((uint8_t *)&gm_l68) + 16));
                        void * t676 = gm_l3;
                        gm_tqirj3ij6h0r0 t677 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l71));
                        gm_f_dv_expr_6g5847r((void *)&gm_l71, (void *)NULL, cx, NULL, t674, t675, &t677, t676);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t678 = F.l0;
                        void * t679 = F.l0;
                        uint64_t t680 = GM_LD(uint64_t, ((((uint8_t *)t679) + 56) + 8));
                        uint64_t r681; bool o682 = __builtin_sub_overflow(t680, ((uint64_t)1ULL), &r681);
                        if (o682) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 1053, 39);
                        uint64_t t683 = r681;
                        gm_tqirj3ij6h0r0 t684 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l71));
                        gm_tspaqmk183cri t685;
                        GM_ST(uint8_t, (uint8_t *)&t685 + 1, 0);
                        GM_ST(uint8_t, (uint8_t *)&t685 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t685 + 0), ((uint8_t)0ULL));
                        gm_f_dv_leave_1818jld((void *)&gm_l71, (void *)NULL, cx, NULL, t678, &t684, t683, t685);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t686 = F.l0;
                        void * t687 = (void *)(((uint8_t *)t686) + 56);
                        gm_tq5ukvv3h57pl t688;
                        gm_f_pop_fkltajb((void *)&t688, t687);
                    }
                    {
                        {
                            uint8_t t689 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                            if (!t689) {
                                goto gm_lb107;
                            }
                            void * t690 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            gm_l73 = t690;
                            void * t691 = gm_l73;
                            gm_b16_8 t692 = GM_LD(gm_b16_8, ((uint8_t *)&F.l70));
                            gm_b16_8 t693 = GM_LD(gm_b16_8, ((uint8_t *)&t692));
                            gm_b0_1 t694 = gm_f_extend_m02qla0((void *)NULL, cx, NULL, t691, t693);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb106;
                        }
gm_lb107:;
                    }
gm_lb106:;
                    {
                        gm_tqirj3ij6h0r0 t695;
                        gm_f_dv_join_k22s4ur((void *)&t695, (void *)NULL, cx, NULL, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l69)), &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l71)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t695;
                    }
                    goto gm_lb1;
                }
gm_lb103:;
            }
            {
                {
                    uint8_t t696 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t697 = (uint8_t)(t696 == ((uint8_t)30ULL));
                    if (!t697) {
                        goto gm_lb108;
                    }
                    void * t698 = GM_LD(void *, (((((uint8_t *)t160) + 8) + 8) + 8));
                    gm_l74 = t698;
                    void * t699 = GM_LD(void *, (((((uint8_t *)t160) + 8) + 8) + 16));
                    gm_l75 = t699;
                    {
                        void * t700 = F.l0;
                        void * t701 = gm_l74;
                        gm_tqirj3ij6h0r0 t702 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l4));
                        gm_f_dv_expr_6g5847r((void *)&gm_l76, (void *)NULL, cx, NULL, t700, t701, &t702, ((void *)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t703 = F.l0;
                        void * t704 = gm_l75;
                        gm_tqirj3ij6h0r0 t705 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l76));
                        gm_tqirj3ij6h0r0 t706;
                        gm_f_dv_expr_6g5847r((void *)&t706, (void *)NULL, cx, NULL, t703, t704, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l76)), ((void *)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tqirj3ij6h0r0 t707;
                        gm_f_dv_join_k22s4ur((void *)&t707, (void *)NULL, cx, NULL, &t705, &t706);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t707;
                    }
                    void * t708 = gm_l3;
                    void * t709 = gm_l1;
                    gm_b16_8 t710 = gm_f_empty_slice_84b0b46();
                    gm_b16_8 t711 = GM_LD(gm_b16_8, ((uint8_t *)&t710));
                    gm_b0_1 t712 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t708, t709, t711);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb108:;
                {
                    uint8_t t713 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t714 = (uint8_t)(t713 == ((uint8_t)45ULL));
                    if (!t714) {
                        goto gm_lb109;
                    }
                    void * t715 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                    gm_l77 = t715;
                    {
                        void * t716 = F.l0;
                        void * t717 = gm_l77;
                        void * t718 = gm_l3;
                        gm_tqirj3ij6h0r0 t719;
                        gm_f_dv_block_pt8cvuf((void *)&t719, (void *)NULL, cx, NULL, t716, t717, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t718);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t719;
                    }
                    goto gm_lb1;
                }
gm_lb109:;
                {
                    uint8_t t720 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t721 = (uint8_t)(t720 == ((uint8_t)46ULL));
                    if (!t721) {
                        goto gm_lb110;
                    }
                    {
                        memmove(((uint8_t *)&gm_l78), ((((uint8_t *)t160) + 8) + 8), 32);
                    }
                    {
                        void * t722 = F.l0;
                        void * t723 = (void *)(((uint8_t *)t722) + 56);
                        gm_trqfvmjtt4sij t724;
                        gm_f_list_go2qg0b((void *)&t724, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_trqfvmjtt4sij t725;
                        gm_f_list_q1ac2iq((void *)&t725, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_td7pkamr64l0c t726;
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t726 + 0), t724);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t726 + 40), t725);
                        gm_b0_1 t727 = gm_f_push_muti2k5((void *)NULL, cx, NULL, t723, &t726);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t728 = F.l0;
                        gm_b16_8 t729 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l78));
                        gm_tqirj3ij6h0r0 t730 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l4));
                        gm_f_dv_cond_v62q81n((void *)&F.l79, (void *)NULL, cx, NULL, t728, t729, &t730);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t731 = F.l0;
                    uint64_t t732 = GM_LD(uint64_t, ((((uint8_t *)t731) + 56) + 8));
                    uint64_t r733; bool o734 = __builtin_sub_overflow(t732, ((uint64_t)1ULL), &r733);
                    if (o734) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 1067, 22);
                    uint64_t t735 = r733;
                    gm_l80 = t735;
                    {
                        void * t736 = F.l0;
                        void * t737 = GM_LD(void *, (((uint8_t *)&gm_l78) + 16));
                        void * t738 = gm_l3;
                        gm_tqirj3ij6h0r0 t739 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l79));
                        gm_f_dv_expr_6g5847r((void *)&gm_l81, (void *)NULL, cx, NULL, t736, t737, &t739, t738);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t740 = F.l0;
                        uint64_t t741 = gm_l80;
                        gm_tqirj3ij6h0r0 t742 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l81));
                        gm_tspaqmk183cri t743;
                        GM_ST(uint8_t, (uint8_t *)&t743 + 1, 0);
                        GM_ST(uint8_t, (uint8_t *)&t743 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t743 + 0), ((uint8_t)0ULL));
                        gm_f_dv_leave_1818jld((void *)&gm_l81, (void *)NULL, cx, NULL, t740, &t742, t741, t743);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t744 = F.l0;
                        void * t745 = (void *)(((uint8_t *)t744) + 56);
                        gm_tq5ukvv3h57pl t746;
                        gm_f_pop_fkltajb((void *)&t746, t745);
                    }
                    {
                        memmove(((uint8_t *)&gm_l82), (((uint8_t *)&F.l79) + 32), 32);
                    }
                    {
                        {
                            uint8_t t747 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l78) + 24)) != 0);
                            if (!t747) {
                                goto gm_lb112;
                            }
                            void * t748 = GM_LD(void *, (((uint8_t *)&gm_l78) + 24));
                            gm_l83 = t748;
                            {
                                void * t749 = F.l0;
                                void * t750 = gm_l83;
                                void * t751 = gm_l3;
                                gm_tqirj3ij6h0r0 t752 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l82));
                                gm_f_dv_expr_6g5847r((void *)&gm_l82, (void *)NULL, cx, NULL, t749, t750, &t752, t751);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb111;
                        }
gm_lb112:;
                        void * t753 = gm_l3;
                        void * t754 = gm_l1;
                        gm_b16_8 t755 = gm_f_empty_slice_84b0b46();
                        gm_b16_8 t756 = GM_LD(gm_b16_8, ((uint8_t *)&t755));
                        gm_b0_1 t757 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t753, t754, t756);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb111:;
                    {
                        gm_tqirj3ij6h0r0 t758;
                        gm_f_dv_join_k22s4ur((void *)&t758, (void *)NULL, cx, NULL, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l81)), &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l82)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t758;
                    }
                    goto gm_lb1;
                }
gm_lb110:;
            }
            {
                {
                    uint8_t t759 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t760 = (uint8_t)(t759 == ((uint8_t)43ULL));
                    if (!t760) {
                        goto gm_lb113;
                    }
                    void * t761 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                    gm_l84 = t761;
                    gm_b16_8 t762 = GM_LD(gm_b16_8, (((((uint8_t *)t160) + 8) + 8) + 8));
                    gm_l85 = t762;
                    void * t763 = F.l0;
                    void * t764 = gm_l84;
                    void * t765 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t766 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t763, t764, t765);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l86 = t766;
                    {
                        memmove(((uint8_t *)&gm_l87), ((uint8_t *)&F.l4), 32);
                    }
                    {
                        void * t767 = F.l0;
                        memmove(((uint8_t *)&gm_l88), (((uint8_t *)t767) + 240), 32);
                    }
                    gm_b16_8 t768 = gm_l85;
                    gm_l89 = t768;
                    gm_l90 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t770 = gm_l90;
                            uint64_t t771 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                            uint8_t t772 = (t770 < t771);
                            if (!t772) {
                                goto gm_lb114;
                            }
                            {
                                void * t773 = GM_LD(void *, ((uint8_t *)&gm_l89));
                                uint64_t t774 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                                uint64_t t775 = gm_l90;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l91), (((uint8_t *)t773) + (uintptr_t)t775 * 24), 24);
                                        }
                                        {
                                            void * t776 = F.l0;
                                            void * t777 = (void *)(((uint8_t *)t776) + 56);
                                            gm_trqfvmjtt4sij t778;
                                            gm_f_list_go2qg0b((void *)&t778, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll769;
                                            }
                                            gm_trqfvmjtt4sij t779;
                                            gm_f_list_q1ac2iq((void *)&t779, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll769;
                                            }
                                            gm_td7pkamr64l0c t780;
                                            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t780 + 0), t778);
                                            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t780 + 40), t779);
                                            gm_b0_1 t781 = gm_f_push_muti2k5((void *)NULL, cx, NULL, t777, &t780);
                                            if (gm_unw.kind) {
                                                goto gm_ll769;
                                            }
                                        }
                                        void * t782 = F.l0;
                                        uint64_t t783 = GM_LD(uint64_t, ((((uint8_t *)t782) + 56) + 8));
                                        uint64_t r784; bool o785 = __builtin_sub_overflow(t783, ((uint64_t)1ULL), &r784);
                                        if (o785) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 1081, 26);
                                        uint64_t t786 = r784;
                                        gm_l92 = t786;
                                        {
                                            void * t787 = F.l0;
                                            void * t788 = GM_LD(void *, ((uint8_t *)&gm_l91));
                                            gm_b16_8 t789 = gm_l86;
                                            gm_tqirj3ij6h0r0 t790 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l87));
                                            gm_f_dv_bind_spmohq8((void *)&gm_l93, (void *)NULL, cx, NULL, t787, &t790, t788, t789);
                                            if (gm_unw.kind) {
                                                goto gm_ll769;
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t791 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l91) + 8)) != 0);
                                                if (!t791) {
                                                    goto gm_lb120;
                                                }
                                                void * t792 = GM_LD(void *, (((uint8_t *)&gm_l91) + 8));
                                                gm_l94 = t792;
                                                {
                                                    void * t793 = F.l0;
                                                    void * t794 = gm_l94;
                                                    gm_tqirj3ij6h0r0 t795 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l93));
                                                    gm_f_dv_expr_6g5847r((void *)&gm_l93, (void *)NULL, cx, NULL, t793, t794, &t795, ((void *)0));
                                                    if (gm_unw.kind) {
                                                        goto gm_ll769;
                                                    }
                                                }
                                                {
                                                    gm_tqirj3ij6h0r0 t796 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l87));
                                                    gm_tqirj3ij6h0r0 t797 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l93));
                                                    gm_f_dv_join_k22s4ur((void *)&gm_l87, (void *)NULL, cx, NULL, &t796, &t797);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll769;
                                                    }
                                                }
                                                goto gm_lb119;
                                            }
gm_lb120:;
                                        }
gm_lb119:;
                                        {
                                            void * t798 = F.l0;
                                            void * t799 = GM_LD(void *, (((uint8_t *)&gm_l91) + 16));
                                            void * t800 = gm_l3;
                                            gm_tqirj3ij6h0r0 t801 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l93));
                                            gm_f_dv_expr_6g5847r((void *)&gm_l95, (void *)NULL, cx, NULL, t798, t799, &t801, t800);
                                            if (gm_unw.kind) {
                                                goto gm_ll769;
                                            }
                                        }
                                        {
                                            void * t802 = F.l0;
                                            uint64_t t803 = gm_l92;
                                            gm_tqirj3ij6h0r0 t804 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l95));
                                            gm_tspaqmk183cri t805;
                                            GM_ST(uint8_t, (uint8_t *)&t805 + 1, 0);
                                            GM_ST(uint8_t, (uint8_t *)&t805 + 2, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t805 + 0), ((uint8_t)0ULL));
                                            gm_f_dv_leave_1818jld((void *)&gm_l95, (void *)NULL, cx, NULL, t802, &t804, t803, t805);
                                            if (gm_unw.kind) {
                                                goto gm_ll769;
                                            }
                                        }
                                        {
                                            void * t806 = F.l0;
                                            void * t807 = (void *)(((uint8_t *)t806) + 56);
                                            gm_tq5ukvv3h57pl t808;
                                            gm_f_pop_fkltajb((void *)&t808, t807);
                                        }
                                        {
                                            gm_tqirj3ij6h0r0 t809 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l88));
                                            gm_tqirj3ij6h0r0 t810 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l95));
                                            gm_f_dv_join_k22s4ur((void *)&gm_l88, (void *)NULL, cx, NULL, &t809, &t810);
                                            if (gm_unw.kind) {
                                                goto gm_ll769;
                                            }
                                        }
                                        goto gm_lb117;
                                    }
gm_lb118:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1079, 13);
                                }
gm_lb117:;
                            }
gm_lb116:;
                            uint64_t t811 = gm_l90;
                            uint64_t r812; bool o813 = __builtin_add_overflow(t811, ((uint64_t)1ULL), &r812);
                            uint64_t t814 = r812;
                            gm_l90 = t814;
                        }
                    }
                    goto gm_ls815;
gm_ll769:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb114; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb116; }
                    }
                    goto gm_lad;
gm_ls815:;
gm_lb114:;
                    {
                        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l88), 32);
                    }
                    goto gm_lb1;
                }
gm_lb113:;
            }
            {
                {
                    uint8_t t816 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t817 = (uint8_t)(t816 == ((uint8_t)47ULL));
                    if (!t817) {
                        goto gm_lb121;
                    }
                    {
                        memmove(((uint8_t *)&F.l96), ((((uint8_t *)t160) + 8) + 8), 40);
                    }
                    {
                        void * t818 = F.l0;
                        void * t819 = gm_l3;
                        gm_tqirj3ij6h0r0 t820;
                        gm_f_dv_loop_8lcks0v((void *)&t820, (void *)NULL, cx, NULL, t818, &(*(gm_t710lsrq1m8gk *)((uint8_t *)&F.l96)), &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t819);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t820;
                    }
                    goto gm_lb1;
                }
gm_lb121:;
                {
                    uint8_t t821 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t822 = (uint8_t)(t821 == ((uint8_t)58ULL));
                    if (!t822) {
                        goto gm_lb122;
                    }
                    {
                        memmove(((uint8_t *)&F.l97), ((((uint8_t *)t160) + 8) + 8), 40);
                    }
                    {
                        memset(&gm_l98, 0, sizeof gm_l98);
                    }
                    gm_b16_8 t823 = GM_LD(gm_b16_8, (((uint8_t *)&F.l97) + 8));
                    gm_l99 = t823;
                    gm_l100 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t825 = gm_l100;
                            uint64_t t826 = GM_LD(uint64_t, (((uint8_t *)&gm_l99) + 8));
                            uint8_t t827 = (t825 < t826);
                            if (!t827) {
                                goto gm_lb123;
                            }
                            {
                                void * t828 = GM_LD(void *, ((uint8_t *)&gm_l99));
                                uint64_t t829 = GM_LD(uint64_t, (((uint8_t *)&gm_l99) + 8));
                                uint64_t t830 = gm_l100;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l101), (((uint8_t *)t828) + (uintptr_t)t830 * 32), 32);
                                        {
                                            {
                                                uint8_t t831 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 0));
                                                uint8_t t832 = (uint8_t)(t831 == ((uint8_t)0ULL));
                                                if (!t832) {
                                                    goto gm_lb129;
                                                }
                                                void * t833 = GM_LD(void *, (((uint8_t *)&gm_l101) + 8));
                                                gm_l102 = t833;
                                                void * t834 = gm_l102;
                                                gm_l104 = t834;
                                                goto gm_lb128;
                                            }
gm_lb129:;
                                            {
                                                uint8_t t835 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 0));
                                                uint8_t t836 = (uint8_t)(t835 == ((uint8_t)1ULL));
                                                if (!t836) {
                                                    goto gm_lb130;
                                                }
                                                void * t837 = GM_LD(void *, ((((uint8_t *)&gm_l101) + 8) + 16));
                                                gm_l103 = t837;
                                                void * t838 = gm_l103;
                                                gm_l104 = t838;
                                                goto gm_lb128;
                                            }
gm_lb130:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1098, 23);
                                        }
gm_lb128:;
                                        void * t839 = F.l0;
                                        void * t840 = gm_l104;
                                        void * t841 = (void *)((uint8_t *)&F.l4);
                                        gm_b16_8 t842 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t839, t840, t841);
                                        if (gm_unw.kind) {
                                            goto gm_ll824;
                                        }
                                        gm_l105 = t842;
                                        void * t843 = F.l0;
                                        void * t844 = GM_LD(void *, ((uint8_t *)t843));
                                        void * t845 = gm_l104;
                                        gm_t88rcucg1b7uk t846 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t845));
                                        uint8_t t847 = gm_f_dv_is_allocator_bs4h227(t844, GM_CONV(gm_csguankko4lmhd, t846));
                                        if (t847) {
                                            {
                                                gm_trqfvmjtt4sij t848;
                                                gm_f_list_kl0t9m0((void *)&t848, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_ll824;
                                                }
                                                F.l106 = t848;
                                            }
                                            gm_b16_8 t849 = gm_l105;
                                            gm_l107 = t849;
                                            gm_l108 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t851 = gm_l108;
                                                    uint64_t t852 = GM_LD(uint64_t, (((uint8_t *)&gm_l107) + 8));
                                                    uint8_t t853 = (t851 < t852);
                                                    if (!t853) {
                                                        goto gm_lb131;
                                                    }
                                                    {
                                                        void * t854 = GM_LD(void *, ((uint8_t *)&gm_l107));
                                                        uint64_t t855 = GM_LD(uint64_t, (((uint8_t *)&gm_l107) + 8));
                                                        uint64_t t856 = gm_l108;
                                                        {
                                                            {
                                                                uint64_t t857 = GM_LD(uint64_t, (((uint8_t *)t854) + (uintptr_t)t856 * 8));
                                                                gm_l109 = t857;
                                                                uint64_t t858 = gm_l109;
                                                                uint8_t t859 = gm_f_dv_is_owned_0t91hdo(t858);
                                                                if (t859) {
                                                                    void * t860 = (void *)((uint8_t *)&F.l106);
                                                                    uint64_t t861 = gm_l109;
                                                                    gm_b0_1 t862 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t860, t861);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll850;
                                                                    }
                                                                }
                                                                goto gm_lb134;
                                                            }
gm_lb135:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1105, 21);
                                                        }
gm_lb134:;
                                                    }
gm_lb133:;
                                                    uint64_t t863 = gm_l108;
                                                    uint64_t r864; bool o865 = __builtin_add_overflow(t863, ((uint64_t)1ULL), &r864);
                                                    uint64_t t866 = r864;
                                                    gm_l108 = t866;
                                                }
                                            }
                                            goto gm_ls867;
gm_ll850:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb131; }
                                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb133; }
                                            }
                                            goto gm_ll824;
gm_ls867:;
gm_lb131:;
                                            {
                                                gm_b16_8 t868 = GM_LD(gm_b16_8, ((uint8_t *)&F.l106));
                                                gm_b16_8 t869 = GM_LD(gm_b16_8, ((uint8_t *)&t868));
                                                GM_ST(uint8_t, (uint8_t *)&gm_l98 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&gm_l98 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&gm_l98 + 20, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l98), t869);
                                                ((uint8_t *)&gm_l98)[16] = 1;
                                            }
                                        }
                                        goto gm_lb126;
                                    }
gm_lb127:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1097, 13);
                                }
gm_lb126:;
                            }
gm_lb125:;
                            uint64_t t870 = gm_l100;
                            uint64_t r871; bool o872 = __builtin_add_overflow(t870, ((uint64_t)1ULL), &r871);
                            uint64_t t873 = r871;
                            gm_l100 = t873;
                        }
                    }
                    goto gm_ls874;
gm_ll824:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb123; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb125; }
                    }
                    goto gm_lad;
gm_ls874:;
gm_lb123:;
                    {
                        {
                            uint8_t t875 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l97) + 24)) != 0);
                            if (!t875) {
                                goto gm_lb137;
                            }
                            void * t876 = GM_LD(void *, (((uint8_t *)&F.l97) + 24));
                            gm_l110 = t876;
                            {
                                void * t877 = F.l0;
                                void * t878 = gm_l110;
                                gm_tqirj3ij6h0r0 t879;
                                gm_f_dv_expr_6g5847r((void *)&t879, (void *)NULL, cx, NULL, t877, t878, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l4 = t879;
                            }
                            goto gm_lb136;
                        }
gm_lb137:;
                    }
gm_lb136:;
                    {
                        {
                            uint8_t t880 = (uint8_t)((((uint8_t *)&gm_l98))[16] != 0);
                            if (!t880) {
                                goto gm_lb139;
                            }
                            gm_b16_8 t881 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l98));
                            gm_l111 = t881;
                            void * t882 = F.l0;
                            void * t883 = (void *)(((uint8_t *)t882) + 272);
                            gm_b16_8 t884 = gm_l111;
                            gm_b0_1 t885 = gm_f_push_1m5b57g((void *)NULL, cx, NULL, t883, t884);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb138;
                        }
gm_lb139:;
                    }
gm_lb138:;
                    {
                        void * t886 = F.l0;
                        void * t887 = (void *)(((uint8_t *)t886) + 96);
                        uint32_t t888 = GM_LD(uint32_t, ((uint8_t *)&F.l97));
                        void * t889 = F.l0;
                        uint64_t t890 = GM_LD(uint64_t, ((((uint8_t *)t889) + 56) + 8));
                        void * t891 = F.l0;
                        void * t892 = F.l0;
                        gm_tqirj3ij6h0r0 t893 = GM_LD(gm_tqirj3ij6h0r0, (((uint8_t *)t891) + 240));
                        gm_tqirj3ij6h0r0 t894 = GM_LD(gm_tqirj3ij6h0r0, (((uint8_t *)t892) + 240));
                        gm_trqfvmjtt4sij t895;
                        gm_f_list_i5g1tv2((void *)&t895, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbru0016hm4f3 t896;
                        GM_ST(uint32_t, (uint8_t *)&t896 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t896 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t896 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t896 + 20, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t896 + 0), t888);
                        GM_ST(uint64_t, ((uint8_t *)&t896 + 8), t890);
                        GM_ST(uint8_t, ((uint8_t *)&t896 + 16), ((uint8_t)0));
                        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&t896 + 24), t893);
                        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&t896 + 56), t894);
                        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t896 + 88), t895);
                        gm_b0_1 t897 = gm_f_push_5fj4298((void *)NULL, cx, NULL, t887, &t896);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t898 = F.l0;
                        void * t899 = GM_LD(void *, (((uint8_t *)&F.l97) + 32));
                        void * t900 = gm_l3;
                        gm_tqirj3ij6h0r0 t901 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l4));
                        gm_f_dv_expr_6g5847r((void *)&gm_l112, (void *)NULL, cx, NULL, t898, t899, &t901, t900);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t902 = (uint8_t)((((uint8_t *)&gm_l98))[16] != 0);
                            if (t902) {
                                goto gm_lb141;
                            }
                            gm_l133 = ((uint8_t)0);
                            goto gm_lb140;
                        }
gm_lb141:;
                        {
                            gm_l133 = ((uint8_t)1);
                            goto gm_lb140;
                        }
gm_lb142:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1115, 16);
                    }
gm_lb140:;
                    uint8_t t903 = gm_l133;
                    if (t903) {
                        void * t904 = F.l0;
                        void * t905 = (void *)(((uint8_t *)t904) + 272);
                        gm_th2lqbo77pvsc t906;
                        gm_f_pop_0i2d5kd((void *)&t906, t905);
                    }
                    {
                        void * t907 = F.l0;
                        void * t908 = (void *)(((uint8_t *)t907) + 96);
                        gm_f_pop_duuo7tj((void *)&gm_l134, t908);
                    }
                    uint8_t t909 = (uint8_t)((((uint8_t *)&gm_l134))[128] != 0);
                    if (t909) {
                        memmove(((uint8_t *)&F.l113), ((uint8_t *)&gm_l134), 128);
                    } else {
                        void * t910 = F.l0;
                        memmove(gm_out, (((uint8_t *)t910) + 240), 32);
                        goto gm_fdone;
                    }
                    {
                        {
                            uint8_t t911 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                            if (!t911) {
                                goto gm_lb144;
                            }
                            void * t912 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            gm_l114 = t912;
                            void * t913 = gm_l114;
                            gm_b16_8 t914 = GM_LD(gm_b16_8, (((uint8_t *)&F.l113) + 88));
                            gm_b16_8 t915 = GM_LD(gm_b16_8, ((uint8_t *)&t914));
                            gm_b0_1 t916 = gm_f_extend_m02qla0((void *)NULL, cx, NULL, t913, t915);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb143;
                        }
gm_lb144:;
                    }
gm_lb143:;
                    {
                        gm_tqirj3ij6h0r0 t917;
                        gm_f_dv_join_k22s4ur((void *)&t917, (void *)NULL, cx, NULL, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l112)), &(*(gm_tqirj3ij6h0r0 *)(((uint8_t *)&F.l113) + 56)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t917;
                    }
                    goto gm_lb1;
                }
gm_lb122:;
            }
            {
                {
                    uint8_t t918 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t919 = (uint8_t)(t918 == ((uint8_t)48ULL));
                    if (!t919) {
                        goto gm_lb145;
                    }
                    {
                        memmove(((uint8_t *)&gm_l115), ((((uint8_t *)t160) + 8) + 8), 24);
                    }
                    {
                        gm_trqfvmjtt4sij t920;
                        gm_f_list_i5g1tv2((void *)&t920, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l116 = t920;
                    }
                    {
                        {
                            uint8_t t921 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l115) + 16)) != 0);
                            if (!t921) {
                                goto gm_lb147;
                            }
                            void * t922 = GM_LD(void *, (((uint8_t *)&gm_l115) + 16));
                            gm_l117 = t922;
                            {
                                void * t923 = F.l0;
                                void * t924 = gm_l117;
                                void * t925 = (void *)((uint8_t *)&F.l116);
                                gm_tqirj3ij6h0r0 t926;
                                gm_f_dv_expr_6g5847r((void *)&t926, (void *)NULL, cx, NULL, t923, t924, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t925);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l4 = t926;
                            }
                            goto gm_lb146;
                        }
gm_lb147:;
                    }
gm_lb146:;
                    {
                        void * t927 = F.l0;
                        gm_te9hrk0u35rev t928 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l115));
                        gm_b16_8 t929 = GM_LD(gm_b16_8, ((uint8_t *)&F.l116));
                        gm_b16_8 t930 = GM_LD(gm_b16_8, ((uint8_t *)&t929));
                        gm_b0_1 t931 = gm_f_dv_jump_nssacsf((void *)NULL, cx, NULL, t927, t928, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((uint8_t)1), t930);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t932 = F.l0;
                        memmove(gm_out, (((uint8_t *)t932) + 240), 32);
                        goto gm_fdone;
                    }
                }
gm_lb145:;
                {
                    uint8_t t933 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t934 = (uint8_t)(t933 == ((uint8_t)49ULL));
                    if (!t934) {
                        goto gm_lb148;
                    }
                    gm_te9hrk0u35rev t935 = GM_LD(gm_te9hrk0u35rev, ((((uint8_t *)t160) + 8) + 8));
                    gm_l118 = t935;
                    {
                        void * t936 = F.l0;
                        gm_te9hrk0u35rev t937 = gm_l118;
                        gm_tqirj3ij6h0r0 t938 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l4));
                        gm_b16_8 t939 = gm_f_empty_slice_fdjr8ki();
                        gm_b16_8 t940 = GM_LD(gm_b16_8, ((uint8_t *)&t939));
                        gm_b0_1 t941 = gm_f_dv_jump_nssacsf((void *)NULL, cx, NULL, t936, t937, &t938, ((uint8_t)0), t940);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t942 = F.l0;
                        memmove(gm_out, (((uint8_t *)t942) + 240), 32);
                        goto gm_fdone;
                    }
                }
gm_lb148:;
                {
                    uint8_t t943 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t944 = (uint8_t)(t943 == ((uint8_t)50ULL));
                    if (!t944) {
                        goto gm_lb149;
                    }
                    uint32_t t945 = GM_LD(uint32_t, ((((uint8_t *)t160) + 8) + 8));
                    gm_l119 = t945;
                    void * t946 = GM_LD(void *, (((((uint8_t *)t160) + 8) + 8) + 8));
                    gm_l120 = t946;
                    {
                        gm_trqfvmjtt4sij t947;
                        gm_f_list_i5g1tv2((void *)&t947, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l121 = t947;
                    }
                    {
                        void * t948 = F.l0;
                        void * t949 = gm_l120;
                        void * t950 = (void *)((uint8_t *)&F.l121);
                        gm_tqirj3ij6h0r0 t951;
                        gm_f_dv_expr_6g5847r((void *)&t951, (void *)NULL, cx, NULL, t948, t949, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), t950);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t951;
                    }
                    uint8_t t952 = GM_LD(uint8_t, ((uint8_t *)&F.l4));
                    uint8_t t953 = (uint8_t)!t952;
                    if (t953) {
                        memmove(gm_out, ((uint8_t *)&F.l4), 32);
                        goto gm_fdone;
                    }
                    gm_tqs5p4n2tq19v t954;
                    GM_ST(uint8_t, ((uint8_t *)&t954), ((uint8_t)0));
                    ((uint8_t *)&t954)[1] = 1;
                    gm_l122 = t954;
                    {
                        {
                            void * t955 = F.l0;
                            void * t956 = GM_LD(void *, ((uint8_t *)t955));
                            void * t957 = (void *)(((uint8_t *)t956) + 8);
                            void * t958 = F.l0;
                            void * t959 = GM_LD(void *, ((uint8_t *)t958));
                            void * t960 = GM_LD(void *, (((uint8_t *)t959) + 344));
                            uint64_t t961 = GM_LD(uint64_t, ((((uint8_t *)t959) + 344) + 8));
                            void * t962 = F.l0;
                            uint64_t t963 = GM_LD(uint64_t, (((uint8_t *)t962) + 16));
                            if ((uintptr_t)t963 >= (uintptr_t)(t961)) gm_trap_index((uintptr_t)t963, t961, gm_srcu88u81mgf56v, 1135, 43);
                            gm_t88rcucg1b7uk t964 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t960) + (uintptr_t)t963 * 200) + 56));
                            gm_f_kind_jcnt4hm((void *)&gm_l135, t957, GM_CONV(gm_csguankko4lmhd, t964));
                            uint8_t t965 = GM_LD(uint8_t, (((uint8_t *)&gm_l135) + 0));
                            uint8_t t966 = (uint8_t)(t965 == ((uint8_t)14ULL));
                            if (!t966) {
                                goto gm_lb151;
                            }
                            {
                                {
                                    void * t967 = gm_l120;
                                    void * t968 = gm_f_dv_bare_5ldso5e(t967);
                                    uint8_t t969 = GM_LD(uint8_t, ((((uint8_t *)t968) + 8) + 0));
                                    uint8_t t970 = (uint8_t)(t969 == ((uint8_t)38ULL));
                                    if (!t970) {
                                        goto gm_lb153;
                                    }
                                    gm_tqs5p4n2tq19v t971;
                                    GM_ST(uint8_t, ((uint8_t *)&t971), ((uint8_t)1));
                                    ((uint8_t *)&t971)[1] = 1;
                                    gm_l136 = t971;
                                    goto gm_lb152;
                                }
gm_lb153:;
                                gm_tqs5p4n2tq19v t972;
                                memset(&t972, 0, sizeof t972);
                                gm_l136 = t972;
                            }
gm_lb152:;
                            gm_tqs5p4n2tq19v t973 = gm_l136;
                            gm_l122 = t973;
                            goto gm_lb150;
                        }
gm_lb151:;
                    }
gm_lb150:;
                    uint32_t t974 = gm_l119;
                    uint8_t t975 = ((t974 == ((uint32_t)0ULL)));
                    if (t975) {
                        void * t976 = F.l0;
                        GM_ST(uint8_t, (((uint8_t *)t976) + 216), ((uint8_t)1));
                        void * t977 = F.l0;
                        void * t978 = (void *)(((uint8_t *)t977) + 176);
                        gm_f_truncate_ut568hj(t978, ((uint64_t)0ULL));
                        {
                            void * t979 = F.l0;
                            gm_tqs5p4n2tq19v t980 = gm_l122;
                            gm_tspaqmk183cri t981;
                            GM_ST(uint8_t, ((uint8_t *)&t981 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t981 + 1), t980);
                            gm_tqirj3ij6h0r0 t982;
                            gm_f_dv_leave_1818jld((void *)&t982, (void *)NULL, cx, NULL, t979, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((uint64_t)0ULL), t981);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t983 = F.l0;
                        GM_ST(uint8_t, (((uint8_t *)t983) + 216), ((uint8_t)0));
                        void * t984 = F.l0;
                        gm_b16_8 t985 = GM_LD(gm_b16_8, ((uint8_t *)&F.l121));
                        gm_b16_8 t986 = GM_LD(gm_b16_8, ((uint8_t *)&t985));
                        gm_t9qkh0rsooc8d t987;
                        GM_ST(uint8_t, ((uint8_t *)&t987 + 0), ((uint8_t)2ULL));
                        gm_b0_1 t988 = gm_f_dv_check_leaves_kgt1i86((void *)NULL, cx, NULL, t984, t986, t987);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t989 = F.l0;
                        gm_tqs5p4n2tq19v t990;
                        memset(&t990, 0, sizeof t990);
                        gm_tspaqmk183cri t991;
                        GM_ST(uint8_t, ((uint8_t *)&t991 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t991 + 1), t990);
                        gm_tqirj3ij6h0r0 t992;
                        gm_f_dv_leave_1818jld((void *)&t992, (void *)NULL, cx, NULL, t989, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((uint64_t)0ULL), t991);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t993 = F.l0;
                        memmove(gm_out, (((uint8_t *)t993) + 240), 32);
                        goto gm_fdone;
                    }
                }
gm_lb149:;
            }
            {
                {
                    uint8_t t994 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t995 = (uint8_t)(t994 == ((uint8_t)51ULL));
                    if (!t995) {
                        goto gm_lb154;
                    }
                    void * t996 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                    gm_l123 = t996;
                    {
                        void * t997 = F.l0;
                        void * t998 = gm_l123;
                        gm_tqirj3ij6h0r0 t999;
                        gm_f_dv_expr_6g5847r((void *)&t999, (void *)NULL, cx, NULL, t997, t998, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1000 = F.l0;
                        memmove(gm_out, (((uint8_t *)t1000) + 240), 32);
                        goto gm_fdone;
                    }
                }
gm_lb154:;
                {
                    uint8_t t1001 = GM_LD(uint8_t, ((((uint8_t *)t160) + 8) + 0));
                    uint8_t t1002 = (uint8_t)(t1001 == ((uint8_t)52ULL));
                    if (!t1002) {
                        goto gm_lb155;
                    }
                    void * t1003 = GM_LD(void *, ((((uint8_t *)t160) + 8) + 8));
                    gm_l124 = t1003;
                    void * t1004 = GM_LD(void *, (((((uint8_t *)t160) + 8) + 8) + 8));
                    gm_l125 = t1004;
                    {
                        void * t1005 = F.l0;
                        void * t1006 = gm_l124;
                        gm_tqirj3ij6h0r0 t1007;
                        gm_f_dv_expr_6g5847r((void *)&t1007, (void *)NULL, cx, NULL, t1005, t1006, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t1007;
                    }
                    {
                        void * t1008 = F.l0;
                        void * t1009 = gm_l125;
                        gm_tqirj3ij6h0r0 t1010;
                        gm_f_dv_expr_6g5847r((void *)&t1010, (void *)NULL, cx, NULL, t1008, t1009, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&F.l4)), ((void *)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1011 = F.l0;
                        memmove(gm_out, (((uint8_t *)t1011) + 240), 32);
                        goto gm_fdone;
                    }
                }
gm_lb155:;
                {
                    void * t1012 = gm_l1;
                    gm_closure t1013 = ((gm_closure){(void *)gm_f_fn_ko4v3nr, (void *)&F.h, cx});
                    gm_f_for_each_child_fm49s73(t1012, t1013);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t1014 = gm_l3;
                    void * t1015 = gm_l1;
                    void * t1016 = F.l0;
                    void * t1017 = gm_l1;
                    gm_b16_8 t1018 = gm_f_dv_fresh_27hvp75((void *)NULL, cx, NULL, t1016, t1017);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t1019 = gm_f_dv_leaf_r78ejok((void *)NULL, cx, NULL, t1014, t1015, t1018);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb156:;
                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 936, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t1020 = F.l0;
        void * t1021 = GM_LD(void *, ((uint8_t *)t1020));
        void * t1022 = (void *)(((uint8_t *)t1021) + 8);
        void * t1023 = gm_l1;
        gm_t88rcucg1b7uk t1024 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1023));
        gm_t53at80pfdus3 t1025;
        gm_f_kind_jcnt4hm((void *)&t1025, t1022, GM_CONV(gm_csguankko4lmhd, t1024));
        uint8_t t1026 = GM_LD(uint8_t, (((uint8_t *)&t1025) + 0));
        uint8_t t1027 = (uint8_t)((t1026 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t1028;
        memset(&t1028, 0, sizeof t1028);
        GM_ST(uint8_t, ((uint8_t *)&t1028 + 0), ((uint8_t)5ULL));
        if (t1027) {
            void * t1029 = F.l0;
            memmove(gm_out, (((uint8_t *)t1029) + 240), 32);
            goto gm_fdone;
        }
        memmove(gm_out, ((uint8_t *)&F.l4), 32);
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
__attribute__((aligned(4))) void gm_f_dv_forget_assigned_ieqr833(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2) {
    struct gm_fr_dv_forget_assigned_ieqr833 F;
    gm_tqirj3ij6h0r0 gm_l1; /* st0 */
    void * gm_l2; /* e */
    void * gm_l4; /* body */
    void * gm_l5; /* b */
    void * gm_l7; /* b */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_trcmmd12cefb1 gm_l10; /* x */
    void * gm_l11; /* place */
    uint32_t gm_l12; /* l */
    gm_b16_8 gm_l13; /* places */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    void * gm_l16; /* p */
    void * gm_l17; /* px */
    uint32_t gm_l18; /* l */
    GM_STACK_CHECK(&F, 720u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l1), 32);
    }
    gm_l4 = ((void *)0);
    {
        {
            void * t26 = gm_l2;
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)45ULL));
            if (!t28) {
                goto gm_lb2;
            }
            void * t29 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l5 = t29;
            void * t30 = gm_l5;
            gm_l4 = t30;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t31 = gm_l2;
            uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t31) + 8) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)47ULL));
            if (!t33) {
                goto gm_lb4;
            }
            memmove(((uint8_t *)&F.l6), ((((uint8_t *)t31) + 8) + 8), 40);
            void * t34 = GM_LD(void *, (((uint8_t *)&F.l6) + 24));
            gm_l4 = t34;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            uint8_t t35 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
            if (!t35) {
                goto gm_lb6;
            }
            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l4));
            gm_l7 = t36;
            void * t37 = gm_l7;
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
            gm_l8 = t38;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t40 = gm_l9;
                    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t42 = (t40 < t41);
                    if (!t42) {
                        goto gm_lb7;
                    }
                    {
                        void * t43 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t45 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t43) + (uintptr_t)t45 * 32), 32);
                                {
                                    {
                                        uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                                        uint8_t t47 = (uint8_t)(t46 == ((uint8_t)2ULL));
                                        if (!t47) {
                                            goto gm_lb13;
                                        }
                                        void * t48 = GM_LD(void *, (((uint8_t *)&gm_l10) + 8));
                                        gm_l11 = t48;
                                        {
                                            {
                                                void * t49 = gm_l11;
                                                uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t49) + 8) + 0));
                                                uint8_t t51 = (uint8_t)(t50 == ((uint8_t)14ULL));
                                                if (!t51) {
                                                    goto gm_lb15;
                                                }
                                                uint32_t t52 = GM_LD(uint32_t, ((((uint8_t *)t49) + 8) + 8));
                                                gm_l12 = t52;
                                                {
                                                    void * t53 = F.l0;
                                                    uint32_t t54 = gm_l12;
                                                    gm_tqirj3ij6h0r0 t55 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l3));
                                                    gm_b16_8 t56 = gm_f_empty_slice_84b0b46();
                                                    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
                                                    gm_tqirj3ij6h0r0 t58;
                                                    gm_f_dv_assign_uj2e6nd((void *)&t58, (void *)NULL, cx, NULL, t53, &t55, t54, t57);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll39;
                                                    }
                                                    F.l3 = t58;
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                        }
gm_lb14:;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                                        uint8_t t60 = (uint8_t)(t59 == ((uint8_t)3ULL));
                                        if (!t60) {
                                            goto gm_lb16;
                                        }
                                        gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                                        gm_l13 = t61;
                                        gm_b16_8 t62 = gm_l13;
                                        gm_l14 = t62;
                                        gm_l15 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t64 = gm_l15;
                                                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint8_t t66 = (t64 < t65);
                                                if (!t66) {
                                                    goto gm_lb17;
                                                }
                                                {
                                                    void * t67 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                    uint64_t t69 = gm_l15;
                                                    {
                                                        {
                                                            void * t70 = GM_LD(void *, (((uint8_t *)t67) + (uintptr_t)t69 * 8));
                                                            gm_l16 = t70;
                                                            {
                                                                {
                                                                    uint8_t t71 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                                                                    if (!t71) {
                                                                        goto gm_lb23;
                                                                    }
                                                                    void * t72 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                    gm_l17 = t72;
                                                                    void * t73 = gm_l17;
                                                                    uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)t73) + 8) + 0));
                                                                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)14ULL));
                                                                    if (!t75) {
                                                                        goto gm_lb23;
                                                                    }
                                                                    uint32_t t76 = GM_LD(uint32_t, ((((uint8_t *)t73) + 8) + 8));
                                                                    gm_l18 = t76;
                                                                    {
                                                                        void * t77 = F.l0;
                                                                        uint32_t t78 = gm_l18;
                                                                        gm_tqirj3ij6h0r0 t79 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l3));
                                                                        gm_b16_8 t80 = gm_f_empty_slice_84b0b46();
                                                                        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
                                                                        gm_tqirj3ij6h0r0 t82;
                                                                        gm_f_dv_assign_uj2e6nd((void *)&t82, (void *)NULL, cx, NULL, t77, &t79, t78, t81);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll63;
                                                                        }
                                                                        F.l3 = t82;
                                                                    }
                                                                    goto gm_lb22;
                                                                }
gm_lb23:;
                                                            }
gm_lb22:;
                                                            goto gm_lb20;
                                                        }
gm_lb21:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 805, 44);
                                                    }
gm_lb20:;
                                                }
gm_lb19:;
                                                uint64_t t83 = gm_l15;
                                                uint64_t r84; bool o85 = __builtin_add_overflow(t83, ((uint64_t)1ULL), &r84);
                                                uint64_t t86 = r84;
                                                gm_l15 = t86;
                                            }
                                        }
                                        goto gm_ls87;
gm_ll63:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb17; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb19; }
                                        }
                                        goto gm_ll39;
gm_ls87:;
gm_lb17:;
                                        goto gm_lb12;
                                    }
gm_lb16:;
                                    {
                                        goto gm_lb12;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 803, 13);
                                }
gm_lb12:;
                                goto gm_lb10;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 802, 9);
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint64_t t88 = gm_l9;
                    uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                    uint64_t t91 = r89;
                    gm_l9 = t91;
                }
            }
            goto gm_ls92;
gm_ll39:;
            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb7; }
                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb9; }
            }
            goto gm_lad;
gm_ls92:;
gm_lb7:;
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t93 = gm_l2;
    gm_closure t94 = ((gm_closure){(void *)gm_f_fn_2nn2gc3, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t93, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 32);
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
__attribute__((aligned(4))) void gm_f_dv_forget_r56nvhf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_dv_forget_r56nvhf F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l1; /* st */
    gm_b16_8 gm_l2; /* anchors */
    gm_th2lqbo77pvsc gm_l3; /* facts */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint8_t gm_l8; /* hit */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* a */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* a */
    gm_b16_8 gm_l16; /* out */
    GM_STACK_CHECK(&F, 922u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_b16_8 gm_l20;
    uint8_t t20 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    uint8_t t21 = (uint8_t)!t20;
    if (t21) {
        gm_l17 = ((uint8_t)1);
    } else {
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l17 = t23;
    }
    uint8_t t24 = gm_l17;
    if (t24) {
        memmove(gm_out, ((uint8_t *)&gm_l1), 32);
        goto gm_fdone;
    }
    {
        memset(&gm_l3, 0, sizeof gm_l3);
    }
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
    gm_l4 = t25;
    {
        for (;;) {
            uint64_t t26 = gm_l5;
            uint64_t t27 = gm_l4;
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t29 = gm_l5;
                        gm_l6 = t29;
                        {
                            void * t30 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
                            uint64_t t32 = gm_l6;
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t30) + (uintptr_t)t32 * 96), 96);
                        }
                        void * t33 = gm_l0;
                        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 24));
                        uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 24) + 8));
                        uint64_t t36 = gm_l6;
                        if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcu88u81mgf56v, 561, 16);
                        uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t36 * 1));
                        uint8_t t38 = (uint8_t)!t37;
                        if (t38) {
                            gm_l18 = ((uint8_t)1);
                        } else {
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 16));
                            gm_l18 = t39;
                        }
                        uint8_t t40 = gm_l18;
                        if (t40) {
                            goto gm_lb3;
                        }
                        gm_l8 = ((uint8_t)0);
                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_l9 = t41;
                        gm_l10 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t42 = gm_l10;
                                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t44 = (t42 < t43);
                                if (!t44) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint64_t t47 = gm_l10;
                                    {
                                        {
                                            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t45) + (uintptr_t)t47 * 8));
                                            gm_l11 = t48;
                                            uint64_t t49 = gm_l11;
                                            gm_b16_8 t50 = gm_l2;
                                            uint8_t t51 = 0;
                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t50) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t50))) + i * 8, ((uint8_t *)&t49))) { t51 = 1; break; }
                                            uint8_t t52 = (uint8_t)(t51);
                                            if (t52) {
                                                gm_l8 = ((uint8_t)1);
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 563, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t53 = gm_l10;
                                uint64_t r54; bool o55 = __builtin_add_overflow(t53, ((uint64_t)1ULL), &r54);
                                uint64_t t56 = r54;
                                gm_l10 = t56;
                            }
                        }
gm_lb6:;
                        uint8_t t57 = gm_l8;
                        uint8_t t58 = (uint8_t)!t57;
                        if (t58) {
                            goto gm_lb3;
                        }
                        {
                            gm_trqfvmjtt4sij t59;
                            gm_f_list_kl0t9m0((void *)&t59, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l12 = t59;
                        }
                        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_l13 = t60;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t61 = gm_l14;
                                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t63 = (t61 < t62);
                                if (!t63) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t66 = gm_l14;
                                    {
                                        {
                                            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)t64) + (uintptr_t)t66 * 8));
                                            gm_l15 = t67;
                                            uint64_t t68 = gm_l15;
                                            gm_b16_8 t69 = gm_l2;
                                            uint8_t t70 = 0;
                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t69) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t69))) + i * 8, ((uint8_t *)&t68))) { t70 = 1; break; }
                                            uint8_t t71 = (uint8_t)(!t70);
                                            if (t71) {
                                                void * t72 = (void *)((uint8_t *)&F.l12);
                                                uint64_t t73 = gm_l15;
                                                gm_b0_1 t74 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t72, t73);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 568, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t75 = gm_l14;
                                uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                                uint64_t t78 = r76;
                                gm_l14 = t78;
                            }
                        }
gm_lb11:;
                        {
                            {
                                uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t79) {
                                    goto gm_lb17;
                                }
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb16;
                            }
gm_lb17:;
                            {
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb16;
                            }
gm_lb18:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 571, 12);
                        }
gm_lb16:;
                        uint8_t t80 = gm_l19;
                        if (t80) {
                            gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 8));
                            gm_b16_8 t82 = gm_f_dupe_41tmivs((void *)NULL, cx, NULL, t81, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khjd6iih7d7)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l3), t82);
                            ((uint8_t *)&gm_l3)[16] = 1;
                        }
                        uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (!t83) gm_trap("unwrap of null", gm_srcu88u81mgf56v, 572, 9);
                        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_l20 = t84;
                        {
                            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l20));
                            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint64_t t87 = gm_l6;
                            if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcu88u81mgf56v, 572, 9);
                            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                            gm_tj0ci0orfvb0u t90 = GM_LD(gm_tj0ci0orfvb0u, (((uint8_t *)&F.l7) + 24));
                            gm_t1gm0d09su5rk t91;
                            GM_ST(uint8_t, (uint8_t *)&t91 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t91 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t91 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t91 + 0), t89);
                            GM_ST(uint8_t, ((uint8_t *)&t91 + 16), ((uint8_t)0));
                            GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&t91 + 24), t90);
                            GM_ST(gm_t1gm0d09su5rk, (((uint8_t *)t85) + (uintptr_t)t87 * 96), t91);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 559, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t92 = gm_l5;
            uint64_t r93; bool o94 = __builtin_add_overflow(t92, ((uint64_t)1ULL), &r93);
            uint64_t t95 = r93;
            gm_l5 = t95;
        }
    }
gm_lb1:;
    uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t96) {
        gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l16 = t97;
    } else {
        memmove(gm_out, ((uint8_t *)&gm_l1), 32);
        goto gm_fdone;
    }
    {
        gm_b16_8 t98 = gm_l16;
        gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
        uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 24));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 28, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 0), ((uint8_t)1));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 8), t99);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 24), t100);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_freed_snfc04u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_dv_freed_snfc04u F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* a */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* x */
    GM_STACK_CHECK(&F, 323u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t9;
    gm_f_list_kl0t9m0((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t9;
    gm_b16_8 t10 = gm_l1;
    gm_l3 = t10;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = gm_l4;
                {
                    {
                        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t14) + (uintptr_t)t16 * 8));
                        gm_l5 = t17;
                        {
                            {
                                uint64_t t18 = gm_l5;
                                uint8_t t19 = gm_f_dv_is_owned_0t91hdo(t18);
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                void * t20 = gm_l0;
                                void * t21 = GM_LD(void *, (((uint8_t *)t20) + 312));
                                uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 312) + 8));
                                uint64_t t23 = gm_l5;
                                unsigned __int128 n24 = (unsigned __int128)((uint64_t)3ULL);
                                if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_srcu88u81mgf56v, 122, 40);
                                uint64_t t25 = (uint64_t)(t23 >> (int)n24);
                                uint64_t t26 = (uint64_t)t25;
                                if ((uintptr_t)t26 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t26, t22, gm_srcu88u81mgf56v, 122, 31);
                                uint64_t t27 = GM_LD(uint64_t, (((((uint8_t *)t21) + (uintptr_t)t26 * 24) + 8) + 8));
                                uint8_t t28 = ((t27 == ((uint64_t)0ULL)));
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t29 = (void *)((uint8_t *)&F.l2);
                        uint64_t t30 = gm_l5;
                        gm_b0_1 t31 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t29, t30);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 121, 5);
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
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
    F.ret = t37;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_dv_frees_pp4nfs6(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_frees_pp4nfs6 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* c */
    uint32_t gm_l2; /* t */
    gm_tiilmfd16v3fc gm_l3; /* inst */
    void * gm_l4; /* sig */
    GM_STACK_CHECK_SHALLOW(&F, 295u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t4 = gm_l1;
    gm_l2 = t4;
    {
        {
            void * t5 = gm_l0;
            void * t6 = GM_LD(void *, (((uint8_t *)t5) + 344));
            uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 344) + 8));
            uint32_t t8 = gm_l1;
            if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srcu88u81mgf56v, 1371, 17);
            uint8_t t9 = (uint8_t)((((((uint8_t *)t6) + (uintptr_t)t8 * 200) + 96))[24] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t6) + (uintptr_t)t8 * 200) + 96), 24);
            uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
            gm_l2 = t10;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 344));
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 344) + 8));
    uint32_t t14 = gm_l2;
    if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srcu88u81mgf56v, 1372, 13);
    void * t15 = (void *)(((uint8_t *)t12) + (uintptr_t)t14 * 200);
    gm_l4 = t15;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 200));
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 200) + 8));
    void * t20 = gm_l4;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 32));
    if ((uintptr_t)t21 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t21, t19, gm_srcu88u81mgf56v, 1373, 12);
    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t18) + (uintptr_t)t21 * 184) + 112));
    uint8_t t23 = (uint8_t)!t22;
    if (t23) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t24 = gm_l4;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)t24));
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_srv4cua6q51nq));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(4));
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s1v98b8mab0uo));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(12));
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(gm_srpbccplcv3s2));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(7));
    gm_tfeab279c16rr t29;
    GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t26);
    GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t27);
    GM_ST(gm_b16_8, ((uint8_t *)&t29 + 32), t28);
    uint8_t t30 = 0;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t29) + 0, ((uint8_t *)&t25))) t30 = 1;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t29) + 16, ((uint8_t *)&t25))) t30 = 1;
    if (gm_eq0iqiubfm7e(((uint8_t *)&t29) + 32, ((uint8_t *)&t25))) t30 = 1;
    uint8_t t31 = (uint8_t)(t30);
    F.ret = t31;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_dv_fresh_27hvp75(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_inexact_gg1p973(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dv_inexact_gg1p973 F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* x */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 430u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    gm_b16_8 t12 = gm_l0;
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
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t16) + (uintptr_t)t18 * 8));
                        gm_l4 = t19;
                        uint64_t t20 = gm_l4;
                        uint8_t t21 = gm_f_dv_is_exact_tmhdsbq(t20);
                        if (t21) {
                            uint64_t t22 = gm_l1;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_srcu88u81mgf56v, 48, 29);
                            uint64_t t25 = r23;
                            gm_l1 = t25;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 47, 5);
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
    uint64_t t30 = gm_l1;
    uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
    if (t31) {
        gm_b16_8 t32 = gm_l0;
        F.ret = t32;
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t33;
    gm_f_list_kl0t9m0((void *)&t33, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t33;
    gm_b16_8 t34 = gm_l0;
    gm_l6 = t34;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t35 = gm_l7;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb6;
            }
            {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t40 = gm_l7;
                {
                    {
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t38) + (uintptr_t)t40 * 8));
                        gm_l8 = t41;
                        uint64_t t42 = gm_l8;
                        uint8_t t43 = gm_f_dv_is_exact_tmhdsbq(t42);
                        uint8_t t44 = (uint8_t)!t43;
                        if (t44) {
                            void * t45 = (void *)((uint8_t *)&F.l5);
                            uint64_t t46 = gm_l8;
                            gm_b0_1 t47 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t45, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 52, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t48 = gm_l7;
            uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
            uint64_t t51 = r49;
            gm_l7 = t51;
        }
    }
gm_lb6:;
    gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
    F.ret = t53;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_inter_30896h5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_dv_inter_30896h5 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* x */
    GM_STACK_CHECK(&F, 392u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
        gm_l6 = t10;
    }
    uint8_t t11 = gm_l6;
    if (t11) {
        gm_b16_8 t12 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        F.ret = t13;
        goto gm_fret;
    }
    gm_b16_8 t14 = gm_l0;
    gm_b16_8 t15 = gm_l1;
    uint8_t t16 = gm_f_dv_subset_b73dr8c(t14, t15);
    if (t16) {
        gm_b16_8 t17 = gm_l0;
        F.ret = t17;
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t18;
    gm_f_list_kl0t9m0((void *)&t18, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t18;
    gm_b16_8 t19 = gm_l0;
    gm_l3 = t19;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l4;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t25 = gm_l4;
                {
                    {
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t23) + (uintptr_t)t25 * 8));
                        gm_l5 = t26;
                        uint64_t t27 = gm_l5;
                        gm_b16_8 t28 = gm_l1;
                        uint8_t t29 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t28) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t28))) + i * 8, ((uint8_t *)&t27))) { t29 = 1; break; }
                        uint8_t t30 = (uint8_t)(t29);
                        if (t30) {
                            void * t31 = (void *)((uint8_t *)&F.l2);
                            uint64_t t32 = gm_l5;
                            gm_b0_1 t33 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t31, t32);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 466, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l4;
            uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
            uint64_t t37 = r35;
            gm_l4 = t37;
        }
    }
gm_lb1:;
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_inval_text_vdd29fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_dv_inval_text_vdd29fa F;
    void * gm_l0; /* sig */
    gm_b16_8 gm_l1; /* param */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 376u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    void * t8 = gm_l0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 184));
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
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t13) + (uintptr_t)t15 * 40), 40);
                        void * t16 = gm_l0;
                        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 40));
                        uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 40) + 8));
                        uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&F.l5));
                        if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcu88u81mgf56v, 1221, 12);
                        gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t17) + (uintptr_t)t19 * 56));
                        gm_b16_8 t21 = gm_l1;
                        uint8_t t22 = (!gm_eq0iqiubfm7e(((uint8_t *)&t20), ((uint8_t *)&t21)));
                        if (t22) {
                            goto gm_lb3;
                        }
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        uint8_t t24 = (t23 > ((uint64_t)0ULL));
                        if (t24) {
                            void * t25 = (void *)((uint8_t *)&F.l2);
                            gm_b16_8 t26;
                            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(2));
                            gm_b0_1 t27 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t25, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t28 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 24));
                        gm_b0_1 t30 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t28, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1220, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l4;
            uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
            uint64_t t34 = r32;
            gm_l4 = t34;
        }
    }
gm_lb1:;
    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t36 = ((t35 == ((uint64_t)0ULL)));
    if (t36) {
        gm_b16_8 t37 = gm_l1;
        F.ret = t37;
        goto gm_fret;
    }
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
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
inline __attribute__((aligned(4))) uint8_t gm_f_dv_is_allocator_bs4h227(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_is_allocator_bs4h227 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 226u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_t53at80pfdus3 gm_l4;
    uint8_t gm_l5;
    {
        {
            void * t4 = gm_l0;
            void * t5 = (void *)(((uint8_t *)t4) + 8);
            gm_t88rcucg1b7uk t6 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t5, GM_CONV(gm_csguankko4lmhd, t6));
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)17ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t9;
            void * t10 = gm_l0;
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            uint32_t t12 = gm_l2;
            gm_b16_8 t13 = gm_f_adt_name_h7mjik7(t11, t12);
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s4eilu97sooh1));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(9));
            uint8_t t15 = (gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t14)));
            if (t15) {
                void * t16 = gm_l0;
                void * t17 = GM_LD(void *, ((uint8_t *)t16));
                void * t18 = GM_LD(void *, (((uint8_t *)t17) + 200));
                uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 200) + 8));
                void * t20 = gm_l0;
                void * t21 = GM_LD(void *, (((uint8_t *)t20) + 1088));
                uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 1088) + 8));
                uint32_t t23 = gm_l2;
                if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcu88u81mgf56v, 1243, 62);
                uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t21) + (uintptr_t)t23 * 208) + 16));
                if ((uintptr_t)t24 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t24, t19, gm_srcu88u81mgf56v, 1243, 50);
                uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t18) + (uintptr_t)t24 * 184) + 112));
                gm_l5 = t25;
            } else {
                gm_l5 = ((uint8_t)0);
            }
            uint8_t t26 = gm_l5;
            F.ret = t26;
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
    uint8_t t27 = gm_l3;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_dv_is_exact_tmhdsbq(uint64_t a0);
extern __attribute__((aligned(4))) uint8_t gm_f_dv_is_owned_0t91hdo(uint64_t a0);
__attribute__((aligned(4))) void gm_f_dv_join_k22s4ur(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_dv_join_k22s4ur F;
    gm_tqirj3ij6h0r0 gm_l0; /* a */
    gm_tqirj3ij6h0r0 gm_l1; /* b */
    gm_th2lqbo77pvsc gm_l2; /* out */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_b16_8 gm_l8; /* anchors */
    uint8_t gm_l9; /* dead */
    gm_b16_8 gm_l10; /* anchors */
    uint8_t gm_l11; /* dead */
    gm_b16_8 gm_l12; /* facts */
    GM_STACK_CHECK(&F, 1113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&gm_l0, a0, sizeof gm_l0);
    memcpy(&gm_l1, a1, sizeof gm_l1);
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_b16_8 gm_l15;
    gm_tj0ci0orfvb0u gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_b16_8 gm_l19;
    uint8_t t19 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    uint8_t t20 = (uint8_t)!t19;
    if (t20) {
        memmove(gm_out, ((uint8_t *)&gm_l1), 32);
        goto gm_fdone;
    }
    uint8_t t21 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    uint8_t t22 = (uint8_t)!t21;
    if (t22) {
        memmove(gm_out, ((uint8_t *)&gm_l0), 32);
        goto gm_fdone;
    }
    void * t23 = GM_LD(void *, (((uint8_t *)&gm_l0) + 8));
    void * t24 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
    uint8_t t25 = ((t23 == t24));
    if (t25) {
        memmove(gm_out, ((uint8_t *)&gm_l0), 32);
        goto gm_fdone;
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)&gm_l0) + 8) + 8));
    gm_l3 = t26;
    {
        for (;;) {
            uint64_t t27 = gm_l4;
            uint64_t t28 = gm_l3;
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t30 = gm_l4;
                        gm_l5 = t30;
                        {
                            void * t31 = GM_LD(void *, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)&gm_l0) + 8) + 8));
                            uint64_t t33 = gm_l5;
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t31) + (uintptr_t)t33 * 96), 96);
                        }
                        {
                            void * t34 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
                            uint64_t t36 = gm_l5;
                            if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srcu88u81mgf56v, 515, 15);
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t34) + (uintptr_t)t36 * 96), 96);
                        }
                        uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 24));
                        if (t37) {
                            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_b16_8 t40 = gm_f_dv_union_h8e7je5((void *)NULL, cx, NULL, t38, t39);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t40;
                            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 16));
                            if (t41) {
                                gm_l13 = ((uint8_t)1);
                            } else {
                                uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 16));
                                gm_l13 = t42;
                            }
                            uint8_t t43 = gm_l13;
                            gm_l9 = t43;
                            {
                                {
                                    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                    uint8_t t46 = ((t44 == t45));
                                    if (!t46) {
                                        goto gm_lb7;
                                    }
                                    uint8_t t47 = gm_l9;
                                    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 16));
                                    uint8_t t49 = ((t47 == t48));
                                    if (!t49) {
                                        goto gm_lb7;
                                    }
                                    goto gm_lb3;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            {
                                {
                                    uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
                                    if (t50) {
                                        goto gm_lb9;
                                    }
                                    gm_l14 = ((uint8_t)1);
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    gm_l14 = ((uint8_t)0);
                                    goto gm_lb8;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 520, 16);
                            }
gm_lb8:;
                            uint8_t t51 = gm_l14;
                            if (t51) {
                                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l0) + 8));
                                gm_b16_8 t53 = gm_f_dupe_41tmivs((void *)NULL, cx, NULL, t52, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_knu5d21t86i)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t53);
                                ((uint8_t *)&gm_l2)[16] = 1;
                            }
                            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
                            if (!t54) gm_trap("unwrap of null", gm_srcu88u81mgf56v, 521, 13);
                            gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                            gm_l15 = t55;
                            {
                                void * t56 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t58 = gm_l5;
                                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcu88u81mgf56v, 521, 13);
                                gm_b16_8 t59 = gm_l8;
                                uint8_t t60 = gm_l9;
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 16));
                                if (t61) {
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)&F.l6) + 24), 72);
                                } else {
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)&F.l7) + 24), 72);
                                }
                                gm_tj0ci0orfvb0u t62 = GM_LD(gm_tj0ci0orfvb0u, ((uint8_t *)&gm_l16));
                                gm_t1gm0d09su5rk t63;
                                GM_ST(uint8_t, (uint8_t *)&t63 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t63 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t63 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t59);
                                GM_ST(uint8_t, ((uint8_t *)&t63 + 16), t60);
                                GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&t63 + 24), t62);
                                GM_ST(gm_t1gm0d09su5rk, (((uint8_t *)t56) + (uintptr_t)t58 * 96), t63);
                            }
                            goto gm_lb3;
                        }
                        {
                            {
                                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                uint8_t t65 = ((t64 == ((uint64_t)0ULL)));
                                if (!t65) {
                                    goto gm_lb12;
                                }
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 16));
                                uint8_t t67 = (uint8_t)!t66;
                                if (!t67) {
                                    goto gm_lb12;
                                }
                                goto gm_lb3;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_b16_8 t70 = gm_f_dv_inter_30896h5((void *)NULL, cx, NULL, t68, t69);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t70;
                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 16));
                        if (t71) {
                            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 16));
                            gm_l17 = t72;
                        } else {
                            gm_l17 = ((uint8_t)0);
                        }
                        uint8_t t73 = gm_l17;
                        gm_l11 = t73;
                        {
                            {
                                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                uint8_t t76 = ((t74 == t75));
                                if (!t76) {
                                    goto gm_lb14;
                                }
                                uint8_t t77 = gm_l11;
                                uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 16));
                                uint8_t t79 = ((t77 == t78));
                                if (!t79) {
                                    goto gm_lb14;
                                }
                                goto gm_lb3;
                            }
gm_lb14:;
                        }
gm_lb13:;
                        {
                            {
                                uint8_t t80 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
                                if (t80) {
                                    goto gm_lb16;
                                }
                                gm_l18 = ((uint8_t)1);
                                goto gm_lb15;
                            }
gm_lb16:;
                            {
                                gm_l18 = ((uint8_t)0);
                                goto gm_lb15;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 528, 12);
                        }
gm_lb15:;
                        uint8_t t81 = gm_l18;
                        if (t81) {
                            gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l0) + 8));
                            gm_b16_8 t83 = gm_f_dupe_41tmivs((void *)NULL, cx, NULL, t82, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kj1lccicri4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t83);
                            ((uint8_t *)&gm_l2)[16] = 1;
                        }
                        uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
                        if (!t84) gm_trap("unwrap of null", gm_srcu88u81mgf56v, 529, 9);
                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                        gm_l19 = t85;
                        {
                            void * t86 = GM_LD(void *, ((uint8_t *)&gm_l19));
                            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint64_t t88 = gm_l5;
                            if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_srcu88u81mgf56v, 529, 9);
                            gm_b16_8 t89 = gm_l10;
                            uint8_t t90 = gm_l11;
                            gm_tj0ci0orfvb0u t91 = GM_LD(gm_tj0ci0orfvb0u, (((uint8_t *)&F.l6) + 24));
                            gm_t1gm0d09su5rk t92;
                            GM_ST(uint8_t, (uint8_t *)&t92 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t92 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t92 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t89);
                            GM_ST(uint8_t, ((uint8_t *)&t92 + 16), t90);
                            GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&t92 + 24), t91);
                            GM_ST(gm_t1gm0d09su5rk, (((uint8_t *)t86) + (uintptr_t)t88 * 96), t92);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 513, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t93 = gm_l4;
            uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
            uint64_t t96 = r94;
            gm_l4 = t96;
        }
    }
gm_lb1:;
    uint8_t t97 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t97) {
        gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_l12 = t98;
    } else {
        memmove(gm_out, ((uint8_t *)&gm_l0), 32);
        goto gm_fdone;
    }
    {
        gm_b16_8 t99 = gm_l12;
        gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
        uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 24));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 28, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 0), ((uint8_t)1));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 8), t100);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 24), t101);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_jump_nssacsf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_te9hrk0u35rev a1, const void * a2, uint8_t a3, gm_b16_8 a4) {
    struct gm_fr_dv_jump_nssacsf F;
    void * gm_l0; /* w */
    gm_te9hrk0u35rev gm_l1; /* target */
    gm_tqirj3ij6h0r0 gm_l2; /* st */
    uint8_t gm_l3; /* is_break */
    gm_b16_8 gm_l4; /* leaves */
    uint32_t gm_l5; /* levels */
    uint32_t gm_l6; /* label */
    uint64_t gm_l7; /* i */
    uint64_t gm_l8; /* depth */
    gm_tqirj3ij6h0r0 gm_l9; /* out */
    GM_STACK_CHECK(&F, 670u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_l4 = a4;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l5 = t11;
            uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)&gm_l1) + 4) + 4));
            gm_l6 = t12;
            uint32_t t13 = gm_l5;
            uint8_t t14 = (!(t13 == ((uint32_t)0ULL)));
            if (t14) {
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 96) + 8));
            gm_l7 = t16;
            {
                for (;;) {
                    uint64_t t17 = gm_l7;
                    uint8_t t18 = (t17 > ((uint64_t)0ULL));
                    if (!t18) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t19 = gm_l7;
                        uint64_t r20; bool o21 = __builtin_sub_overflow(t19, ((uint64_t)1ULL), &r20);
                        if (o21) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 823, 9);
                        uint64_t t22 = r20;
                        gm_l7 = t22;
                        void * t23 = gm_l0;
                        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 96));
                        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 96) + 8));
                        uint64_t t26 = gm_l7;
                        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcu88u81mgf56v, 824, 12);
                        uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 128));
                        uint32_t t28 = gm_l6;
                        uint8_t t29 = (!(t27 == t28));
                        if (t29) {
                            goto gm_lb5;
                        }
                        void * t30 = gm_l0;
                        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 96));
                        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 96) + 8));
                        uint64_t t33 = gm_l7;
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcu88u81mgf56v, 825, 18);
                        uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 128) + 8));
                        gm_l8 = t34;
                        {
                            {
                                uint8_t t35 = gm_l3;
                                uint8_t t36 = (uint8_t)!t35;
                                if (!t36) {
                                    goto gm_lb7;
                                }
                                void * t37 = gm_l0;
                                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 96));
                                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 96) + 8));
                                uint64_t t40 = gm_l7;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srcu88u81mgf56v, 827, 29);
                                uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t38) + (uintptr_t)t40 * 128) + 16));
                                if (!t41) {
                                    goto gm_lb7;
                                }
                                uint64_t t42 = gm_l8;
                                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                                if (o44) gm_trap("integer overflow in `+`", gm_srcu88u81mgf56v, 827, 50);
                                uint64_t t45 = r43;
                                gm_l8 = t45;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t46 = gm_l0;
                        GM_ST(uint8_t, (((uint8_t *)t46) + 216), ((uint8_t)1));
                        void * t47 = gm_l0;
                        void * t48 = (void *)(((uint8_t *)t47) + 176);
                        gm_f_truncate_ut568hj(t48, ((uint64_t)0ULL));
                        {
                            void * t49 = gm_l0;
                            uint64_t t50 = gm_l8;
                            gm_tqirj3ij6h0r0 t51 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l2));
                            gm_tspaqmk183cri t52;
                            GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
                            GM_ST(uint8_t, (uint8_t *)&t52 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
                            gm_f_dv_leave_1818jld((void *)&gm_l9, (void *)NULL, cx, NULL, t49, &t51, t50, t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t53 = gm_l0;
                        GM_ST(uint8_t, (((uint8_t *)t53) + 216), ((uint8_t)0));
                        uint8_t t54 = gm_l3;
                        if (t54) {
                            void * t55 = gm_l0;
                            gm_b16_8 t56 = gm_l4;
                            gm_t9qkh0rsooc8d t57;
                            GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)1ULL));
                            gm_b0_1 t58 = gm_f_dv_check_leaves_kgt1i86((void *)NULL, cx, NULL, t55, t56, t57);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t59 = gm_l0;
                                void * t60 = GM_LD(void *, (((uint8_t *)t59) + 96));
                                uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 96) + 8));
                                uint64_t t62 = gm_l7;
                                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srcu88u81mgf56v, 834, 13);
                                void * t63 = gm_l0;
                                void * t64 = GM_LD(void *, (((uint8_t *)t63) + 96));
                                uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 96) + 8));
                                uint64_t t66 = gm_l7;
                                if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcu88u81mgf56v, 834, 38);
                                gm_tqirj3ij6h0r0 t67;
                                gm_f_dv_join_k22s4ur((void *)&t67, (void *)NULL, cx, NULL, &(*(gm_tqirj3ij6h0r0 *)((((uint8_t *)t64) + (uintptr_t)t66 * 128) + 56)), &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l9)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(gm_tqirj3ij6h0r0, ((((uint8_t *)t60) + (uintptr_t)t62 * 128) + 56), t67);
                            }
                            void * t68 = gm_l0;
                            void * t69 = GM_LD(void *, (((uint8_t *)t68) + 96));
                            uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 96) + 8));
                            uint64_t t71 = gm_l7;
                            if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcu88u81mgf56v, 835, 13);
                            void * t72 = (void *)((((uint8_t *)t69) + (uintptr_t)t71 * 128) + 88);
                            gm_b16_8 t73 = gm_l4;
                            gm_b0_1 t74 = gm_f_extend_m02qla0((void *)NULL, cx, NULL, t72, t73);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t75 = gm_l0;
                            void * t76 = GM_LD(void *, (((uint8_t *)t75) + 96));
                            uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 96) + 8));
                            uint64_t t78 = gm_l7;
                            if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srcu88u81mgf56v, 837, 13);
                            void * t79 = gm_l0;
                            void * t80 = GM_LD(void *, (((uint8_t *)t79) + 96));
                            uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t79) + 96) + 8));
                            uint64_t t82 = gm_l7;
                            if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcu88u81mgf56v, 837, 39);
                            gm_tqirj3ij6h0r0 t83;
                            gm_f_dv_join_k22s4ur((void *)&t83, (void *)NULL, cx, NULL, &(*(gm_tqirj3ij6h0r0 *)((((uint8_t *)t80) + (uintptr_t)t82 * 128) + 24)), &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l9)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_tqirj3ij6h0r0, ((((uint8_t *)t76) + (uintptr_t)t78 * 128) + 24), t83);
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb5:;
                }
            }
gm_lb3:;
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
__attribute__((aligned(4))) void gm_f_dv_kill_cu5foc1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, const void * a3) {
    struct gm_fr_dv_kill_cu5foc1 F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l1; /* st */
    gm_b16_8 gm_l2; /* anchors */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* a */
    gm_th2lqbo77pvsc gm_l7; /* facts */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint8_t gm_l12; /* hit */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* a */
    gm_b16_8 gm_l16; /* fs */
    gm_b16_8 gm_l17; /* fs */
    GM_STACK_CHECK(&F, 1058u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t t20 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    uint8_t t21 = (uint8_t)!t20;
    if (t21) {
        gm_l18 = ((uint8_t)1);
    } else {
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
        gm_l18 = t23;
    }
    uint8_t t24 = gm_l18;
    if (t24) {
        memmove(gm_out, ((uint8_t *)&gm_l1), 32);
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t25) + 352));
    if (t26) {
        void * t27 = gm_l0;
        gm_b16_8 t28 = gm_l2;
        gm_b0_1 t29 = gm_f_dv_note_kills_ti5qe4b((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t30 = (uint8_t)(((((uint8_t *)a3) + 24))[32] != 0);
                if (t30) {
                    goto gm_lb2;
                }
                gm_l19 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l19 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 584, 12);
        }
gm_lb1:;
        uint8_t t31 = gm_l19;
        if (t31) {
            memmove(gm_out, ((uint8_t *)&gm_l1), 32);
            goto gm_fdone;
        }
    }
    void * t32 = gm_l0;
    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 216));
    if (t33) {
        gm_b16_8 t34 = gm_l2;
        gm_l4 = t34;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t35 = gm_l5;
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t37 = (t35 < t36);
                if (!t37) {
                    goto gm_lb4;
                }
                {
                    void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t40 = gm_l5;
                    {
                        {
                            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t38) + (uintptr_t)t40 * 8));
                            gm_l6 = t41;
                            {
                                void * t42 = gm_l0;
                                void * t43 = (void *)(((uint8_t *)t42) + 176);
                                uint64_t t44 = gm_l6;
                                gm_tj0ci0orfvb0u t45 = GM_LD(gm_tj0ci0orfvb0u, ((uint8_t *)a3));
                                gm_tb770k8naoe7c t46;
                                GM_ST(uint64_t, ((uint8_t *)&t46 + 0), t44);
                                GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&t46 + 8), t45);
                                gm_b0_1 t47 = gm_f_push_8one8c3((void *)NULL, cx, NULL, t43, &t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 587, 9);
                    }
gm_lb7:;
                }
gm_lb6:;
                uint64_t t48 = gm_l5;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                uint64_t t51 = r49;
                gm_l5 = t51;
            }
        }
gm_lb4:;
    }
    {
        memset(&gm_l7, 0, sizeof gm_l7);
    }
    gm_l9 = ((uint64_t)0ULL);
    uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
    gm_l8 = t52;
    {
        for (;;) {
            uint64_t t53 = gm_l9;
            uint64_t t54 = gm_l8;
            uint8_t t55 = (t53 < t54);
            if (!t55) {
                goto gm_lb9;
            }
            {
                {
                    {
                        uint64_t t56 = gm_l9;
                        gm_l10 = t56;
                        {
                            void * t57 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
                            uint64_t t59 = gm_l10;
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t57) + (uintptr_t)t59 * 96), 96);
                        }
                        void * t60 = gm_l0;
                        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 24));
                        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 24) + 8));
                        uint64_t t63 = gm_l10;
                        if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_srcu88u81mgf56v, 592, 16);
                        uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)t61) + (uintptr_t)t63 * 1));
                        uint8_t t65 = (uint8_t)!t64;
                        if (t65) {
                            gm_l20 = ((uint8_t)1);
                        } else {
                            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 16));
                            gm_l20 = t66;
                        }
                        uint8_t t67 = gm_l20;
                        if (t67) {
                            goto gm_lb11;
                        }
                        gm_l12 = ((uint8_t)0);
                        gm_b16_8 t68 = gm_l2;
                        gm_l13 = t68;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t69 = gm_l14;
                                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t71 = (t69 < t70);
                                if (!t71) {
                                    goto gm_lb14;
                                }
                                {
                                    void * t72 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t74 = gm_l14;
                                    {
                                        {
                                            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                                            gm_l15 = t75;
                                            uint64_t t76 = gm_l15;
                                            gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                            uint8_t t78 = 0;
                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t77) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t77))) + i * 8, ((uint8_t *)&t76))) { t78 = 1; break; }
                                            uint8_t t79 = (uint8_t)(t78);
                                            if (t79) {
                                                gm_l12 = ((uint8_t)1);
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 594, 9);
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                uint64_t t80 = gm_l14;
                                uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
                                uint64_t t83 = r81;
                                gm_l14 = t83;
                            }
                        }
gm_lb14:;
                        uint8_t t84 = gm_l12;
                        uint8_t t85 = (uint8_t)!t84;
                        if (t85) {
                            goto gm_lb11;
                        }
                        uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
                        if (t86) {
                            gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                            gm_l16 = t87;
                        } else {
                            gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 8));
                            gm_b16_8 t89 = gm_f_dupe_41tmivs((void *)NULL, cx, NULL, t88, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1576do9knb)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t89;
                        }
                        {
                            void * t90 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t92 = gm_l10;
                            if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcu88u81mgf56v, 599, 9);
                            gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_tj0ci0orfvb0u t94 = GM_LD(gm_tj0ci0orfvb0u, ((uint8_t *)a3));
                            gm_t1gm0d09su5rk t95;
                            GM_ST(uint8_t, (uint8_t *)&t95 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t95 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t95 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t93);
                            GM_ST(uint8_t, ((uint8_t *)&t95 + 16), ((uint8_t)1));
                            GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&t95 + 24), t94);
                            GM_ST(gm_t1gm0d09su5rk, (((uint8_t *)t90) + (uintptr_t)t92 * 96), t95);
                        }
                        {
                            gm_b16_8 t96 = gm_l16;
                            GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t96);
                            ((uint8_t *)&gm_l7)[16] = 1;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 590, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t97 = gm_l9;
            uint64_t r98; bool o99 = __builtin_add_overflow(t97, ((uint64_t)1ULL), &r98);
            uint64_t t100 = r98;
            gm_l9 = t100;
        }
    }
gm_lb9:;
    uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t101) {
        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l17 = t102;
    } else {
        memmove(gm_out, ((uint8_t *)&gm_l1), 32);
        goto gm_fdone;
    }
    {
        gm_b16_8 t103 = gm_l17;
        gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
        uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 24));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 28, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 0), ((uint8_t)1));
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 8), t104);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tqirj3ij6h0r0 *)gm_out) + 24), t105);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_kill_label_7vk6mov(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2) {
    struct gm_fr_dv_kill_label_7vk6mov F;
    void * gm_l0; /* w */
    uint8_t gm_l2; /* first */
    gm_b16_8 gm_l3; /* name */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_b16_8 gm_l4;
    uint8_t t2 = GM_LD(uint8_t, (((uint8_t *)a1) + 12));
    if (t2) {
        uint8_t t3 = gm_l2;
        if (t3) {
            gm_b16_8 t4;
            GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si864rafo584f));
            GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
            gm_l4 = t4;
        } else {
            gm_b16_8 t5;
            GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s6ufoan0a9t6u));
            GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(10));
            gm_l4 = t5;
        }
        gm_b16_8 t6 = gm_l4;
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 24));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 24) + 8));
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcu88u81mgf56v, 622, 13);
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t9) + (uintptr_t)t11 * 40));
    gm_l3 = t12;
    gm_b16_8 t13 = gm_l3;
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)gm_cs1qbc2gaqs));
    uint8_t t15 = (gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t14)));
    if (t15) {
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_s8gkio2134kd6));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(69));
        F.ret = t16;
        goto gm_fret;
    }
    gm_b16_8 t17 = gm_l3;
    gm_tnpifv20irnph t18;
    GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t17);
    gm_b16_8 t19 = gm_f_format_0jd2rfq((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
    F.ret = t20;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_dv_leaf_r78ejok(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_dv_leave_1818jld(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, gm_tspaqmk183cri a3) {
    struct gm_fr_dv_leave_1818jld F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l1; /* st0 */
    uint64_t gm_l2; /* depth */
    gm_tspaqmk183cri gm_l3; /* how */
    gm_tqirj3ij6h0r0 gm_l4; /* st */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    {
        memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l1), 32);
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 56) + 8));
    gm_l5 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l5;
            uint64_t t8 = gm_l2;
            uint8_t t9 = (t7 > t8);
            if (!t9) {
                goto gm_lb1;
            }
            uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
            if (!t10) {
                goto gm_lb1;
            }
            {
                uint64_t t11 = gm_l5;
                uint64_t r12; bool o13 = __builtin_sub_overflow(t11, ((uint64_t)1ULL), &r12);
                if (o13) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 761, 9);
                uint64_t t14 = r12;
                gm_l5 = t14;
                {
                    void * t15 = gm_l0;
                    uint64_t t16 = gm_l5;
                    gm_tspaqmk183cri t17 = gm_l3;
                    gm_tqirj3ij6h0r0 t18 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                    gm_f_dv_leave_one_foiufvd((void *)&gm_l4, (void *)NULL, cx, NULL, t15, &t18, t16, t17);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l4), 32);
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
__attribute__((aligned(4))) void gm_f_dv_leave_one_foiufvd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, gm_tspaqmk183cri a3) {
    struct gm_fr_dv_leave_one_foiufvd F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l1; /* st0 */
    uint64_t gm_l2; /* i */
    gm_tspaqmk183cri gm_l3; /* how */
    gm_tqirj3ij6h0r0 gm_l4; /* st */
    uint64_t gm_l5; /* j */
    gm_tgtub0v94d5u5 gm_l6; /* d */
    gm_tqs5p4n2tq19v gm_l7; /* err */
    uint8_t gm_l8; /* e */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l11; /* l */
    GM_STACK_CHECK(&F, 754u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    {
        memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l1), 32);
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 56));
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 56) + 8));
    uint64_t t18 = gm_l2;
    if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srcu88u81mgf56v, 770, 10);
    uint64_t t19 = GM_LD(uint64_t, (((((uint8_t *)t16) + (uintptr_t)t18 * 80) + 40) + 8));
    gm_l5 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint8_t t21 = (t20 > ((uint64_t)0ULL));
            if (!t21) {
                goto gm_lb1;
            }
            uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l5;
                uint64_t r24; bool o25 = __builtin_sub_overflow(t23, ((uint64_t)1ULL), &r24);
                if (o25) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 772, 9);
                uint64_t t26 = r24;
                gm_l5 = t26;
                void * t27 = gm_l0;
                void * t28 = GM_LD(void *, (((uint8_t *)t27) + 56));
                uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 56) + 8));
                uint64_t t30 = gm_l2;
                if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srcu88u81mgf56v, 773, 14);
                void * t31 = GM_LD(void *, ((((uint8_t *)t28) + (uintptr_t)t30 * 80) + 40));
                uint64_t t32 = GM_LD(uint64_t, (((((uint8_t *)t28) + (uintptr_t)t30 * 80) + 40) + 8));
                uint64_t t33 = gm_l5;
                if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcu88u81mgf56v, 773, 14);
                gm_tgtub0v94d5u5 t34 = GM_LD(gm_tgtub0v94d5u5, (((uint8_t *)t31) + (uintptr_t)t33 * 16));
                gm_l6 = t34;
                uint8_t t35 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                if (t35) {
                    {
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                            if (!t37) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                            if (!t39) {
                                goto gm_lb6;
                            }
                            gm_tqs5p4n2tq19v t40 = GM_LD(gm_tqs5p4n2tq19v, (((uint8_t *)&gm_l3) + 1));
                            gm_l7 = t40;
                            {
                                {
                                    uint8_t t41 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
                                    if (!t41) {
                                        goto gm_lb8;
                                    }
                                    uint8_t t42 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                                    gm_l8 = t42;
                                    uint8_t t43 = gm_l8;
                                    uint8_t t44 = (uint8_t)!t43;
                                    if (t44) {
                                        goto gm_lb3;
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                {
                                    void * t45 = gm_l0;
                                    void * t46 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                                    gm_tqirj3ij6h0r0 t47 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                                    gm_f_dv_forget_assigned_ieqr833((void *)&gm_l4, (void *)NULL, cx, NULL, t45, &t47, t46);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 775, 13);
                    }
gm_lb4:;
                }
                {
                    void * t48 = gm_l0;
                    void * t49 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
                    gm_tqirj3ij6h0r0 t50 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                    gm_f_dv_expr_6g5847r((void *)&gm_l4, (void *)NULL, cx, NULL, t48, t49, &t50, ((void *)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t51 = gm_l0;
    void * t52 = GM_LD(void *, (((uint8_t *)t51) + 56));
    uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 56) + 8));
    uint64_t t54 = gm_l2;
    if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcu88u81mgf56v, 788, 14);
    gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t52) + (uintptr_t)t54 * 80));
    gm_l9 = t55;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t56 = gm_l10;
            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t58 = (t56 < t57);
            if (!t58) {
                goto gm_lb9;
            }
            {
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t61 = gm_l10;
                {
                    {
                        uint32_t t62 = GM_LD(uint32_t, (((uint8_t *)t59) + (uintptr_t)t61 * 4));
                        gm_l11 = t62;
                        void * t63 = gm_l0;
                        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 40));
                        uint64_t t65 = GM_LD(uint64_t, ((((uint8_t *)t63) + 40) + 8));
                        uint32_t t66 = gm_l11;
                        if ((uintptr_t)t66 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t66, t65, gm_srcu88u81mgf56v, 789, 16);
                        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)t66 * 1));
                        uint8_t t68 = (uint8_t)!t67;
                        if (t68) {
                            goto gm_lb11;
                        }
                        {
                            void * t69 = gm_l0;
                            uint32_t t70 = gm_l11;
                            gm_tqirj3ij6h0r0 t71 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                            uint64_t t72 = gm_f_dv_local_hgv746c(t70);
                            gm_b16_8 t73 = gm_f_dv_one_pe4rln6((void *)NULL, cx, NULL, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 8));
                            void * t76 = GM_LD(void *, (((uint8_t *)t75) + 24));
                            uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 24) + 8));
                            uint32_t t78 = gm_l11;
                            if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srcu88u81mgf56v, 790, 62);
                            gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t76) + (uintptr_t)t78 * 40) + 24));
                            uint32_t t80 = gm_l11;
                            gm_ttu09lij36f8c t81;
                            memset(&t81, 0, sizeof t81);
                            gm_tj0ci0orfvb0u t82;
                            GM_ST(uint8_t, (uint8_t *)&t82 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t82 + 14, 0);
                            GM_ST(uint32_t, (uint8_t *)&t82 + 20, 0);
                            GM_ST(uint8_t, (uint8_t *)&t82 + 65, 0);
                            GM_ST(uint16_t, (uint8_t *)&t82 + 66, 0);
                            GM_ST(uint32_t, (uint8_t *)&t82 + 68, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t82 + 0), t79);
                            GM_ST(uint8_t, ((uint8_t *)&t82 + 12), ((uint8_t)0));
                            GM_ST(uint32_t, ((uint8_t *)&t82 + 16), t80);
                            GM_ST(gm_ttu09lij36f8c, ((uint8_t *)&t82 + 24), t81);
                            GM_ST(uint8_t, ((uint8_t *)&t82 + 64), ((uint8_t)0));
                            gm_f_dv_kill_cu5foc1((void *)&gm_l4, (void *)NULL, cx, NULL, t69, &t71, t73, &t82);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 788, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t83 = gm_l10;
            uint64_t r84; bool o85 = __builtin_add_overflow(t83, ((uint64_t)1ULL), &r84);
            uint64_t t86 = r84;
            gm_l10 = t86;
        }
    }
gm_lb9:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l4), 32);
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
extern __attribute__((aligned(4))) uint64_t gm_f_dv_local_hgv746c(uint32_t a0);
extern __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_dv_local_of_0ob1arj(uint64_t a0);
__attribute__((aligned(4))) void gm_f_dv_locate_auhkc9n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_dv_locate_auhkc9n F;
    void * gm_l0; /* w */
    void * gm_l1; /* p */
    void * gm_l2; /* st */
    gm_b16_8 gm_l3; /* none */
    uint32_t gm_l4; /* l */
    void * gm_l5; /* base */
    uint32_t gm_l6; /* i */
    void * gm_l9; /* base */
    void * gm_l10; /* index */
    gm_b16_8 gm_l11; /* a */
    void * gm_l12; /* x */
    gm_b16_8 gm_l13; /* a */
    GM_STACK_CHECK(&F, 1181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t5nari8e8p9vm gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_t53at80pfdus3 gm_l17;
    gm_t5nari8e8p9vm gm_l18;
    gm_b16_8 t19 = gm_f_empty_slice_d914i5u();
    gm_l3 = t19;
    void * t20 = gm_l1;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)14ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, ((((uint8_t *)t20) + 8) + 8));
            gm_l4 = t23;
            uint32_t t24 = gm_l4;
            uint64_t t25 = gm_f_dv_local_hgv746c(t24);
            gm_b16_8 t26 = gm_f_dv_one_pe4rln6((void *)NULL, cx, NULL, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t27 = gm_l4;
            uint64_t t28 = gm_f_dv_local_hgv746c(t27);
            gm_tf5srh4mp4b3i t29;
            GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t29 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t29), t28);
            ((uint8_t *)&t29)[8] = 1;
            gm_b16_8 t30 = gm_l3;
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t26);
            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t29);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t31);
            goto gm_fdone;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)15ULL));
                    if (!t33) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)16ULL));
                    if (!t35) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_b16_8 t36 = gm_f_empty_slice_84b0b46();
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
            gm_tf5srh4mp4b3i t38;
            memset(&t38, 0, sizeof t38);
            gm_b16_8 t39 = gm_l3;
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t37);
            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t40);
            goto gm_fdone;
        }
gm_lb3:;
        {
            uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)18ULL));
            if (!t42) {
                goto gm_lb7;
            }
            void * t43 = GM_LD(void *, ((((uint8_t *)t20) + 8) + 8));
            gm_l5 = t43;
            uint32_t t44 = GM_LD(uint32_t, (((((uint8_t *)t20) + 8) + 8) + 8));
            gm_l6 = t44;
            {
                void * t45 = gm_l0;
                void * t46 = gm_l5;
                void * t47 = gm_l2;
                gm_f_dv_locate_auhkc9n((void *)&F.l7, (void *)NULL, cx, NULL, t45, t46, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t48 = (uint8_t)(((((uint8_t *)&F.l7) + 16))[8] != 0);
                    if (t48) {
                        goto gm_lb9;
                    }
                    gm_l15 = ((uint8_t)1);
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    gm_l15 = ((uint8_t)0);
                    goto gm_lb8;
                }
gm_lb10:;
                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 900, 16);
            }
gm_lb8:;
            uint8_t t49 = gm_l15;
            if (t49) {
                memmove(gm_out, ((uint8_t *)&F.l7), 48);
                goto gm_fdone;
            }
            {
                gm_trqfvmjtt4sij t50;
                gm_f_list_go2qg0b((void *)&t50, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t50;
            }
            void * t51 = (void *)((uint8_t *)&F.l8);
            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 32));
            gm_b0_1 t53 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t54 = (void *)((uint8_t *)&F.l8);
            uint32_t t55 = gm_l6;
            gm_b0_1 t56 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_tf5srh4mp4b3i t58 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)&F.l7) + 16));
                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t57);
                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t58);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t60);
                goto gm_fdone;
            }
        }
gm_lb7:;
        {
            uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)19ULL));
            if (!t62) {
                goto gm_lb11;
            }
            void * t63 = GM_LD(void *, ((((uint8_t *)t20) + 8) + 8));
            gm_l9 = t63;
            void * t64 = GM_LD(void *, (((((uint8_t *)t20) + 8) + 8) + 8));
            gm_l10 = t64;
            {
                void * t65 = gm_l0;
                void * t66 = GM_LD(void *, ((uint8_t *)t65));
                void * t67 = (void *)(((uint8_t *)t66) + 8);
                void * t68 = gm_l9;
                gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t68));
                gm_f_kind_jcnt4hm((void *)&gm_l17, t67, GM_CONV(gm_csguankko4lmhd, t69));
            }
            {
                {
                    uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                    uint8_t t71 = (uint8_t)(t70 == ((uint8_t)11ULL));
                    if (!t71) {
                        goto gm_lb13;
                    }
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)20ULL));
                    if (!t73) {
                        goto gm_lb14;
                    }
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb12;
                }
gm_lb14:;
                {
                    gm_l16 = ((uint8_t)0);
                    goto gm_lb12;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 907, 21);
            }
gm_lb12:;
            uint8_t t74 = gm_l16;
            if (t74) {
                void * t75 = gm_l0;
                void * t76 = gm_l9;
                void * t77 = gm_l2;
                gm_f_dv_locate_auhkc9n((void *)&gm_l18, (void *)NULL, cx, NULL, t75, t76, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                gm_l11 = t78;
            } else {
                void * t79 = gm_l0;
                void * t80 = gm_l9;
                void * t81 = gm_l2;
                gm_b16_8 t82 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t79, t80, t81);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t83 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t83;
            }
            {
                void * t84 = gm_l2;
                void * t85 = gm_l0;
                void * t86 = gm_l10;
                void * t87 = gm_l2;
                gm_tqirj3ij6h0r0 t88;
                gm_f_dv_expr_6g5847r((void *)&t88, (void *)NULL, cx, NULL, t85, t86, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)t87)), ((void *)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)t84), t88);
            }
            {
                gm_b16_8 t89 = gm_l11;
                gm_tf5srh4mp4b3i t90;
                memset(&t90, 0, sizeof t90);
                gm_b16_8 t91 = gm_l3;
                gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t89);
                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t90);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t92);
                goto gm_fdone;
            }
        }
gm_lb11:;
        {
            uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t20) + 8) + 0));
            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)17ULL));
            if (!t94) {
                goto gm_lb16;
            }
            void * t95 = GM_LD(void *, ((((uint8_t *)t20) + 8) + 8));
            gm_l12 = t95;
            void * t96 = gm_l0;
            void * t97 = gm_l12;
            void * t98 = gm_l2;
            gm_b16_8 t99 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t96, t97, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t99;
            gm_b16_8 t100 = gm_l13;
            gm_b16_8 t101 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t102 = gm_l13;
            gm_tf5srh4mp4b3i t103 = gm_f_dv_exact_root_ku4sa2a(t102);
            gm_b16_8 t104 = gm_l3;
            gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&t104));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t101);
            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t103);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t105);
            goto gm_fdone;
        }
gm_lb16:;
        {
            void * t106 = gm_l0;
            void * t107 = gm_l1;
            void * t108 = gm_l2;
            gm_b16_8 t109 = gm_f_dv_value_l5vht6r((void *)NULL, cx, NULL, t106, t107, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t110 = gm_f_dv_inexact_gg1p973((void *)NULL, cx, NULL, t109);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tf5srh4mp4b3i t111;
            memset(&t111, 0, sizeof t111);
            gm_b16_8 t112 = gm_l3;
            gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 0), t110);
            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 16), t111);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5nari8e8p9vm *)gm_out) + 32), t113);
            goto gm_fdone;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 895, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l14), 48);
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
__attribute__((aligned(4))) void gm_f_dv_loop_8lcks0v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, void * a3) {
    struct gm_fr_dv_loop_8lcks0v F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l2; /* st */
    void * gm_l3; /* out */
    gm_tqirj3ij6h0r0 gm_l4; /* entry */
    uint64_t gm_l5; /* saved */
    uint64_t gm_l6; /* depth */
    gm_tqirj3ij6h0r0 gm_l8; /* b */
    gm_tqirj3ij6h0r0 gm_l10; /* back */
    void * gm_l11; /* x */
    gm_tqirj3ij6h0r0 gm_l12; /* fail */
    gm_tqirj3ij6h0r0 gm_l13; /* next */
    void * gm_l14; /* o */
    GM_STACK_CHECK(&F, 1526u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    gm_l3 = a3;
    gm_tsvu5eek2lp0f gm_l15;
    memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l2), 32);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t9 = gm_l0;
                uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 136) + 8));
                gm_l5 = t10;
                void * t11 = gm_l0;
                uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 56) + 8));
                gm_l6 = t12;
                {
                    void * t13 = gm_l0;
                    void * t14 = (void *)(((uint8_t *)t13) + 56);
                    gm_trqfvmjtt4sij t15;
                    gm_f_list_go2qg0b((void *)&t15, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_trqfvmjtt4sij t16;
                    gm_f_list_q1ac2iq((void *)&t16, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_td7pkamr64l0c t17;
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t17 + 0), t15);
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t17 + 40), t16);
                    gm_b0_1 t18 = gm_f_push_muti2k5((void *)NULL, cx, NULL, t14, &t17);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t19 = gm_l0;
                    gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                    gm_tqirj3ij6h0r0 t21 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                    gm_f_dv_cond_v62q81n((void *)&F.l7, (void *)NULL, cx, NULL, t19, t20, &t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t22 = gm_l0;
                    void * t23 = (void *)(((uint8_t *)t22) + 96);
                    uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)a1));
                    uint64_t t25 = gm_l6;
                    void * t26 = gm_l0;
                    void * t27 = gm_l0;
                    gm_tqirj3ij6h0r0 t28 = GM_LD(gm_tqirj3ij6h0r0, (((uint8_t *)t26) + 240));
                    gm_tqirj3ij6h0r0 t29 = GM_LD(gm_tqirj3ij6h0r0, (((uint8_t *)t27) + 240));
                    gm_trqfvmjtt4sij t30;
                    gm_f_list_i5g1tv2((void *)&t30, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbru0016hm4f3 t31;
                    GM_ST(uint32_t, (uint8_t *)&t31 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t31 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&t31 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t31 + 20, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t31 + 0), t24);
                    GM_ST(uint64_t, ((uint8_t *)&t31 + 8), t25);
                    GM_ST(uint8_t, ((uint8_t *)&t31 + 16), ((uint8_t)1));
                    GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&t31 + 24), t28);
                    GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&t31 + 56), t29);
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t31 + 88), t30);
                    gm_b0_1 t32 = gm_f_push_5fj4298((void *)NULL, cx, NULL, t23, &t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, (((uint8_t *)a1) + 24));
                    gm_tqirj3ij6h0r0 t35 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&F.l7));
                    gm_f_dv_block_pt8cvuf((void *)&gm_l8, (void *)NULL, cx, NULL, t33, t34, &t35, ((void *)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t36 = gm_l0;
                    void * t37 = (void *)(((uint8_t *)t36) + 96);
                    gm_f_pop_duuo7tj((void *)&gm_l15, t37);
                }
                uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l15))[128] != 0);
                if (t38) {
                    memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l15), 128);
                } else {
                    void * t39 = gm_l0;
                    memmove(gm_out, (((uint8_t *)t39) + 240), 32);
                    goto gm_fdone;
                }
                {
                    gm_tqirj3ij6h0r0 t40 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l8));
                    gm_tqirj3ij6h0r0 t41 = GM_LD(gm_tqirj3ij6h0r0, (((uint8_t *)&F.l9) + 24));
                    gm_f_dv_join_k22s4ur((void *)&gm_l10, (void *)NULL, cx, NULL, &t40, &t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    {
                        uint8_t t42 = (uint8_t)(GM_LD(void *, (((uint8_t *)a1) + 32)) != 0);
                        if (!t42) {
                            goto gm_lb5;
                        }
                        void * t43 = GM_LD(void *, (((uint8_t *)a1) + 32));
                        gm_l11 = t43;
                        {
                            void * t44 = gm_l0;
                            void * t45 = gm_l11;
                            gm_tqirj3ij6h0r0 t46 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l10));
                            gm_f_dv_expr_6g5847r((void *)&gm_l10, (void *)NULL, cx, NULL, t44, t45, &t46, ((void *)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                }
gm_lb4:;
                {
                    void * t47 = gm_l0;
                    uint64_t t48 = gm_l6;
                    gm_tqirj3ij6h0r0 t49 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l10));
                    gm_tspaqmk183cri t50;
                    GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                    GM_ST(uint8_t, (uint8_t *)&t50 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
                    gm_f_dv_leave_1818jld((void *)&gm_l10, (void *)NULL, cx, NULL, t47, &t49, t48, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t51 = gm_l0;
                    uint64_t t52 = gm_l6;
                    gm_tqirj3ij6h0r0 t53 = GM_LD(gm_tqirj3ij6h0r0, (((uint8_t *)&F.l7) + 32));
                    gm_tspaqmk183cri t54;
                    GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
                    GM_ST(uint8_t, (uint8_t *)&t54 + 2, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)0ULL));
                    gm_f_dv_leave_1818jld((void *)&gm_l12, (void *)NULL, cx, NULL, t51, &t53, t52, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t55 = gm_l0;
                    void * t56 = (void *)(((uint8_t *)t55) + 56);
                    gm_tq5ukvv3h57pl t57;
                    gm_f_pop_fkltajb((void *)&t57, t56);
                }
                {
                    gm_tqirj3ij6h0r0 t58 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l4));
                    gm_tqirj3ij6h0r0 t59 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l10));
                    gm_f_dv_join_k22s4ur((void *)&gm_l13, (void *)NULL, cx, NULL, &t58, &t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t60 = gm_l0;
                    uint8_t t61 = gm_f_dv_same_m9o7lnn(t60, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l13)), &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l4)));
                    if (t61) {
                        {
                            {
                                uint8_t t62 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                                if (!t62) {
                                    goto gm_lb7;
                                }
                                void * t63 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                gm_l14 = t63;
                                void * t64 = gm_l14;
                                gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 88));
                                gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                                gm_b0_1 t67 = gm_f_extend_m02qla0((void *)NULL, cx, NULL, t64, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            gm_tqirj3ij6h0r0 t68 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l12));
                            gm_tqirj3ij6h0r0 t69 = GM_LD(gm_tqirj3ij6h0r0, (((uint8_t *)&F.l9) + 56));
                            gm_f_dv_join_k22s4ur((void *)&(*(gm_tqirj3ij6h0r0 *)gm_out), (void *)NULL, cx, NULL, &t68, &t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                    }
                }
                void * t70 = gm_l0;
                void * t71 = (void *)(((uint8_t *)t70) + 136);
                uint64_t t72 = gm_l5;
                gm_f_truncate_hb2ll8a(t71, t72);
                {
                    memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l13), 32);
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
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_must_5r0vlrh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_dv_must_5r0vlrh F;
    gm_b16_8 gm_l0; /* leaves */
    gm_b16_8 gm_l1; /* acc */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tkaapcii86udk gm_l4; /* x */
    GM_STACK_CHECK(&F, 362u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_srcu88u81mgf56v, 502, 12);
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 24) + 8));
    gm_l1 = t13;
    void * t14 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t16 = (uintptr_t)((uint64_t)1ULL);
    uint64_t t17 = (uintptr_t)t15;
    if (t16 > t17 || t17 > (uintptr_t)t15) gm_trap_slice(t16, t17, t15, gm_srcu88u81mgf56v, 503, 14);
    uint64_t t18 = ((uintptr_t)t15) - (uintptr_t)((uint64_t)1ULL);
    gm_b16_8 t19;
    GM_ST(void *, (uint8_t *)&t19, (void *)(((uint8_t *)t14 + (uintptr_t)((uint64_t)1ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(t18));
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t23) + (uintptr_t)t25 * 24), 24);
                        gm_b16_8 t26 = gm_l1;
                        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                        gm_b16_8 t28 = gm_f_dv_inter_30896h5((void *)NULL, cx, NULL, t26, t27);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l1 = t28;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 503, 5);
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
    gm_b16_8 t33 = gm_l1;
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
extern __attribute__((aligned(4))) uint8_t gm_f_dv_named_fpdegd8(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_dv_names_local_c73alim(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_names_local_c73alim F;
    void * gm_l0; /* e */
    void * gm_l1; /* x */
    void * gm_l2; /* y */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    uint8_t gm_l4;
    void * t10 = gm_l0;
    void * t11 = gm_f_dv_bare_5ldso5e(t10);
    gm_l1 = t11;
    {
        {
            void * t12 = gm_l1;
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)22ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l2 = t15;
            void * t16 = gm_l2;
            void * t17 = gm_f_dv_bare_5ldso5e(t16);
            {
                {
                    uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)14ULL));
                    if (!t19) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 922, 40);
            }
gm_lb3:;
            uint8_t t20 = gm_l3;
            F.ret = t20;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l1;
    {
        {
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)14ULL));
            if (!t23) {
                goto gm_lb7;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb7:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 923, 12);
    }
gm_lb6:;
    uint8_t t24 = gm_l4;
    F.ret = t24;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_dv_one_pe4rln6(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) uint64_t gm_f_dv_own_d8ld1g0(uint32_t a0);
inline __attribute__((aligned(4))) uint64_t gm_f_dv_owned_at_gjbdejg(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_dv_owned_at_gjbdejg F;
    void * gm_l0; /* w */
    uint64_t gm_l1; /* root */
    gm_b16_8 gm_l2; /* path */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    gm_tf1bjg81u0glv gm_l6; /* k */
    GM_STACK_CHECK(&F, 435u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_td38of7a349nj gm_l7;
    void * t9 = gm_l0;
    gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)t9) + 312));
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
    gm_l3 = t11;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l4;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t15 = gm_l4;
                    void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t18 = gm_l4;
                    gm_tf1bjg81u0glv t19 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)t16) + (uintptr_t)t18 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l7 + 0), t15);
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l7 + 8), t19);
                }
                {
                    {
                        uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        gm_l5 = t20;
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l7) + 8), 24);
                        {
                            {
                                uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                                uint64_t t22 = gm_l1;
                                uint8_t t23 = ((t21 == t22));
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
                                gm_b16_8 t25 = gm_l2;
                                uint8_t t26 = (gm_eq454mmfkqbo(((uint8_t *)&t24), ((uint8_t *)&t25)));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                uint64_t t27 = gm_l5;
                                uint64_t t28 = gm_f_dv_owned_id_kat185r(t27);
                                F.ret = t28;
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 100, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l4;
            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
            uint64_t t32 = r30;
            gm_l4 = t32;
        }
    }
gm_lb1:;
    void * t33 = gm_l0;
    void * t34 = (void *)(((uint8_t *)t33) + 312);
    uint64_t t35 = gm_l1;
    gm_b16_8 t36 = gm_l2;
    gm_tf1bjg81u0glv t37;
    GM_ST(uint64_t, ((uint8_t *)&t37 + 0), t35);
    GM_ST(gm_b16_8, ((uint8_t *)&t37 + 8), t36);
    gm_b0_1 t38 = gm_f_push_828477r((void *)NULL, cx, NULL, t34, &t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t39 = gm_l0;
    uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t39) + 312) + 8));
    uint64_t r41; bool o42 = __builtin_sub_overflow(t40, ((uint64_t)1ULL), &r41);
    if (o42) gm_trap("integer overflow in `-`", gm_srcu88u81mgf56v, 104, 24);
    uint64_t t43 = r41;
    uint64_t t44 = gm_f_dv_owned_id_kat185r(t43);
    F.ret = t44;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_dv_owned_below_c6hkk3m(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) uint64_t gm_f_dv_owned_id_kat185r(uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_owned_under_b0d8s2n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_dv_owned_under_b0d8s2n F;
    void * gm_l0; /* w */
    uint64_t gm_l1; /* root */
    gm_b16_8 gm_l2; /* path */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_tf1bjg81u0glv gm_l7; /* k */
    GM_STACK_CHECK(&F, 435u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_td38of7a349nj gm_l8;
    gm_trqfvmjtt4sij t9;
    gm_f_list_kl0t9m0((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t9;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 312));
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
    gm_l4 = t12;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l5;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t16 = gm_l5;
                    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t19 = gm_l5;
                    gm_tf1bjg81u0glv t20 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)t17) + (uintptr_t)t19 * 24));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l8 + 0), t16);
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l8 + 8), t20);
                }
                {
                    {
                        uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                        gm_l6 = t21;
                        memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l8) + 8), 24);
                        {
                            {
                                uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                                uint64_t t23 = gm_l1;
                                uint8_t t24 = ((t22 == t23));
                                if (!t24) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                                gm_b16_8 t26 = gm_l2;
                                uint8_t t27 = gm_f_starts_with_hanv2vc(t25, t26);
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                void * t28 = (void *)((uint8_t *)&F.l3);
                                uint64_t t29 = gm_l6;
                                uint64_t t30 = gm_f_dv_owned_id_kat185r(t29);
                                gm_b0_1 t31 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t28, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 110, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t32 = gm_l5;
            uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
            uint64_t t35 = r33;
            gm_l5 = t35;
        }
    }
gm_lb1:;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
    F.ret = t37;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_dv_param_k55mc8m(uint32_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_param_name_71qd3qp(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_param_name_71qd3qp F;
    void * gm_l0; /* sig */
    uint64_t gm_l1; /* arg */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 229u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    gm_l2 = ((uint64_t)0ULL);
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 40));
    gm_l3 = t11;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l4;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t17 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t15) + (uintptr_t)t17 * 56), 56);
                        {
                            {
                                uint8_t t18 = (uint8_t)(((((uint8_t *)&F.l5) + 40))[4] != 0);
                                if (t18) {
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
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1233, 12);
                        }
gm_lb6:;
                        uint8_t t19 = gm_l6;
                        if (t19) {
                            goto gm_lb3;
                        }
                        uint64_t t20 = gm_l2;
                        uint64_t t21 = gm_l1;
                        uint8_t t22 = ((t20 == t21));
                        if (t22) {
                            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                            F.ret = t23;
                            goto gm_fret;
                        }
                        uint64_t t24 = gm_l2;
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcu88u81mgf56v, 1235, 9);
                        uint64_t t27 = r25;
                        gm_l2 = t27;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1232, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l4;
            uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
            uint64_t t31 = r29;
            gm_l4 = t31;
        }
    }
gm_lb1:;
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sfqk3rro4g7t0));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
    F.ret = t32;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_dv_place_uhntgn1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_dv_points_into_3b4li4a(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_points_into_3b4li4a F;
    void * gm_l0; /* w */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    gm_t88rcucg1b7uk gm_l3; /* inner */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    GM_STACK_CHECK(&F, 154u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l5;
    gm_t53at80pfdus3 gm_l6;
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    void * t12 = (void *)(((uint8_t *)t11) + 8);
    gm_t88rcucg1b7uk t13 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l6, t12, GM_CONV(gm_csguankko4lmhd, t13));
    {
        {
            {
                {
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)8ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t16;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)9ULL));
                    if (!t18) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t19;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)10ULL));
                    if (!t21) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l6) + 8) + 4));
                    gm_l2 = t22;
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t23 = gm_l0;
            void * t24 = GM_LD(void *, ((uint8_t *)t23));
            gm_t88rcucg1b7uk t25 = gm_l2;
            uint8_t t26 = gm_f_holds_pointer_1dahvp2(t24, GM_CONV(gm_csguankko4lmhd, t25));
            uint8_t t27 = (uint8_t)!t26;
            F.ret = t27;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)7ULL));
            if (!t29) {
                goto gm_lb7;
            }
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb7:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 1259, 5);
    }
gm_lb1:;
    uint8_t t30 = gm_l5;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_dv_ptrish_e8g348i(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_ptrish_e8g348i F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    GM_STACK_CHECK(&F, 123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_t53at80pfdus3 gm_l4;
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 8);
    gm_t88rcucg1b7uk t13 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l4, t12, GM_CONV(gm_csguankko4lmhd, t13));
    {
        {
            {
                {
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)8ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)9ULL));
                    if (!t17) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)10ULL));
                    if (!t19) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)7ULL));
                    if (!t21) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                goto gm_lb2;
            }
gm_lb3:;
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)13ULL));
            if (!t23) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t24;
            void * t25 = gm_l0;
            gm_t88rcucg1b7uk t26 = gm_l2;
            uint8_t t27 = gm_f_dv_ptrish_e8g348i(t25, GM_CONV(gm_csguankko4lmhd, t26));
            F.ret = t27;
            goto gm_fret;
        }
gm_lb8:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 297, 5);
    }
gm_lb1:;
    uint8_t t28 = gm_l3;
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_dv_read_jr5vj00(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_dv_read_jr5vj00 F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l1; /* st */
    uint32_t gm_l2; /* l */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l5; /* name */
    gm_t6j6smj7qoctu gm_l6; /* c */
    gm_t6j6smj7qoctu gm_l7; /* c */
    gm_b16_8 gm_l8; /* target */
    GM_STACK_CHECK(&F, 1307u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 24));
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 24) + 8));
        uint32_t t11 = gm_l2;
        if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcu88u81mgf56v, 629, 27);
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t9) + (uintptr_t)t11 * 1));
        uint8_t t13 = (uint8_t)!t12;
        gm_l9 = t13;
    }
    uint8_t t14 = gm_l9;
    if (t14) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t15 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)&gm_l1) + 8) + 8));
    uint32_t t17 = gm_l2;
    if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcu88u81mgf56v, 630, 10);
    memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 96), 96);
    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 16));
    uint8_t t19 = (uint8_t)!t18;
    if (t19) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 8));
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 24));
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 24) + 8));
    uint32_t t24 = gm_l2;
    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcu88u81mgf56v, 632, 13);
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t22) + (uintptr_t)t24 * 40));
    gm_l5 = t25;
    gm_b16_8 t26 = gm_l5;
    uint8_t t27 = gm_f_dv_named_fpdegd8(t26);
    uint8_t t28 = (uint8_t)!t27;
    if (t28) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t29 = gm_l0;
    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 352));
    if (t30) {
        {
            {
                uint8_t t31 = (uint8_t)((((((uint8_t *)&F.l4) + 24) + 24))[32] != 0);
                if (!t31) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&gm_l6), ((((uint8_t *)&F.l4) + 24) + 24), 32);
                }
                {
                    void * t32 = gm_l0;
                    void * t33 = (void *)(((uint8_t *)t32) + 416);
                    gm_tl874t2atnlh3 t34 = gm_l3;
                    gm_b16_8 t35 = gm_l5;
                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                    gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 16));
                    gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
                    uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 24) + 64));
                    gm_ttdo9s41hoeoa t40;
                    GM_ST(uint32_t, (uint8_t *)&t40 + 12, 0);
                    GM_ST(uint8_t, (uint8_t *)&t40 + 77, 0);
                    GM_ST(uint16_t, (uint8_t *)&t40 + 78, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t40 + 0), t34);
                    GM_ST(gm_b16_8, ((uint8_t *)&t40 + 16), t35);
                    GM_ST(gm_b16_8, ((uint8_t *)&t40 + 32), t36);
                    GM_ST(gm_b16_8, ((uint8_t *)&t40 + 48), t37);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t40 + 64), t38);
                    GM_ST(uint8_t, ((uint8_t *)&t40 + 76), t39);
                    gm_b0_1 t41 = gm_f_push_bi2v8bv((void *)NULL, cx, NULL, t33, &t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            uint8_t t42 = (uint8_t)((((((uint8_t *)&F.l4) + 24) + 24))[32] != 0);
            if (!t42) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&gm_l7), ((((uint8_t *)&F.l4) + 24) + 24), 32);
            }
            {
                void * t43 = gm_l0;
                gm_tl874t2atnlh3 t44 = gm_l3;
                gm_b16_8 t45 = gm_l5;
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_t6j6smj7qoctu t47;
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t45);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 16), t46);
                gm_b16_8 t48 = gm_f_format_rb3lu63((void *)NULL, cx, NULL, &t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
                gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 16));
                gm_t6j6smj7qoctu t53;
                GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t51);
                GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t52);
                gm_b16_8 t54 = gm_f_format_c79chbu((void *)NULL, cx, NULL, &t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                gm_b0_1 t56 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t43, t44, t49, t50, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 24) + 12));
    if (t57) {
        void * t58 = gm_l0;
        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t58) + 232));
        if (t59) {
            void * t60 = gm_l0;
            gm_tl874t2atnlh3 t61 = gm_l3;
            gm_b16_8 t62 = gm_l5;
            gm_tnpifv20irnph t63;
            GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t62);
            gm_b16_8 t64 = gm_f_format_91p2vd2((void *)NULL, cx, NULL, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
            gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
            void * t67 = gm_l0;
            gm_b16_8 t68 = gm_f_dv_kill_label_7vk6mov((void *)NULL, cx, NULL, t67, &(*(gm_tj0ci0orfvb0u *)(((uint8_t *)&F.l4) + 24)), ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t69 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t60, t61, t65, t66, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t70 = gm_l0;
            gm_tl874t2atnlh3 t71 = gm_l3;
            gm_b16_8 t72 = gm_l5;
            gm_tnpifv20irnph t73;
            GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t72);
            gm_b16_8 t74 = gm_f_format_mgucbq7((void *)NULL, cx, NULL, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
            gm_tl874t2atnlh3 t76 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
            void * t77 = gm_l0;
            gm_b16_8 t78 = gm_f_dv_kill_label_7vk6mov((void *)NULL, cx, NULL, t77, &(*(gm_tj0ci0orfvb0u *)(((uint8_t *)&F.l4) + 24)), ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t79 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t70, t71, t75, t76, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t80 = gm_l0;
    void * t81 = GM_LD(void *, (((uint8_t *)t80) + 8));
    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 24));
    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 24) + 8));
    uint32_t t84 = GM_LD(uint32_t, ((((uint8_t *)&F.l4) + 24) + 16));
    if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srcu88u81mgf56v, 650, 15);
    gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)t82) + (uintptr_t)t84 * 40));
    gm_l8 = t85;
    gm_b16_8 t86 = gm_l8;
    uint8_t t87 = gm_f_dv_named_fpdegd8(t86);
    uint8_t t88 = (uint8_t)!t87;
    if (t88) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t89 = gm_l8;
    gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)gm_cs1qbc2gaqs));
    uint8_t t91 = (gm_eq0iqiubfm7e(((uint8_t *)&t89), ((uint8_t *)&t90)));
    if (t91) {
        void * t92 = gm_l0;
        gm_tl874t2atnlh3 t93 = gm_l3;
        gm_b16_8 t94 = gm_l5;
        gm_tnpifv20irnph t95;
        GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t94);
        gm_b16_8 t96 = gm_f_format_baob0pv((void *)NULL, cx, NULL, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
        gm_tl874t2atnlh3 t98 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
        void * t99 = gm_l0;
        gm_b16_8 t100 = gm_f_dv_kill_label_7vk6mov((void *)NULL, cx, NULL, t99, &(*(gm_tj0ci0orfvb0u *)(((uint8_t *)&F.l4) + 24)), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t101 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t92, t93, t97, t98, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t102 = gm_l0;
        gm_tl874t2atnlh3 t103 = gm_l3;
        gm_b16_8 t104 = gm_l5;
        gm_b16_8 t105 = gm_l8;
        gm_t6j6smj7qoctu t106;
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t104);
        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 16), t105);
        gm_b16_8 t107 = gm_f_format_u46o56u((void *)NULL, cx, NULL, &t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
        gm_tl874t2atnlh3 t109 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 24));
        void * t110 = gm_l0;
        gm_b16_8 t111 = gm_f_dv_kill_label_7vk6mov((void *)NULL, cx, NULL, t110, &(*(gm_tj0ci0orfvb0u *)(((uint8_t *)&F.l4) + 24)), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t112 = gm_f_dv_report_1o1rklt((void *)NULL, cx, NULL, t102, t103, t108, t109, t111);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dv_report_1o1rklt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4) {
    struct gm_fr_dv_report_1o1rklt F;
    void * gm_l0; /* w */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    gm_tl874t2atnlh3 gm_l3; /* at */
    gm_b16_8 gm_l4; /* label */
    GM_STACK_CHECK(&F, 225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 136);
    gm_tl874t2atnlh3 t7 = gm_l1;
    gm_b16_8 t8 = gm_l2;
    gm_tl874t2atnlh3 t9 = gm_l3;
    gm_b16_8 t10 = gm_l4;
    gm_tllos8achgacq t11;
    GM_ST(uint32_t, (uint8_t *)&t11 + 12, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 44, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t11 + 0), t7);
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t8);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t11 + 32), t9);
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 48), t10);
    gm_b0_1 t12 = gm_f_push_980e68v((void *)NULL, cx, NULL, t6, &t11);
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
inline __attribute__((aligned(4))) uint8_t gm_f_dv_same_m9o7lnn(void * a0, const void * a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_same_m9o7lnn F;
    void * gm_l0; /* w */
    gm_tqirj3ij6h0r0 gm_l1; /* a */
    gm_tqirj3ij6h0r0 gm_l2; /* b */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 319u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)a2));
    uint8_t t9 = (!(t7 == t8));
    if (t9) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t11 = (uint8_t)!t10;
    if (t11) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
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
                        void * t17 = gm_l0;
                        void * t18 = GM_LD(void *, (((uint8_t *)t17) + 24));
                        uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 24) + 8));
                        uint64_t t20 = gm_l5;
                        if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srcu88u81mgf56v, 539, 16);
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        uint8_t t22 = (uint8_t)!t21;
                        if (t22) {
                            goto gm_lb3;
                        }
                        void * t23 = GM_LD(void *, (((uint8_t *)a1) + 8));
                        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                        uint64_t t25 = gm_l5;
                        uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t25 * 96) + 16));
                        void * t27 = GM_LD(void *, (((uint8_t *)a2) + 8));
                        uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
                        uint64_t t29 = gm_l5;
                        if ((uintptr_t)t29 >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)t29, t28, gm_srcu88u81mgf56v, 540, 35);
                        uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t27) + (uintptr_t)t29 * 96) + 16));
                        uint8_t t31 = (!(t26 == t30));
                        if (t31) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        void * t32 = GM_LD(void *, (((uint8_t *)a1) + 8));
                        uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                        uint64_t t34 = gm_l5;
                        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t32) + (uintptr_t)t34 * 96));
                        void * t36 = GM_LD(void *, (((uint8_t *)a2) + 8));
                        uint64_t t37 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
                        uint64_t t38 = gm_l5;
                        if ((uintptr_t)t38 >= (uintptr_t)(t37)) gm_trap_index((uintptr_t)t38, t37, gm_srcu88u81mgf56v, 541, 48);
                        gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t36) + (uintptr_t)t38 * 96));
                        uint8_t t40 = gm_f_dv_same_set_3d5edhg(t35, t39);
                        uint8_t t41 = (uint8_t)!t40;
                        if (t41) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 538, 5);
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
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_dv_same_m9o7lnn_c(void * a0, gm_tqirj3ij6h0r0 a1, gm_tqirj3ij6h0r0 a2) { return gm_f_dv_same_m9o7lnn(a0, &a1, &a2); }
inline __attribute__((aligned(4))) uint8_t gm_f_dv_same_set_3d5edhg(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_same_set_3d5edhg F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 190u);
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
                        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t14) + (uintptr_t)t16 * 8));
                        gm_l4 = t17;
                        uint64_t t18 = gm_l4;
                        gm_b16_8 t19 = gm_l1;
                        uint8_t t20 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t19) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t19))) + i * 8, ((uint8_t *)&t18))) { t20 = 1; break; }
                        uint8_t t21 = (uint8_t)(!t20);
                        if (t21) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 493, 5);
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
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_dv_scan_arg_1jof8hk(void * a0, void * a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_scan_arg_1jof8hk F;
    void * gm_l1; /* e */
    void * gm_l3; /* x */
    void * gm_l4; /* p */
    void * gm_l5; /* p */
    uint32_t gm_l6; /* l */
    gm_tao63pk3r18v5 gm_l7; /* sl */
    GM_STACK_CHECK(&F, 416u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_t9805qtonbsag gm_l8;
    uint8_t gm_l9;
    gm_t53at80pfdus3 gm_l10;
    uint8_t gm_l11;
    gm_t9805qtonbsag gm_l12;
    void * t20 = gm_l1;
    void * t21 = gm_f_dv_bare_5ldso5e(t20);
    gm_l3 = t21;
    void * t22 = gm_l3;
    {
        {
            {
                {
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)23ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    void * t25 = GM_LD(void *, ((((uint8_t *)t22) + 8) + 8));
                    gm_l4 = t25;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)24ULL));
                    if (!t27) {
                        goto gm_lb5;
                    }
                    void * t28 = GM_LD(void *, ((((uint8_t *)t22) + 8) + 8));
                    gm_l4 = t28;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            {
                {
                    void * t29 = F.l0;
                    void * t30 = gm_l4;
                    gm_t9805qtonbsag t31 = gm_f_root_local_jogho27(t29, t30);
                    gm_l8 = t31;
                    uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
                    if (!t32) {
                        goto gm_lb7;
                    }
                    uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                    gm_l6 = t33;
                    void * t34 = F.l2;
                    void * t35 = GM_LD(void *, ((uint8_t *)t34));
                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t34) + 8));
                    uint32_t t37 = gm_l6;
                    if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srcu88u81mgf56v, 400, 41);
                    GM_ST(uint8_t, (((uint8_t *)t35) + (uintptr_t)t37 * 1), ((uint8_t)0));
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            void * t38 = gm_l4;
            gm_closure t39 = ((gm_closure){(void *)gm_f_fn_i5atrhl, (void *)&F.h, cx});
            gm_f_for_each_child_fm49s73(t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)20ULL));
            if (!t41) {
                goto gm_lb8;
            }
            memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t22) + 8) + 8), 32);
            {
                {
                    void * t42 = F.l0;
                    void * t43 = (void *)(((uint8_t *)t42) + 8);
                    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
                    gm_f_kind_jcnt4hm((void *)&gm_l10, t43, GM_CONV(gm_csguankko4lmhd, t45));
                    {
                        {
                            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)11ULL));
                            if (!t47) {
                                goto gm_lb12;
                            }
                            gm_l9 = ((uint8_t)1);
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)20ULL));
                            if (!t49) {
                                goto gm_lb13;
                            }
                            gm_l9 = ((uint8_t)1);
                            goto gm_lb11;
                        }
gm_lb13:;
                        {
                            gm_l9 = ((uint8_t)0);
                            goto gm_lb11;
                        }
gm_lb14:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 403, 26);
                    }
gm_lb11:;
                    uint8_t t50 = gm_l9;
                    if (!t50) {
                        goto gm_lb10;
                    }
                    void * t51 = F.l0;
                    void * t52 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    gm_t9805qtonbsag t53 = gm_f_d_root_a9vujp4(t51, t52);
                    gm_l12 = t53;
                    {
                        {
                            uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                            if (t54) {
                                goto gm_lb16;
                            }
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb15;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 403, 84);
                    }
gm_lb15:;
                    uint8_t t55 = gm_l11;
                    if (!t55) {
                        goto gm_lb10;
                    }
                    void * t56 = gm_l3;
                    gm_closure t57 = ((gm_closure){(void *)gm_f_fn_79pdi7k, (void *)&F.h, cx});
                    gm_f_for_each_child_fm49s73(t56, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                void * t58 = F.l0;
                void * t59 = gm_l1;
                void * t60 = F.l2;
                gm_f_dv_scan_expr_bapnqta(t58, t59, t60);
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb8:;
        {
            void * t61 = F.l0;
            void * t62 = gm_l1;
            void * t63 = F.l2;
            gm_f_dv_scan_expr_bapnqta(t61, t62, t63);
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 398, 5);
    }
gm_lb1:;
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
__attribute__((aligned(4))) void gm_f_dv_scan_expr_bapnqta(void * a0, void * a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_scan_expr_bapnqta F;
    void * gm_l1; /* e */
    void * gm_l3; /* b */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_trcmmd12cefb1 gm_l6; /* x */
    void * gm_l7; /* p */
    void * gm_l8; /* p */
    uint32_t gm_l9; /* l */
    gm_tao63pk3r18v5 gm_l10; /* sl */
    uint32_t gm_l11; /* l */
    gm_b16_8 gm_l13; /* args */
    uint32_t gm_l14; /* c */
    gm_tf5srh4mp4b3i gm_l15; /* tied */
    uint32_t gm_l16; /* c */
    void * gm_l18; /* f */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    uint64_t gm_l22; /* t */
    GM_STACK_CHECK(&F, 954u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    uint8_t gm_l23;
    gm_t9805qtonbsag gm_l24;
    uint8_t gm_l25;
    gm_t53at80pfdus3 gm_l26;
    gm_t9805qtonbsag gm_l27;
    void * t40 = gm_l1;
    {
        {
            uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)45ULL));
            if (!t42) {
                goto gm_lb2;
            }
            void * t43 = GM_LD(void *, ((((uint8_t *)t40) + 8) + 8));
            gm_l3 = t43;
            void * t44 = gm_l3;
            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)t44));
            gm_l4 = t45;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t47 = gm_l5;
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t49 = (t47 < t48);
                    if (!t49) {
                        goto gm_lb3;
                    }
                    {
                        void * t50 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t52 = gm_l5;
                        {
                            {
                                memmove(((uint8_t *)&gm_l6), (((uint8_t *)t50) + (uintptr_t)t52 * 32), 32);
                                {
                                    {
                                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)5ULL));
                                        if (!t54) {
                                            goto gm_lb9;
                                        }
                                        gm_l23 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l23 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 354, 16);
                                }
gm_lb8:;
                                uint8_t t55 = gm_l23;
                                if (t55) {
                                    void * t56 = F.l2;
                                    GM_ST(uint8_t, (((uint8_t *)t56) + 34), ((uint8_t)1));
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 353, 22);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t57 = gm_l5;
                    uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                    uint64_t t60 = r58;
                    gm_l5 = t60;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)23ULL));
                    if (!t62) {
                        goto gm_lb13;
                    }
                    void * t63 = GM_LD(void *, ((((uint8_t *)t40) + 8) + 8));
                    gm_l7 = t63;
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)24ULL));
                    if (!t65) {
                        goto gm_lb14;
                    }
                    void * t66 = GM_LD(void *, ((((uint8_t *)t40) + 8) + 8));
                    gm_l7 = t66;
                    goto gm_lb12;
                }
gm_lb14:;
                goto gm_lb11;
            }
gm_lb12:;
            {
                {
                    void * t67 = F.l0;
                    void * t68 = gm_l7;
                    gm_t9805qtonbsag t69 = gm_f_root_local_jogho27(t67, t68);
                    gm_l24 = t69;
                    uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l24))[4] != 0);
                    if (!t70) {
                        goto gm_lb16;
                    }
                    uint32_t t71 = GM_LD(uint32_t, ((uint8_t *)&gm_l24));
                    gm_l9 = t71;
                    void * t72 = F.l2;
                    void * t73 = GM_LD(void *, ((uint8_t *)t72));
                    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)t72) + 8));
                    uint32_t t75 = gm_l9;
                    if ((uintptr_t)t75 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t75, t74, gm_srcu88u81mgf56v, 357, 13);
                    GM_ST(uint8_t, (((uint8_t *)t73) + (uintptr_t)t75 * 1), ((uint8_t)0));
                    void * t76 = F.l2;
                    void * t77 = GM_LD(void *, (((uint8_t *)t76) + 16));
                    uint64_t t78 = GM_LD(uint64_t, ((((uint8_t *)t76) + 16) + 8));
                    uint32_t t79 = gm_l9;
                    if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srcu88u81mgf56v, 358, 13);
                    GM_ST(uint8_t, (((uint8_t *)t77) + (uintptr_t)t79 * 1), ((uint8_t)1));
                    void * t80 = F.l2;
                    GM_ST(uint8_t, (((uint8_t *)t80) + 32), ((uint8_t)1));
                    goto gm_lb15;
                }
gm_lb16:;
            }
gm_lb15:;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)20ULL));
            if (!t82) {
                goto gm_lb17;
            }
            memmove(((uint8_t *)&gm_l10), ((((uint8_t *)t40) + 8) + 8), 32);
            {
                {
                    void * t83 = F.l0;
                    void * t84 = (void *)(((uint8_t *)t83) + 8);
                    void * t85 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t85));
                    gm_f_kind_jcnt4hm((void *)&gm_l26, t84, GM_CONV(gm_csguankko4lmhd, t86));
                    {
                        {
                            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)11ULL));
                            if (!t88) {
                                goto gm_lb21;
                            }
                            gm_l25 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)20ULL));
                            if (!t90) {
                                goto gm_lb22;
                            }
                            gm_l25 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb22:;
                        {
                            gm_l25 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb23:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 361, 26);
                    }
gm_lb20:;
                    uint8_t t91 = gm_l25;
                    if (!t91) {
                        goto gm_lb19;
                    }
                    void * t92 = F.l0;
                    void * t93 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    gm_t9805qtonbsag t94 = gm_f_d_root_a9vujp4(t92, t93);
                    gm_l27 = t94;
                    uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                    if (!t95) {
                        goto gm_lb19;
                    }
                    uint32_t t96 = GM_LD(uint32_t, ((uint8_t *)&gm_l27));
                    gm_l11 = t96;
                    void * t97 = F.l2;
                    void * t98 = GM_LD(void *, (((uint8_t *)t97) + 16));
                    uint64_t t99 = GM_LD(uint64_t, ((((uint8_t *)t97) + 16) + 8));
                    uint32_t t100 = gm_l11;
                    if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srcu88u81mgf56v, 362, 13);
                    GM_ST(uint8_t, (((uint8_t *)t98) + (uintptr_t)t100 * 1), ((uint8_t)1));
                    void * t101 = F.l2;
                    GM_ST(uint8_t, (((uint8_t *)t101) + 32), ((uint8_t)1));
                    goto gm_lb18;
                }
gm_lb19:;
            }
gm_lb18:;
            goto gm_lb1;
        }
gm_lb17:;
        {
            uint8_t t102 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
            uint8_t t103 = (uint8_t)(t102 == ((uint8_t)33ULL));
            if (!t103) {
                goto gm_lb24;
            }
            memmove(((uint8_t *)&F.l12), ((((uint8_t *)t40) + 8) + 8), 40);
            gm_b16_8 t104 = GM_LD(gm_b16_8, (((((uint8_t *)t40) + 8) + 8) + 40));
            gm_l13 = t104;
            {
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)0ULL));
                    if (!t106) {
                        goto gm_lb26;
                    }
                    uint32_t t107 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 8));
                    gm_l14 = t107;
                    void * t108 = F.l0;
                    uint32_t t109 = gm_l14;
                    uint8_t t110 = gm_f_dv_frees_pp4nfs6(t108, t109);
                    if (!t110) {
                        goto gm_lb26;
                    }
                    void * t111 = F.l2;
                    GM_ST(uint8_t, (((uint8_t *)t111) + 32), ((uint8_t)1));
                    goto gm_lb25;
                }
gm_lb26:;
                gm_tf5srh4mp4b3i t112;
                memset(&t112, 0, sizeof t112);
                gm_l15 = t112;
                {
                    {
                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)0ULL));
                        if (!t114) {
                            goto gm_lb28;
                        }
                        uint32_t t115 = GM_LD(uint32_t, (((uint8_t *)&F.l12) + 8));
                        gm_l16 = t115;
                        void * t116 = F.l0;
                        uint32_t t117 = gm_l16;
                        gm_f_dv_contract_unqgt56((void *)&F.l17, t116, t117);
                        uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 32));
                        uint8_t t119 = (!(t118 == ((uint64_t)0ULL)));
                        if (t119) {
                            void * t120 = F.l2;
                            GM_ST(uint8_t, (((uint8_t *)t120) + 33), ((uint8_t)1));
                        }
                        gm_tf5srh4mp4b3i t121 = GM_LD(gm_tf5srh4mp4b3i, ((uint8_t *)&F.l17));
                        gm_l15 = t121;
                        goto gm_lb27;
                    }
gm_lb28:;
                }
gm_lb27:;
                {
                    {
                        uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                        uint8_t t123 = (uint8_t)(t122 == ((uint8_t)2ULL));
                        if (!t123) {
                            goto gm_lb30;
                        }
                        void * t124 = GM_LD(void *, (((uint8_t *)&F.l12) + 8));
                        gm_l18 = t124;
                        void * t125 = F.l0;
                        void * t126 = gm_l18;
                        void * t127 = F.l2;
                        gm_f_dv_scan_expr_bapnqta(t125, t126, t127);
                        goto gm_lb29;
                    }
gm_lb30:;
                }
gm_lb29:;
                gm_l20 = ((uint64_t)0ULL);
                uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_l19 = t128;
                {
                    for (;;) {
                        uint64_t t130 = gm_l20;
                        uint64_t t131 = gm_l19;
                        uint8_t t132 = (t130 < t131);
                        if (!t132) {
                            goto gm_lb31;
                        }
                        {
                            {
                                {
                                    uint64_t t133 = gm_l20;
                                    gm_l21 = t133;
                                    {
                                        {
                                            uint8_t t134 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                            if (!t134) {
                                                goto gm_lb37;
                                            }
                                            uint64_t t135 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                            gm_l22 = t135;
                                            uint64_t t136 = gm_l22;
                                            uint64_t t137 = gm_l21;
                                            uint8_t t138 = ((t136 == t137));
                                            if (!t138) {
                                                goto gm_lb37;
                                            }
                                            void * t139 = F.l0;
                                            void * t140 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                            uint64_t t142 = gm_l21;
                                            void * t143 = (void *)(((uint8_t *)t140) + (uintptr_t)t142 * 88);
                                            void * t144 = F.l2;
                                            gm_f_dv_scan_expr_bapnqta(t139, t143, t144);
                                            goto gm_lb36;
                                        }
gm_lb37:;
                                        void * t145 = F.l0;
                                        void * t146 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                        uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                        uint64_t t148 = gm_l21;
                                        void * t149 = (void *)(((uint8_t *)t146) + (uintptr_t)t148 * 88);
                                        void * t150 = F.l2;
                                        gm_f_dv_scan_arg_1jof8hk(t145, t149, t150);
                                    }
gm_lb36:;
                                    goto gm_lb34;
                                }
gm_lb35:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 380, 17);
                            }
gm_lb34:;
                        }
gm_lb33:;
                        uint64_t t151 = gm_l20;
                        uint64_t r152; bool o153 = __builtin_add_overflow(t151, ((uint64_t)1ULL), &r152);
                        uint64_t t154 = r152;
                        gm_l20 = t154;
                    }
                }
gm_lb31:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb25:;
            goto gm_lb1;
        }
gm_lb24:;
        {
            goto gm_lb1;
        }
gm_lb38:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 352, 5);
    }
gm_lb1:;
    void * t155 = gm_l1;
    gm_closure t156 = ((gm_closure){(void *)gm_f_fn_5ltjs9t, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t155, t156);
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
__attribute__((aligned(4))) void gm_f_dv_scan_oh6757d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_dv_scan_oh6757d F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* upvar_writes */
    void * gm_l3; /* def */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    void * gm_l9; /* body */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint32_t gm_l16; /* l */
    GM_STACK_CHECK(&F, 918u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tv6kfc58ckdtk gm_l17;
    gm_tv6kfc58ckdtk gm_l18;
    uint8_t gm_l19;
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, (((uint8_t *)t23) + 384));
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 384) + 8));
    uint64_t t26 = gm_l1;
    if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcu88u81mgf56v, 318, 13);
    void * t27 = (void *)(((uint8_t *)t24) + (uintptr_t)t26 * 64);
    gm_l3 = t27;
    {
        void * t28 = gm_l3;
        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 24) + 8));
        gm_b16_8 t30 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t29, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kvf6k475sr8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t31 = gm_l3;
        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t31) + 24) + 8));
        gm_b16_8 t33 = gm_f_make_fill_6j075c3((void *)NULL, cx, NULL, t32, ((uint8_t)0), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k6tfgked4em)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tjj52lfbd8c7h t34;
        GM_ST(uint8_t, (uint8_t *)&t34 + 35, 0);
        GM_ST(uint32_t, (uint8_t *)&t34 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 32), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t34 + 33), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t34 + 34), ((uint8_t)0));
        F.l4 = t34;
    }
    void * t35 = gm_l3;
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 24));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
    gm_l5 = t37;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l6;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t41 = gm_l6;
                    void * t42 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t44 = gm_l6;
                    gm_tmb01slovb6mb t45 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t42) + (uintptr_t)t44 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l17 + 0), t41);
                    GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l17 + 8), t45);
                }
                {
                    {
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                        gm_l7 = t46;
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l17) + 8), 40);
                        void * t47 = GM_LD(void *, ((uint8_t *)&F.l4));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint64_t t49 = gm_l7;
                        if ((uintptr_t)t49 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t49, t48, gm_srcu88u81mgf56v, 320, 41);
                        void * t50 = gm_l0;
                        gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                        uint8_t t52 = gm_f_dv_ptrish_e8g348i(t50, GM_CONV(gm_csguankko4lmhd, t51));
                        GM_ST(uint8_t, (((uint8_t *)t47) + (uintptr_t)t49 * 1), t52);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 320, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l6;
            uint64_t r54; bool o55 = __builtin_add_overflow(t53, ((uint64_t)1ULL), &r54);
            uint64_t t56 = r54;
            gm_l6 = t56;
        }
    }
gm_lb1:;
    {
        {
            void * t57 = gm_l3;
            uint8_t t58 = (uint8_t)(GM_LD(void *, (((uint8_t *)t57) + 40)) != 0);
            if (!t58) {
                goto gm_lb7;
            }
            void * t59 = GM_LD(void *, (((uint8_t *)t57) + 40));
            gm_l9 = t59;
            void * t60 = gm_l0;
            void * t61 = gm_l9;
            void * t62 = (void *)((uint8_t *)&F.l4);
            gm_f_dv_scan_expr_bapnqta(t60, t61, t62);
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        {
            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            if (!t63) {
                goto gm_lb9;
            }
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 32));
            uint8_t t65 = (uint8_t)!t64;
            if (!t65) {
                goto gm_lb9;
            }
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 34));
            if (t66) {
                GM_ST(uint8_t, (((uint8_t *)&F.l4) + 32), ((uint8_t)1));
            }
            void * t67 = gm_l3;
            gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)t67) + 24));
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_l10 = t69;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t70 = gm_l11;
                    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t72 = (t70 < t71);
                    if (!t72) {
                        goto gm_lb10;
                    }
                    {
                        {
                            uint64_t t73 = gm_l11;
                            void * t74 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t76 = gm_l11;
                            gm_tmb01slovb6mb t77 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t74) + (uintptr_t)t76 * 40));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l18 + 0), t73);
                            GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l18 + 8), t77);
                        }
                        {
                            {
                                uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                                gm_l12 = t78;
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l18) + 8), 40);
                                {
                                    {
                                        void * t79 = GM_LD(void *, ((uint8_t *)&F.l4));
                                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                        uint64_t t81 = gm_l12;
                                        if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srcu88u81mgf56v, 328, 16);
                                        uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)t81 * 1));
                                        if (!t82) {
                                            goto gm_lb16;
                                        }
                                        gm_t9qkh0rsooc8d t83 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l13) + 36));
                                        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&t83) + 0));
                                        uint8_t t85 = (uint8_t)(!(t84 == ((uint8_t)1ULL)));
                                        gm_t9qkh0rsooc8d t86;
                                        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
                                        if (t85) {
                                            gm_l19 = ((uint8_t)1);
                                        } else {
                                            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 20));
                                            gm_l19 = t87;
                                        }
                                        uint8_t t88 = gm_l19;
                                        if (!t88) {
                                            goto gm_lb16;
                                        }
                                        GM_ST(uint8_t, (((uint8_t *)&F.l4) + 32), ((uint8_t)1));
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 327, 9);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t89 = gm_l11;
                    uint64_t r90; bool o91 = __builtin_add_overflow(t89, ((uint64_t)1ULL), &r90);
                    uint64_t t92 = r90;
                    gm_l11 = t92;
                }
            }
gm_lb10:;
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    gm_b16_8 t93 = gm_l2;
    gm_l14 = t93;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t94 = gm_l15;
            uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t96 = (t94 < t95);
            if (!t96) {
                goto gm_lb17;
            }
            {
                void * t97 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint64_t t99 = gm_l15;
                {
                    {
                        uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)t97) + (uintptr_t)t99 * 4));
                        gm_l16 = t100;
                        uint32_t t101 = gm_l16;
                        uint64_t t102 = (uint64_t)t101;
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint8_t t104 = (t102 < t103);
                        if (t104) {
                            void * t105 = GM_LD(void *, ((uint8_t *)&F.l4));
                            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint32_t t107 = gm_l16;
                            if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_srcu88u81mgf56v, 334, 41);
                            GM_ST(uint8_t, (((uint8_t *)t105) + (uintptr_t)t107 * 1), ((uint8_t)0));
                        }
                        goto gm_lb20;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 333, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t108 = gm_l15;
            uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)1ULL), &r109);
            uint64_t t111 = r109;
            gm_l15 = t111;
        }
    }
gm_lb17:;
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_dv_scope_of_ie7t5o5(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_scope_of_ie7t5o5 F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* l */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 56) + 8));
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l3;
                        gm_l4 = t12;
                        uint32_t t13 = gm_l1;
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, (((uint8_t *)t14) + 56));
                        uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 56) + 8));
                        uint64_t t17 = gm_l4;
                        if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcu88u81mgf56v, 662, 17);
                        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t15) + (uintptr_t)t17 * 80));
                        uint8_t t19 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t18) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t18))) + i * 4, ((uint8_t *)&t13))) { t19 = 1; break; }
                        uint8_t t20 = (uint8_t)(t19);
                        if (t20) {
                            uint64_t t21 = gm_l4;
                            gm_tf5srh4mp4b3i t22;
                            GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t22), t21);
                            ((uint8_t *)&t22)[8] = 1;
                            F.ret = t22;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 661, 5);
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
    gm_tf5srh4mp4b3i t27;
    memset(&t27, 0, sizeof t27);
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_dv_subset_b73dr8c(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_subset_b73dr8c F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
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
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t11) + (uintptr_t)t13 * 8));
                        gm_l4 = t14;
                        uint64_t t15 = gm_l4;
                        gm_b16_8 t16 = gm_l1;
                        uint8_t t17 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t16) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t16))) + i * 8, ((uint8_t *)&t15))) { t17 = 1; break; }
                        uint8_t t18 = (uint8_t)(!t17);
                        if (t18) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 474, 5);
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
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_dv_template_7a1e1ms(void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint64_t gm_f_dv_token_tp78otl(uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_union_h8e7je5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_dv_union_h8e7je5 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* x */
    GM_STACK_CHECK(&F, 365u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_b16_8 t9 = gm_l1;
        F.ret = t9;
        goto gm_fret;
    }
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        gm_b16_8 t12 = gm_l0;
        F.ret = t12;
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t13;
    gm_f_list_kl0t9m0((void *)&t13, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t13;
    void * t14 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t15 = gm_l0;
    gm_b0_1 t16 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l1;
    gm_l3 = t17;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l4;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t23 = gm_l4;
                {
                    {
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t21) + (uintptr_t)t23 * 8));
                        gm_l5 = t24;
                        uint64_t t25 = gm_l5;
                        gm_b16_8 t26 = gm_l0;
                        uint8_t t27 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t26) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t26))) + i * 8, ((uint8_t *)&t25))) { t27 = 1; break; }
                        uint8_t t28 = (uint8_t)(!t27);
                        if (t28) {
                            void * t29 = (void *)((uint8_t *)&F.l2);
                            uint64_t t30 = gm_l5;
                            gm_b0_1 t31 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t29, t30);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 485, 5);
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
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
    F.ret = t37;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_dv_upvar_assigns_s2aqro2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_dv_upvar_assigns_s2aqro2 F;
    void * gm_l2; /* e */
    gm_closure gm_l5; /* stmts */
    void * gm_l6; /* p */
    void * gm_l7; /* p */
    void * gm_l8; /* b */
    GM_STACK_CHECK(&F, 368u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_closure t10 = ((gm_closure){(void *)gm_f_mark_rhi4b3r, (void *)&F.h, cx});
    F.l4 = t10;
    gm_closure t11 = ((gm_closure){(void *)gm_f_stmts_4h5i87r, (void *)&F.h, cx});
    gm_l5 = t11;
    void * t12 = gm_l2;
    {
        {
            {
                {
                    uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)23ULL));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
                    gm_l6 = t15;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)24ULL));
                    if (!t17) {
                        goto gm_lb5;
                    }
                    void * t18 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
                    gm_l6 = t18;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_closure t19 = F.l4;
            void * t20 = gm_l6;
            gm_closure t21 = t19;
            gm_node *ccx22 = t21.cx;
            void * t23 = t21.code;
            gm_b0_1 t24;
            if (GM_PTR_TAGGED(t23)) {
                ((void (*)(void *))GM_PTR_UNTAG(t23))(t20);
            } else {
                t24 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t23)(t21.env, ccx22, NULL, t20);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)45ULL));
            if (!t26) {
                goto gm_lb6;
            }
            void * t27 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l8 = t27;
            gm_closure t28 = gm_l5;
            void * t29 = gm_l8;
            gm_closure t30 = t28;
            gm_node *ccx31 = t30.cx;
            void * t32 = t30.code;
            gm_b0_1 t33;
            if (GM_PTR_TAGGED(t32)) {
                ((void (*)(void *))GM_PTR_UNTAG(t32))(t29);
            } else {
                t33 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t32)(t30.env, ccx31, NULL, t29);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)47ULL));
            if (!t35) {
                goto gm_lb7;
            }
            memmove(((uint8_t *)&F.l9), ((((uint8_t *)t12) + 8) + 8), 40);
            gm_closure t36 = gm_l5;
            void * t37 = GM_LD(void *, (((uint8_t *)&F.l9) + 24));
            gm_closure t38 = t36;
            gm_node *ccx39 = t38.cx;
            void * t40 = t38.code;
            gm_b0_1 t41;
            if (GM_PTR_TAGGED(t40)) {
                ((void (*)(void *))GM_PTR_UNTAG(t40))(t37);
            } else {
                t41 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t40)(t38.env, ccx39, NULL, t37);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 429, 5);
    }
gm_lb1:;
    void * t42 = gm_l2;
    gm_closure t43 = ((gm_closure){(void *)gm_f_fn_5o9j3vf, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t42, t43);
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
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_dv_upvar_root_3srnicj(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dv_upvar_root_3srnicj F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    uint32_t gm_l2; /* levels */
    uint32_t gm_l3; /* l */
    void * gm_l4; /* base */
    void * gm_l5; /* base */
    GM_STACK_CHECK(&F, 286u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    gm_t53at80pfdus3 gm_l7;
    void * t10 = gm_l1;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)15ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, ((((uint8_t *)t10) + 8) + 8));
            gm_l2 = t13;
            uint32_t t14 = GM_LD(uint32_t, (((((uint8_t *)t10) + 8) + 8) + 4));
            gm_l3 = t14;
            uint32_t t15 = gm_l2;
            uint32_t t16 = gm_l3;
            gm_tcc1rq4n1avb2 t17;
            GM_ST(uint32_t, ((uint8_t *)&t17 + 0), t15);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 4), t16);
            gm_t736djc66po0l t18;
            GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t18), t17);
            ((uint8_t *)&t18)[8] = 1;
            F.ret = t18;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)18ULL));
            if (!t20) {
                goto gm_lb3;
            }
            void * t21 = GM_LD(void *, ((((uint8_t *)t10) + 8) + 8));
            gm_l4 = t21;
            void * t22 = gm_l0;
            void * t23 = gm_l4;
            gm_t736djc66po0l t24 = gm_f_dv_upvar_root_3srnicj(t22, t23);
            F.ret = t24;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)19ULL));
            if (!t26) {
                goto gm_lb4;
            }
            void * t27 = GM_LD(void *, ((((uint8_t *)t10) + 8) + 8));
            gm_l5 = t27;
            void * t28 = gm_l0;
            void * t29 = (void *)(((uint8_t *)t28) + 8);
            void * t30 = gm_l5;
            gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t30));
            gm_f_kind_jcnt4hm((void *)&gm_l7, t29, GM_CONV(gm_csguankko4lmhd, t31));
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)11ULL));
                    if (!t33) {
                        goto gm_lb6;
                    }
                    gm_l6 = ((uint8_t)1);
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 443, 34);
            }
gm_lb5:;
            uint8_t t34 = gm_l6;
            if (t34) {
                void * t35 = gm_l0;
                void * t36 = gm_l5;
                gm_t736djc66po0l t37 = gm_f_dv_upvar_root_3srnicj(t35, t36);
                F.ret = t37;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 440, 5);
    }
gm_lb1:;
    gm_t736djc66po0l t38;
    memset(&t38, 0, sizeof t38);
    F.ret = t38;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dv_upvar_writes_2783q4v(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_dv_upvar_writes_2783q4v F;
    void * gm_l0; /* s */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* j */
    void * gm_l7; /* b */
    GM_STACK_CHECK(&F, 414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    gm_trqfvmjtt4sij t15;
    gm_f_list_urufktd((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t15;
    gm_l3 = ((uint64_t)0ULL);
    void * t16 = gm_l0;
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t16) + 384) + 8));
    gm_l2 = t17;
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = gm_l2;
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t21 = (void *)((uint8_t *)&F.l1);
                        gm_trqfvmjtt4sij t22;
                        gm_f_list_go2qg0b((void *)&t22, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t23 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t21, &t22);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 342, 5);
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
    gm_l5 = ((uint64_t)0ULL);
    void * t28 = gm_l0;
    uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t28) + 384) + 8));
    gm_l4 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l5;
            uint64_t t31 = gm_l4;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l5;
                        gm_l6 = t33;
                        void * t34 = gm_l0;
                        void * t35 = GM_LD(void *, (((uint8_t *)t34) + 384));
                        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 384) + 8));
                        uint64_t t37 = gm_l6;
                        if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srcu88u81mgf56v, 344, 12);
                        {
                            {
                                uint8_t t38 = (uint8_t)((((((uint8_t *)t35) + (uintptr_t)t37 * 64) + 48))[4] != 0);
                                if (t38) {
                                    goto gm_lb12;
                                }
                                gm_l8 = ((uint8_t)1);
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                gm_l8 = ((uint8_t)0);
                                goto gm_lb11;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 344, 12);
                        }
gm_lb11:;
                        uint8_t t39 = gm_l8;
                        if (t39) {
                            goto gm_lb8;
                        }
                        void * t40 = gm_l0;
                        void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
                        uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 384) + 8));
                        uint64_t t43 = gm_l6;
                        if ((uintptr_t)t43 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t43, t42, gm_srcu88u81mgf56v, 345, 14);
                        uint8_t t44 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t41) + (uintptr_t)t43 * 64) + 40)) != 0);
                        if (t44) {
                            void * t45 = GM_LD(void *, ((((uint8_t *)t41) + (uintptr_t)t43 * 64) + 40));
                            gm_l7 = t45;
                        } else {
                            goto gm_lb8;
                        }
                        void * t46 = gm_l0;
                        uint64_t t47 = gm_l6;
                        void * t48 = gm_l7;
                        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                        gm_b0_1 t50 = gm_f_dv_upvar_assigns_s2aqro2((void *)NULL, cx, NULL, t46, t47, t48, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 343, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t51 = gm_l5;
            uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
            uint64_t t54 = r52;
            gm_l5 = t54;
        }
    }
gm_lb6:;
    gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t55;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_dv_value_l5vht6r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_dv_walk_body_54ku5mu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, uint8_t a3, gm_b16_8 a4) {
    struct gm_fr_dv_walk_body_54ku5mu F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint8_t gm_l3; /* may */
    gm_b16_8 gm_l4; /* sums */
    void * gm_l5; /* def */
    void * gm_l7; /* body */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint32_t gm_l13; /* p */
    void * gm_l14; /* b */
    gm_tqirj3ij6h0r0 gm_l16; /* st */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* p */
    GM_STACK_CHECK(&F, 2239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l20;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 384) + 8));
    uint64_t t25 = gm_l1;
    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcu88u81mgf56v, 269, 13);
    void * t26 = (void *)(((uint8_t *)t23) + (uintptr_t)t25 * 64);
    gm_l5 = t26;
    {
        void * t27 = gm_l0;
        void * t28 = gm_l5;
        uint64_t t29 = gm_l1;
        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
        gm_trqfvmjtt4sij t32;
        gm_f_list_gl18gl1((void *)&t32, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t33;
        gm_f_list_mjdikm0((void *)&t33, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t34;
        gm_f_list_qro7sdc((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t35;
        gm_f_list_iksr98r((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t36 = gm_f_empty_slice_7kgdlk1();
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
        uint8_t t38 = gm_l3;
        gm_tqirj3ij6h0r0 t39;
        GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t39 + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&t39 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t39 + 28, 0);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0));
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 8), t37);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 24), t38);
        gm_trqfvmjtt4sij t40;
        gm_f_list_ecrdldp((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t41;
        gm_f_list_1cqolga((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t42 = gm_l3;
        gm_b16_8 t43 = gm_l4;
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)gm_cokm16n19qb));
        gm_tf5srh4mp4b3i t45;
        memset(&t45, 0, sizeof t45);
        gm_tg7vhj0u1ia0c t46;
        GM_ST(uint8_t, (uint8_t *)&t46 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t46 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t46 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t44);
        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t46 + 16), t45);
        GM_ST(uint8_t, ((uint8_t *)&t46 + 32), ((uint8_t)0));
        gm_trqfvmjtt4sij t47;
        gm_f_list_1g0dcao((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl2f45q9s1ud9 t48;
        GM_ST(uint8_t, (uint8_t *)&t48 + 217, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 218, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 220, 0);
        GM_ST(uint8_t, (uint8_t *)&t48 + 233, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 234, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 236, 0);
        GM_ST(uint8_t, (uint8_t *)&t48 + 353, 0);
        GM_ST(uint16_t, (uint8_t *)&t48 + 354, 0);
        GM_ST(uint32_t, (uint8_t *)&t48 + 356, 0);
        GM_ST(void *, ((uint8_t *)&t48 + 0), t27);
        GM_ST(void *, ((uint8_t *)&t48 + 8), t28);
        GM_ST(uint64_t, ((uint8_t *)&t48 + 16), t29);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 24), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 40), t31);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t48 + 56), t32);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t48 + 96), t33);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t48 + 136), t34);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t48 + 176), t35);
        GM_ST(uint8_t, ((uint8_t *)&t48 + 216), ((uint8_t)0));
        GM_ST(void *, ((uint8_t *)&t48 + 224), ((void *)0));
        GM_ST(uint8_t, ((uint8_t *)&t48 + 232), ((uint8_t)0));
        GM_ST(gm_tqirj3ij6h0r0, ((uint8_t *)&t48 + 240), t39);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t48 + 272), t40);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t48 + 312), t41);
        GM_ST(uint8_t, ((uint8_t *)&t48 + 352), t42);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 360), t43);
        GM_ST(gm_tg7vhj0u1ia0c, ((uint8_t *)&t48 + 376), t46);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t48 + 416), t47);
        F.l6 = t48;
    }
    void * t49 = gm_l5;
    uint8_t t50 = (uint8_t)(GM_LD(void *, (((uint8_t *)t49) + 40)) != 0);
    if (t50) {
        void * t51 = GM_LD(void *, (((uint8_t *)t49) + 40));
        gm_l7 = t51;
    } else {
        memmove(gm_out, ((uint8_t *)&F.l6), 456);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t52;
        gm_f_list_q9mqhsa((void *)&t52, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t52;
    }
    void * t53 = gm_l5;
    gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)t53) + 24));
    gm_l9 = t54;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t55 = gm_l10;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb1;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t60 = gm_l10;
                {
                    {
                        {
                            void * t61 = (void *)((uint8_t *)&F.l8);
                            gm_b16_8 t62 = gm_f_empty_slice_84b0b46();
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                            gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_ttu09lij36f8c t65;
                            memset(&t65, 0, sizeof t65);
                            gm_tj0ci0orfvb0u t66;
                            GM_ST(uint8_t, (uint8_t *)&t66 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t66 + 14, 0);
                            GM_ST(uint32_t, (uint8_t *)&t66 + 20, 0);
                            GM_ST(uint8_t, (uint8_t *)&t66 + 65, 0);
                            GM_ST(uint16_t, (uint8_t *)&t66 + 66, 0);
                            GM_ST(uint32_t, (uint8_t *)&t66 + 68, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 0), t64);
                            GM_ST(uint8_t, ((uint8_t *)&t66 + 12), ((uint8_t)0));
                            GM_ST(uint32_t, ((uint8_t *)&t66 + 16), ((uint32_t)0ULL));
                            GM_ST(gm_ttu09lij36f8c, ((uint8_t *)&t66 + 24), t65);
                            GM_ST(uint8_t, ((uint8_t *)&t66 + 64), ((uint8_t)0));
                            gm_t1gm0d09su5rk t67;
                            GM_ST(uint8_t, (uint8_t *)&t67 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t67 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t67 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t63);
                            GM_ST(uint8_t, ((uint8_t *)&t67 + 16), ((uint8_t)0));
                            GM_ST(gm_tj0ci0orfvb0u, ((uint8_t *)&t67 + 24), t66);
                            gm_b0_1 t68 = gm_f_push_gvs1cja((void *)NULL, cx, NULL, t61, &t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 273, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l10;
            uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
            uint64_t t72 = r70;
            gm_l10 = t72;
        }
    }
gm_lb1:;
    void * t73 = gm_l5;
    gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)t73) + 8));
    gm_l11 = t74;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t75 = gm_l12;
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t77 = (t75 < t76);
            if (!t77) {
                goto gm_lb6;
            }
            {
                void * t78 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t80 = gm_l12;
                {
                    {
                        uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)t78) + (uintptr_t)t80 * 4));
                        gm_l13 = t81;
                        void * t82 = GM_LD(void *, (((uint8_t *)&F.l6) + 24));
                        uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 24) + 8));
                        uint32_t t84 = gm_l13;
                        if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srcu88u81mgf56v, 275, 12);
                        uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)t82) + (uintptr_t)t84 * 1));
                        if (t85) {
                            void * t86 = GM_LD(void *, ((uint8_t *)&F.l8));
                            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                            uint32_t t88 = gm_l13;
                            if ((uintptr_t)t88 >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)t88, t87, gm_srcu88u81mgf56v, 275, 27);
                            uint32_t t89 = gm_l13;
                            uint64_t t90 = gm_f_dv_param_k55mc8m(t89);
                            gm_b16_8 t91 = gm_f_dv_whole_7vjpktg((void *)NULL, cx, NULL, t90);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(gm_b16_8, (((uint8_t *)t86) + (uintptr_t)t88 * 96), t91);
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 274, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t92 = gm_l12;
            uint64_t r93; bool o94 = __builtin_add_overflow(t92, ((uint64_t)1ULL), &r93);
            uint64_t t95 = r93;
            gm_l12 = t95;
        }
    }
gm_lb6:;
    {
        {
            void * t96 = gm_l7;
            uint8_t t97 = GM_LD(uint8_t, ((((uint8_t *)t96) + 8) + 0));
            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)45ULL));
            if (!t98) {
                goto gm_lb12;
            }
            void * t99 = GM_LD(void *, ((((uint8_t *)t96) + 8) + 8));
            gm_l14 = t99;
            void * t100 = gm_l14;
            GM_ST(void *, (((uint8_t *)&F.l6) + 224), t100);
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    {
        gm_trqfvmjtt4sij t101;
        gm_f_list_i5g1tv2((void *)&t101, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t101;
    }
    {
        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&t102));
        uint8_t t104 = gm_l3;
        GM_ST(uint8_t, (uint8_t *)&gm_l16 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l16 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l16 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l16 + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l16 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l16 + 28, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l16 + 0), ((uint8_t)1));
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l16 + 8), t103);
        GM_ST(uint8_t, ((uint8_t *)&gm_l16 + 24), t104);
    }
    {
        void * t105 = (void *)(((uint8_t *)&F.l6) + 56);
        gm_trqfvmjtt4sij t106;
        gm_f_list_go2qg0b((void *)&t106, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t107;
        gm_f_list_q1ac2iq((void *)&t107, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_td7pkamr64l0c t108;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t108 + 0), t106);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t108 + 40), t107);
        gm_b0_1 t109 = gm_f_push_muti2k5((void *)NULL, cx, NULL, t105, &t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t110 = gm_l5;
    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)t110) + 8));
    gm_l17 = t111;
    gm_l18 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t112 = gm_l18;
            uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint8_t t114 = (t112 < t113);
            if (!t114) {
                goto gm_lb13;
            }
            {
                void * t115 = GM_LD(void *, ((uint8_t *)&gm_l17));
                uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint64_t t117 = gm_l18;
                {
                    {
                        uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t115) + (uintptr_t)t117 * 4));
                        gm_l19 = t118;
                        void * t119 = GM_LD(void *, (((uint8_t *)&F.l6) + 56));
                        uint64_t t120 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 56) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t120)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t120, gm_srcu88u81mgf56v, 281, 27);
                        void * t121 = (void *)(((uint8_t *)t119) + (uintptr_t)((uint64_t)0ULL) * 80);
                        uint32_t t122 = gm_l19;
                        gm_b0_1 t123 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t121, t122);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 281, 5);
                }
gm_lb16:;
            }
gm_lb15:;
            uint64_t t124 = gm_l18;
            uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
            uint64_t t127 = r125;
            gm_l18 = t127;
        }
    }
gm_lb13:;
    {
        void * t128 = (void *)((uint8_t *)&F.l6);
        void * t129 = gm_l7;
        void * t130 = (void *)((uint8_t *)&F.l15);
        gm_tqirj3ij6h0r0 t131 = GM_LD(gm_tqirj3ij6h0r0, ((uint8_t *)&gm_l16));
        gm_f_dv_expr_6g5847r((void *)&gm_l16, (void *)NULL, cx, NULL, t128, t129, &t131, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t132 = GM_LD(uint8_t, ((uint8_t *)&gm_l16));
    if (t132) {
        GM_ST(uint8_t, (((uint8_t *)&F.l6) + 216), ((uint8_t)1));
        {
            {
                uint8_t t133 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 224)) != 0);
                if (t133) {
                    goto gm_lb19;
                }
                gm_l20 = ((uint8_t)1);
                goto gm_lb18;
            }
gm_lb19:;
            {
                gm_l20 = ((uint8_t)0);
                goto gm_lb18;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 287, 12);
        }
gm_lb18:;
        uint8_t t134 = gm_l20;
        if (t134) {
            void * t135 = (void *)(((uint8_t *)&F.l6) + 176);
            gm_f_truncate_ut568hj(t135, ((uint64_t)0ULL));
        }
        {
            void * t136 = (void *)((uint8_t *)&F.l6);
            gm_tspaqmk183cri t137;
            GM_ST(uint8_t, (uint8_t *)&t137 + 1, 0);
            GM_ST(uint8_t, (uint8_t *)&t137 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)0ULL));
            gm_tqirj3ij6h0r0 t138;
            gm_f_dv_leave_1818jld((void *)&t138, (void *)NULL, cx, NULL, t136, &(*(gm_tqirj3ij6h0r0 *)((uint8_t *)&gm_l16)), ((uint64_t)0ULL), t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        GM_ST(uint8_t, (((uint8_t *)&F.l6) + 216), ((uint8_t)0));
        void * t139 = (void *)((uint8_t *)&F.l6);
        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&t140));
        gm_t9qkh0rsooc8d t142;
        GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)2ULL));
        gm_b0_1 t143 = gm_f_dv_check_leaves_kgt1i86((void *)NULL, cx, NULL, t139, t141, t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l6), 456);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_dv_whole_7vjpktg(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_without_outlived_7f3manl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_dv_without_outlived_7f3manl F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* target */
    void * gm_l2; /* value */
    gm_b16_8 gm_l3; /* a */
    uint64_t gm_l4; /* t */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t3u9hrtrhq8ch gm_l9; /* h */
    uint64_t gm_l10; /* d */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* x */
    GM_STACK_CHECK(&F, 724u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    void * t14 = gm_l0;
    uint32_t t15 = gm_l1;
    gm_tf5srh4mp4b3i t16 = gm_f_dv_scope_of_ie7t5o5(t14, t15);
    gm_l15 = t16;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
    if (t17) {
        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
        gm_l4 = t18;
    } else {
        gm_b16_8 t19 = gm_l3;
        F.ret = t19;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t20;
        gm_f_list_hddcdrs((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t20;
    }
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    void * t23 = gm_l2;
    void * t24 = (void *)((uint8_t *)&F.l5);
    gm_b0_1 t25 = gm_f_d_held_nduio4j((void *)NULL, cx, NULL, t22, t23, ((uint8_t)0), t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_kl0t9m0((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t26;
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_l7 = t27;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t28 = gm_l8;
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                void * t31 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t33 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&gm_l9), (((uint8_t *)t31) + (uintptr_t)t33 * 20), 20);
                        {
                            {
                                void * t34 = gm_l0;
                                uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 12));
                                gm_tf5srh4mp4b3i t36 = gm_f_dv_scope_of_ie7t5o5(t34, t35);
                                gm_l16 = t36;
                                uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                uint64_t t38 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                                gm_l10 = t38;
                                uint64_t t39 = gm_l10;
                                uint64_t t40 = gm_l4;
                                uint8_t t41 = (t39 > t40);
                                if (!t41) {
                                    goto gm_lb7;
                                }
                                void * t42 = (void *)((uint8_t *)&F.l6);
                                uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 12));
                                uint64_t t44 = gm_f_dv_local_hgv746c(t43);
                                gm_b0_1 t45 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t42, t44);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 675, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l8;
            uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)1ULL), &r47);
            uint64_t t49 = r47;
            gm_l8 = t49;
        }
    }
gm_lb1:;
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
    uint8_t t51 = ((t50 == ((uint64_t)0ULL)));
    if (t51) {
        gm_b16_8 t52 = gm_l3;
        F.ret = t52;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t53;
        gm_f_list_kl0t9m0((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t53;
    }
    gm_b16_8 t54 = gm_l3;
    gm_l12 = t54;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t55 = gm_l13;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb8;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t60 = gm_l13;
                {
                    {
                        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t58) + (uintptr_t)t60 * 8));
                        gm_l14 = t61;
                        uint64_t t62 = gm_l14;
                        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                        uint8_t t64 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t63) + 8)); i++) if (gm_eqb2nno7n67r(((uint8_t *)GM_LD(void *, ((uint8_t *)&t63))) + i * 8, ((uint8_t *)&t62))) { t64 = 1; break; }
                        uint8_t t65 = (uint8_t)(!t64);
                        if (t65) {
                            void * t66 = (void *)((uint8_t *)&F.l11);
                            uint64_t t67 = gm_l14;
                            gm_b0_1 t68 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t66, t67);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 680, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t69 = gm_l13;
            uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
            uint64_t t72 = r70;
            gm_l13 = t72;
        }
    }
gm_lb8:;
    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
    F.ret = t74;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_2nn2gc3(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_5ltjs9t(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_5o9j3vf(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_79pdi7k(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_i5atrhl(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ko4v3nr(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ui9jb42(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mark_rhi4b3r(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_mark_rhi4b3r F;
    void * gm_l0; /* p */
    gm_tcc1rq4n1avb2 gm_l1; /* r */
    uint32_t gm_l2; /* a */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t736djc66po0l gm_l3;
    gm_t9805qtonbsag gm_l4;
    {
        {
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l0));
            void * t5 = gm_l0;
            gm_t736djc66po0l t6 = gm_f_dv_upvar_root_3srnicj(t4, t5);
            gm_l3 = t6;
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            gm_tcc1rq4n1avb2 t8 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l3));
            gm_l1 = t8;
            void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l0));
            uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l1));
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
            gm_t9805qtonbsag t12 = gm_f_dv_ancestor_v1p31o8(t9, t10, t11);
            gm_l4 = t12;
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint32_t t14 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
            gm_l2 = t14;
            void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l3));
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l3) + 8));
            uint32_t t17 = gm_l2;
            if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcu88u81mgf56v, 416, 78);
            void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 40);
            uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_b0_1 t20 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stmts_4h5i87r(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_stmts_4h5i87r F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_trcmmd12cefb1 gm_l3; /* st */
    void * gm_l4; /* place */
    gm_b16_8 gm_l5; /* places */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    void * gm_l8; /* p */
    void * gm_l9; /* x */
    GM_STACK_CHECK(&F, 455u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t18 = gm_l0;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    gm_l1 = t19;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l2;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t25 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&gm_l3), (((uint8_t *)t23) + (uintptr_t)t25 * 32), 32);
                        {
                            {
                                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)2ULL));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                void * t28 = GM_LD(void *, (((uint8_t *)&gm_l3) + 8));
                                gm_l4 = t28;
                                gm_closure t29 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l4));
                                void * t30 = gm_l4;
                                gm_closure t31 = t29;
                                gm_node *ccx32 = t31.cx;
                                void * t33 = t31.code;
                                gm_b0_1 t34;
                                if (GM_PTR_TAGGED(t33)) {
                                    ((void (*)(void *))GM_PTR_UNTAG(t33))(t30);
                                } else {
                                    t34 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t33)(t31.env, ccx32, NULL, t30);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)3ULL));
                                if (!t36) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
                                gm_l5 = t37;
                                gm_b16_8 t38 = gm_l5;
                                gm_l6 = t38;
                                gm_l7 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t39 = gm_l7;
                                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint8_t t41 = (t39 < t40);
                                        if (!t41) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            uint64_t t44 = gm_l7;
                                            {
                                                {
                                                    void * t45 = GM_LD(void *, (((uint8_t *)t42) + (uintptr_t)t44 * 8));
                                                    gm_l8 = t45;
                                                    {
                                                        {
                                                            uint8_t t46 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                                                            if (!t46) {
                                                                goto gm_lb15;
                                                            }
                                                            void * t47 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                            gm_l9 = t47;
                                                            gm_closure t48 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_dv_upvar_assigns_s2aqro2 *)((&F.h)->up))->l4));
                                                            void * t49 = gm_l9;
                                                            gm_closure t50 = t48;
                                                            gm_node *ccx51 = t50.cx;
                                                            void * t52 = t50.code;
                                                            gm_b0_1 t53;
                                                            if (GM_PTR_TAGGED(t52)) {
                                                                ((void (*)(void *))GM_PTR_UNTAG(t52))(t49);
                                                            } else {
                                                                t53 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t52)(t50.env, ccx51, NULL, t49);
                                                            }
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
                                                gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 422, 44);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t54 = gm_l7;
                                        uint64_t r55; bool o56 = __builtin_add_overflow(t54, ((uint64_t)1ULL), &r55);
                                        uint64_t t57 = r55;
                                        gm_l7 = t57;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                goto gm_lb6;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 420, 13);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu88u81mgf56v, 419, 9);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t58 = gm_l2;
            uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
            uint64_t t61 = r59;
            gm_l2 = t61;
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
