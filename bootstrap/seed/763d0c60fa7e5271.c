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
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; void * f2; } gm_t5r2drn9pjqkt;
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
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; void * f4; } gm_t4tm0650nn5to;
_Static_assert(sizeof(gm_t5r2drn9pjqkt) == 24 && _Alignof(gm_t5r2drn9pjqkt) == 8 && offsetof(gm_t5r2drn9pjqkt, f0) == 0 && offsetof(gm_t5r2drn9pjqkt, f1) == 8 && offsetof(gm_t5r2drn9pjqkt, f2) == 16, "layout of `PendingBody`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(types: usize, values: usize, fns: usize, consts: usize)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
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
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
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
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; void * f3; } gm_tl93vjpcesj48;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { uint32_t f0; uint32_t f1; gm_t88rcucg1b7uk f2; gm_tl874t2atnlh3 f3; void * f4; } gm_totpdkk0mbgg9;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; gm_tkn42u7na3t81 v1; } f1; } gm_t1qr0p6kln6tf;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
_Static_assert(sizeof(gm_t4tm0650nn5to) == 56 && _Alignof(gm_t4tm0650nn5to) == 8 && offsetof(gm_t4tm0650nn5to, f0) == 0 && offsetof(gm_t4tm0650nn5to, f1) == 16 && offsetof(gm_t4tm0650nn5to, f2) == 24 && offsetof(gm_t4tm0650nn5to, f3) == 40 && offsetof(gm_t4tm0650nn5to, f4) == 48, "layout of `OpInfo`");
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
typedef struct { gm_trqfvmjtt4sij f0; gm_b16_8 f1; } gm_t6igi6646q59o;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_b16_8 f0; gm_tv2uf4leil5hq f1; } gm_taiafe1jasg4m;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; } gm_td7pkamr64l0c;
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?(types: usize, values: usize, fns: usize, consts: usize)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_tiilmfd16v3fc f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tj44oivvogvtl;
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl93vjpcesj48) == 48 && _Alignof(gm_tl93vjpcesj48) == 8 && offsetof(gm_tl93vjpcesj48, f0) == 0 && offsetof(gm_tl93vjpcesj48, f1) == 8 && offsetof(gm_tl93vjpcesj48, f2) == 24 && offsetof(gm_tl93vjpcesj48, f3) == 40, "layout of `NestedFn`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(i: usize, x: Ty)`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tbgd14esf0jvi f0; uint8_t f1; uint8_t pe[7]; } gm_tnvnsr1bfvtbd;
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_totpdkk0mbgg9) == 32 && _Alignof(gm_totpdkk0mbgg9) == 8 && offsetof(gm_totpdkk0mbgg9, f0) == 0 && offsetof(gm_totpdkk0mbgg9, f1) == 4 && offsetof(gm_totpdkk0mbgg9, f2) == 8 && offsetof(gm_totpdkk0mbgg9, f3) == 12 && offsetof(gm_totpdkk0mbgg9, f4) == 24, "layout of `LabelBreak`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t08olq97rscn3 f1; } gm_tp9ftj4p31ha1;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
typedef struct { gm_toceffb697p0u f0; uint8_t f1; uint8_t pe[3]; } gm_trj4m8pa99qp7;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t pe[4]; } gm_tuanp0jbrlb6j;
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t1qr0p6kln6tf) == 12 && _Alignof(gm_t1qr0p6kln6tf) == 4 && offsetof(gm_t1qr0p6kln6tf, f0) == 0 && offsetof(gm_t1qr0p6kln6tf, f1) == 4, "layout of `LabelValue`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
typedef struct { gm_b16_8 f0; gm_tjsp7bhdn2e8j f1; uint8_t p2[5]; void * f2; } gm_t4d1qrgh0vnq1;
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t6igi6646q59o) == 56 && _Alignof(gm_t6igi6646q59o) == 8 && offsetof(gm_t6igi6646q59o, f0) == 0 && offsetof(gm_t6igi6646q59o, f1) == 40, "layout of `InferTable`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t f2; uint8_t p3[3]; gm_t1qr0p6kln6tf f3; uint8_t pe[4]; } gm_t8enl5g7b22jb;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_taiafe1jasg4m) == 80 && _Alignof(gm_taiafe1jasg4m) == 8 && offsetof(gm_taiafe1jasg4m, f0) == 0 && offsetof(gm_taiafe1jasg4m, f1) == 16, "layout of `(attrs: []Attribute, binding: Binding)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_td7pkamr64l0c) == 80 && _Alignof(gm_td7pkamr64l0c) == 8 && offsetof(gm_td7pkamr64l0c, f0) == 0 && offsetof(gm_td7pkamr64l0c, f1) == 40, "layout of `(q: List(u32), r: List(u32))`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tj44oivvogvtl) == 40 && _Alignof(gm_tj44oivvogvtl) == 8 && offsetof(gm_tj44oivvogvtl, f0) == 0 && offsetof(gm_tj44oivvogvtl, f1) == 24, "layout of `Performed`");
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
typedef struct { gm_tuanp0jbrlb6j f0; uint8_t f1; uint8_t pe[7]; } gm_tjvtgq0p0sehv;
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t p9[3]; gm_t9805qtonbsag f9; uint8_t p10[4]; uint64_t f10; gm_b16_8 f11; gm_b16_8 f12; gm_b16_8 f13; } gm_tl3kk5hlfr2df;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tnvnsr1bfvtbd) == 40 && _Alignof(gm_tnvnsr1bfvtbd) == 8 && offsetof(gm_tnvnsr1bfvtbd, f0) == 0 && offsetof(gm_tnvnsr1bfvtbd, f1) == 32, "layout of `?(span: Span, text: string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_t08olq97rscn3 v1; void * v2; gm_tlcl4u558l6p5 v3; void * v4; gm_tagc77imt2chm v5; gm_b16_8 v6; } f1; } gm_to361lgknsu69;
_Static_assert(sizeof(gm_tp9ftj4p31ha1) == 40 && _Alignof(gm_tp9ftj4p31ha1) == 8 && offsetof(gm_tp9ftj4p31ha1, f0) == 0 && offsetof(gm_tp9ftj4p31ha1, f1) == 8, "layout of `(fn_id: u32, name: Ident)`");
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trj4m8pa99qp7) == 20 && _Alignof(gm_trj4m8pa99qp7) == 4 && offsetof(gm_trj4m8pa99qp7, f0) == 0 && offsetof(gm_trj4m8pa99qp7, f1) == 16, "layout of `?NeedsAt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_ttja7ii61nila;
_Static_assert(sizeof(gm_tuanp0jbrlb6j) == 32 && _Alignof(gm_tuanp0jbrlb6j) == 8 && offsetof(gm_tuanp0jbrlb6j, f0) == 0 && offsetof(gm_tuanp0jbrlb6j, f1) == 24, "layout of `ForLabel`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_to361lgknsu69 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t0d02142k4tu8;
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
_Static_assert(sizeof(gm_t4d1qrgh0vnq1) == 32 && _Alignof(gm_t4d1qrgh0vnq1) == 8 && offsetof(gm_t4d1qrgh0vnq1, f0) == 0 && offsetof(gm_t4d1qrgh0vnq1, f1) == 16 && offsetof(gm_t4d1qrgh0vnq1, f2) == 24, "layout of `(places: []Expr, op: AssignOp, value: ^Expr)`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t8enl5g7b22jb) == 48 && _Alignof(gm_t8enl5g7b22jb) == 8 && offsetof(gm_t8enl5g7b22jb, f0) == 0 && offsetof(gm_t8enl5g7b22jb, f1) == 24 && offsetof(gm_t8enl5g7b22jb, f2) == 28 && offsetof(gm_t8enl5g7b22jb, f3) == 32, "layout of `LabelInfo`");
typedef struct { gm_ttja7ii61nila f0; uint8_t f1; uint8_t pe[7]; } gm_t9t5bnrf784qu;
typedef struct { gm_t8enl5g7b22jb f0; uint8_t f1; uint8_t pe[7]; } gm_te5gbhu3us3k4;
_Static_assert(sizeof(gm_tjvtgq0p0sehv) == 40 && _Alignof(gm_tjvtgq0p0sehv) == 8 && offsetof(gm_tjvtgq0p0sehv, f0) == 0 && offsetof(gm_tjvtgq0p0sehv, f1) == 32, "layout of `?ForLabel`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tl3kk5hlfr2df) == 200 && _Alignof(gm_tl3kk5hlfr2df) == 8 && offsetof(gm_tl3kk5hlfr2df, f0) == 0 && offsetof(gm_tl3kk5hlfr2df, f1) == 16 && offsetof(gm_tl3kk5hlfr2df, f2) == 32 && offsetof(gm_tl3kk5hlfr2df, f3) == 40 && offsetof(gm_tl3kk5hlfr2df, f4) == 56 && offsetof(gm_tl3kk5hlfr2df, f5) == 64 && offsetof(gm_tl3kk5hlfr2df, f6) == 80 && offsetof(gm_tl3kk5hlfr2df, f7) == 96 && offsetof(gm_tl3kk5hlfr2df, f8) == 128 && offsetof(gm_tl3kk5hlfr2df, f9) == 132 && offsetof(gm_tl3kk5hlfr2df, f10) == 144 && offsetof(gm_tl3kk5hlfr2df, f11) == 152 && offsetof(gm_tl3kk5hlfr2df, f12) == 168 && offsetof(gm_tl3kk5hlfr2df, f13) == 184, "layout of `FnSig`");
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_tkn42u7na3t81 f3; uint8_t p4[4]; gm_tjvtgq0p0sehv f4; gm_tkn42u7na3t81 f5; gm_tqu3m2l3n8mnc f6; } gm_tnqmlaad6uchl;
_Static_assert(sizeof(gm_to361lgknsu69) == 40 && _Alignof(gm_to361lgknsu69) == 8 && offsetof(gm_to361lgknsu69, f0) == 0 && offsetof(gm_to361lgknsu69, f1) == 8, "layout of `PatternKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_ttja7ii61nila) == 48 && _Alignof(gm_ttja7ii61nila) == 8 && offsetof(gm_ttja7ii61nila, f0) == 0 && offsetof(gm_ttja7ii61nila, f1) == 8, "layout of `IfElse`");
_Static_assert(sizeof(gm_t0d02142k4tu8) == 64 && _Alignof(gm_t0d02142k4tu8) == 8 && offsetof(gm_t0d02142k4tu8, f0) == 0 && offsetof(gm_t0d02142k4tu8, f1) == 8 && offsetof(gm_t0d02142k4tu8, f2) == 48, "layout of `Pattern`");
typedef struct { gm_t0d02142k4tu8 f0; void * f1; void * f2; } gm_t15nkjiutlvf3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tkhefsnf04npe v0; } f1; } gm_t3874q2h2pnn3;
typedef struct { gm_tnqmlaad6uchl f0; uint8_t f1; uint8_t pe[7]; } gm_t403eokj7ifg9;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tkhefsnf04npe v0; gm_ts78ca2amthgu v1; uint8_t v2; } f1; } gm_t8nnd8bi0pgta;
typedef struct { gm_b16_8 f0; gm_t9t5bnrf784qu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t99g4dkn8rrfb;
_Static_assert(sizeof(gm_t9t5bnrf784qu) == 56 && _Alignof(gm_t9t5bnrf784qu) == 8 && offsetof(gm_t9t5bnrf784qu, f0) == 0 && offsetof(gm_t9t5bnrf784qu, f1) == 48, "layout of `?IfElse`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
_Static_assert(sizeof(gm_te5gbhu3us3k4) == 56 && _Alignof(gm_te5gbhu3us3k4) == 8 && offsetof(gm_te5gbhu3us3k4, f0) == 0 && offsetof(gm_te5gbhu3us3k4, f1) == 48, "layout of `?LabelInfo`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_tnqmlaad6uchl) == 112 && _Alignof(gm_tnqmlaad6uchl) == 8 && offsetof(gm_tnqmlaad6uchl, f0) == 0 && offsetof(gm_tnqmlaad6uchl, f1) == 4 && offsetof(gm_tnqmlaad6uchl, f2) == 12 && offsetof(gm_tnqmlaad6uchl, f3) == 20 && offsetof(gm_tnqmlaad6uchl, f4) == 32 && offsetof(gm_tnqmlaad6uchl, f5) == 72 && offsetof(gm_tnqmlaad6uchl, f6) == 80, "layout of `ClauseInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tkhefsnf04npe v0; gm_b16_8 v1; } f1; } gm_to2ej4qlmp937;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; gm_tiilmfd16v3fc v3; gm_tnpifv20irnph v4; uint32_t v5; gm_tcc1rq4n1avb2 v6; gm_t88rcucg1b7uk v7; gm_tkhefsnf04npe v8; uint64_t v9; gm_t88rcucg1b7uk v10; } f1; } gm_tp38dar543rag;
typedef struct { gm_t0d02142k4tu8 f0; void * f1; } gm_tuqaojgkqdcop;
_Static_assert(sizeof(gm_t15nkjiutlvf3) == 80 && _Alignof(gm_t15nkjiutlvf3) == 8 && offsetof(gm_t15nkjiutlvf3, f0) == 0 && offsetof(gm_t15nkjiutlvf3, f1) == 64 && offsetof(gm_t15nkjiutlvf3, f2) == 72, "layout of `(pat: Pattern, value: ^Expr, fallback: ^Expr)`");
_Static_assert(sizeof(gm_t3874q2h2pnn3) == 112 && _Alignof(gm_t3874q2h2pnn3) == 8 && offsetof(gm_t3874q2h2pnn3, f0) == 0 && offsetof(gm_t3874q2h2pnn3, f1) == 8, "layout of `UntypedResult`");
_Static_assert(sizeof(gm_t403eokj7ifg9) == 120 && _Alignof(gm_t403eokj7ifg9) == 8 && offsetof(gm_t403eokj7ifg9, f0) == 0 && offsetof(gm_t403eokj7ifg9, f1) == 112, "layout of `?ClauseInfo`");
typedef struct { gm_ta6d02vm4prht f0; uint32_t f1; uint8_t pe[4]; } gm_t4j6lt2cmq7hq;
_Static_assert(sizeof(gm_t8nnd8bi0pgta) == 112 && _Alignof(gm_t8nnd8bi0pgta) == 8 && offsetof(gm_t8nnd8bi0pgta, f0) == 0 && offsetof(gm_t8nnd8bi0pgta, f1) == 8, "layout of `LocalConstKind`");
_Static_assert(sizeof(gm_t99g4dkn8rrfb) == 88 && _Alignof(gm_t99g4dkn8rrfb) == 8 && offsetof(gm_t99g4dkn8rrfb, f0) == 0 && offsetof(gm_t99g4dkn8rrfb, f1) == 16 && offsetof(gm_t99g4dkn8rrfb, f2) == 72, "layout of `IfExpr`");
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
typedef struct { void * f0; uint64_t f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_t6igi6646q59o f4; gm_t88rcucg1b7uk f5; uint8_t p6[4]; gm_tnpifv20irnph f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; uint32_t f9; uint8_t p10[4]; gm_trqfvmjtt4sij f10; gm_trqfvmjtt4sij f11; gm_trqfvmjtt4sij f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; gm_t9805qtonbsag f15; gm_trj4m8pa99qp7 f16; uint8_t p17[4]; gm_trqfvmjtt4sij f17; uint8_t f18; uint8_t p19[7]; gm_trqfvmjtt4sij f19; uint8_t f20; uint8_t p21[7]; uint64_t f21; gm_trqfvmjtt4sij f22; gm_trqfvmjtt4sij f23; gm_trqfvmjtt4sij f24; gm_trqfvmjtt4sij f25; uint8_t f26; uint8_t p27[7]; gm_trqfvmjtt4sij f27; uint8_t f28; uint8_t p29[3]; gm_tkn42u7na3t81 f29; uint8_t p30[4]; gm_trqfvmjtt4sij f30; gm_t403eokj7ifg9 f31; gm_trqfvmjtt4sij f32; gm_trqfvmjtt4sij f33; gm_trqfvmjtt4sij f34; gm_trqfvmjtt4sij f35; gm_trqfvmjtt4sij f36; gm_trqfvmjtt4sij f37; gm_trqfvmjtt4sij f38; gm_trqfvmjtt4sij f39; gm_trqfvmjtt4sij f40; uint8_t f41; uint8_t p42[7]; gm_trqfvmjtt4sij f42; void * f43; } gm_tadioo4aimqh5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taiafe1jasg4m v0; gm_t4d1qrgh0vnq1 v1; void * v2; gm_tgtub0v94d5u5 v3; gm_t43d6nbdfap6p v4; gm_t15nkjiutlvf3 v5; gm_t79rbdv4rafe5 v6; } f1; } gm_tfko9196qc8h2;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
typedef struct { gm_trqfvmjtt4sij f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; uint32_t f5; uint8_t f6; uint8_t p7[3]; uint64_t f7; gm_t9805qtonbsag f8; uint8_t f9; uint8_t f10; uint8_t p11[2]; gm_tkn42u7na3t81 f11; uint8_t p12[4]; gm_t403eokj7ifg9 f12; gm_trqfvmjtt4sij f13; gm_trqfvmjtt4sij f14; } gm_tjhr0bdm69ios;
typedef struct { gm_t3874q2h2pnn3 f0; uint8_t f1; uint8_t pe[7]; } gm_tjvtk3opk6qek;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_to2ej4qlmp937) == 112 && _Alignof(gm_to2ej4qlmp937) == 8 && offsetof(gm_to2ej4qlmp937, f0) == 0 && offsetof(gm_to2ej4qlmp937, f1) == 8, "layout of `UntypedOr`");
typedef struct { gm_b16_8 f0; gm_t8nnd8bi0pgta f1; } gm_toaan3pr4sgk3;
_Static_assert(sizeof(gm_tp38dar543rag) == 112 && _Alignof(gm_tp38dar543rag) == 8 && offsetof(gm_tp38dar543rag, f0) == 0 && offsetof(gm_tp38dar543rag, f1) == 8, "layout of `DeclValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tuqaojgkqdcop v0; void * v1; } f1; } gm_tq5j0547p8452;
typedef struct { gm_b16_8 f0; gm_ta6d02vm4prht f1; } gm_tqkeps5cs504c;
typedef struct { gm_ta6d02vm4prht f0; uint8_t f1; uint8_t pe[7]; } gm_trf21hcupcc4r;
_Static_assert(sizeof(gm_tuqaojgkqdcop) == 72 && _Alignof(gm_tuqaojgkqdcop) == 8 && offsetof(gm_tuqaojgkqdcop, f0) == 0 && offsetof(gm_tuqaojgkqdcop, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
_Static_assert(sizeof(gm_t4j6lt2cmq7hq) == 120 && _Alignof(gm_t4j6lt2cmq7hq) == 8 && offsetof(gm_t4j6lt2cmq7hq, f0) == 0 && offsetof(gm_t4j6lt2cmq7hq, f1) == 112, "layout of `(binding: LocalBinding, depth: u32)`");
typedef struct { gm_tjhr0bdm69ios f0; uint8_t f1; uint8_t pe[7]; } gm_ta7fvse6v13pf;
_Static_assert(sizeof(gm_tadioo4aimqh5) == 1400 && _Alignof(gm_tadioo4aimqh5) == 8 && offsetof(gm_tadioo4aimqh5, f0) == 0 && offsetof(gm_tadioo4aimqh5, f1) == 8 && offsetof(gm_tadioo4aimqh5, f2) == 16 && offsetof(gm_tadioo4aimqh5, f3) == 56 && offsetof(gm_tadioo4aimqh5, f4) == 96 && offsetof(gm_tadioo4aimqh5, f5) == 152 && offsetof(gm_tadioo4aimqh5, f6) == 160 && offsetof(gm_tadioo4aimqh5, f7) == 176 && offsetof(gm_tadioo4aimqh5, f8) == 216 && offsetof(gm_tadioo4aimqh5, f9) == 256 && offsetof(gm_tadioo4aimqh5, f10) == 264 && offsetof(gm_tadioo4aimqh5, f11) == 304 && offsetof(gm_tadioo4aimqh5, f12) == 344 && offsetof(gm_tadioo4aimqh5, f13) == 384 && offsetof(gm_tadioo4aimqh5, f14) == 424 && offsetof(gm_tadioo4aimqh5, f15) == 464 && offsetof(gm_tadioo4aimqh5, f16) == 472 && offsetof(gm_tadioo4aimqh5, f17) == 496 && offsetof(gm_tadioo4aimqh5, f18) == 536 && offsetof(gm_tadioo4aimqh5, f19) == 544 && offsetof(gm_tadioo4aimqh5, f20) == 584 && offsetof(gm_tadioo4aimqh5, f21) == 592 && offsetof(gm_tadioo4aimqh5, f22) == 600 && offsetof(gm_tadioo4aimqh5, f23) == 640 && offsetof(gm_tadioo4aimqh5, f24) == 680 && offsetof(gm_tadioo4aimqh5, f25) == 720 && offsetof(gm_tadioo4aimqh5, f26) == 760 && offsetof(gm_tadioo4aimqh5, f27) == 768 && offsetof(gm_tadioo4aimqh5, f28) == 808 && offsetof(gm_tadioo4aimqh5, f29) == 812 && offsetof(gm_tadioo4aimqh5, f30) == 824 && offsetof(gm_tadioo4aimqh5, f31) == 864 && offsetof(gm_tadioo4aimqh5, f32) == 984 && offsetof(gm_tadioo4aimqh5, f33) == 1024 && offsetof(gm_tadioo4aimqh5, f34) == 1064 && offsetof(gm_tadioo4aimqh5, f35) == 1104 && offsetof(gm_tadioo4aimqh5, f36) == 1144 && offsetof(gm_tadioo4aimqh5, f37) == 1184 && offsetof(gm_tadioo4aimqh5, f38) == 1224 && offsetof(gm_tadioo4aimqh5, f39) == 1264 && offsetof(gm_tadioo4aimqh5, f40) == 1304 && offsetof(gm_tadioo4aimqh5, f41) == 1344 && offsetof(gm_tadioo4aimqh5, f42) == 1352 && offsetof(gm_tadioo4aimqh5, f43) == 1392, "layout of `FnCx`");
_Static_assert(sizeof(gm_tfko9196qc8h2) == 120 && _Alignof(gm_tfko9196qc8h2) == 8 && offsetof(gm_tfko9196qc8h2, f0) == 0 && offsetof(gm_tfko9196qc8h2, f1) == 8, "layout of `StmtKind`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_tjhr0bdm69ios) == 384 && _Alignof(gm_tjhr0bdm69ios) == 8 && offsetof(gm_tjhr0bdm69ios, f0) == 0 && offsetof(gm_tjhr0bdm69ios, f1) == 40 && offsetof(gm_tjhr0bdm69ios, f2) == 48 && offsetof(gm_tjhr0bdm69ios, f3) == 64 && offsetof(gm_tjhr0bdm69ios, f4) == 104 && offsetof(gm_tjhr0bdm69ios, f5) == 144 && offsetof(gm_tjhr0bdm69ios, f6) == 148 && offsetof(gm_tjhr0bdm69ios, f7) == 152 && offsetof(gm_tjhr0bdm69ios, f8) == 160 && offsetof(gm_tjhr0bdm69ios, f9) == 168 && offsetof(gm_tjhr0bdm69ios, f10) == 169 && offsetof(gm_tjhr0bdm69ios, f11) == 172 && offsetof(gm_tjhr0bdm69ios, f12) == 184 && offsetof(gm_tjhr0bdm69ios, f13) == 304 && offsetof(gm_tjhr0bdm69ios, f14) == 344, "layout of `Frame`");
_Static_assert(sizeof(gm_tjvtk3opk6qek) == 120 && _Alignof(gm_tjvtk3opk6qek) == 8 && offsetof(gm_tjvtk3opk6qek, f0) == 0 && offsetof(gm_tjvtk3opk6qek, f1) == 112, "layout of `?UntypedResult`");
_Static_assert(sizeof(gm_toaan3pr4sgk3) == 128 && _Alignof(gm_toaan3pr4sgk3) == 8 && offsetof(gm_toaan3pr4sgk3, f0) == 0 && offsetof(gm_toaan3pr4sgk3, f1) == 16, "layout of `LocalConst`");
_Static_assert(sizeof(gm_tq5j0547p8452) == 80 && _Alignof(gm_tq5j0547p8452) == 8 && offsetof(gm_tq5j0547p8452, f0) == 0 && offsetof(gm_tq5j0547p8452, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tqkeps5cs504c) == 128 && _Alignof(gm_tqkeps5cs504c) == 8 && offsetof(gm_tqkeps5cs504c, f0) == 0 && offsetof(gm_tqkeps5cs504c, f1) == 16, "layout of `Binding`");
_Static_assert(sizeof(gm_trf21hcupcc4r) == 120 && _Alignof(gm_trf21hcupcc4r) == 8 && offsetof(gm_trf21hcupcc4r, f0) == 0 && offsetof(gm_trf21hcupcc4r, f1) == 112, "layout of `?LocalBinding`");
typedef struct { gm_t4j6lt2cmq7hq f0; uint8_t f1; uint8_t pe[7]; } gm_ts06rfofvi8k9;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tfko9196qc8h2 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tv13gn27706gj;
_Static_assert(sizeof(gm_ta7fvse6v13pf) == 392 && _Alignof(gm_ta7fvse6v13pf) == 8 && offsetof(gm_ta7fvse6v13pf, f0) == 0 && offsetof(gm_ta7fvse6v13pf, f1) == 384, "layout of `?Frame`");
typedef struct { gm_tv13gn27706gj f0; uint8_t f1; uint8_t pe[7]; } gm_tf1r6s7nfog00;
_Static_assert(sizeof(gm_ts06rfofvi8k9) == 128 && _Alignof(gm_ts06rfofvi8k9) == 8 && offsetof(gm_ts06rfofvi8k9, f0) == 0 && offsetof(gm_ts06rfofvi8k9, f1) == 120, "layout of `?(binding: LocalBinding, depth: u32)`");
_Static_assert(sizeof(gm_tv13gn27706gj) == 144 && _Alignof(gm_tv13gn27706gj) == 8 && offsetof(gm_tv13gn27706gj, f0) == 0 && offsetof(gm_tv13gn27706gj, f1) == 8 && offsetof(gm_tv13gn27706gj, f2) == 128, "layout of `Stmt`");
_Static_assert(sizeof(gm_tf1r6s7nfog00) == 152 && _Alignof(gm_tf1r6s7nfog00) == 8 && offsetof(gm_tf1r6s7nfog00, f0) == 0 && offsetof(gm_tf1r6s7nfog00, f1) == 144, "layout of `?Stmt`");
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_block_expected_bv4ukm2 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* stmts */
    gm_tnvnsr1bfvtbd l7; /* cause */
    gm_t4gut2c9fj1kt l13; /* d */
    gm_t0d02142k4tu8 l15; /* pat */
    gm_t79rbdv4rafe5 l19; /* rest */
    gm_trqfvmjtt4sij l20; /* fb_stmts */
    gm_t79rbdv4rafe5 l21; /* fb */
    gm_trqfvmjtt4sij l22; /* parts */
    gm_trqfvmjtt4sij l23; /* branches */
    gm_t79rbdv4rafe5 l36; /* inner */
    void * ret;
};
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
struct gm_fr_body_block_p8u6v23 {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_check_bodies_qrmq5ll {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_check_fn_body_kc8b374 {
    gm_frame h;
    gm_tl3kk5hlfr2df l4; /* sig */
    gm_trqfvmjtt4sij l6; /* numeric */
    gm_td7pkamr64l0c l10; /* outer */
    gm_tadioo4aimqh5 l11; /* cx */
    gm_tp9ftj4p31ha1 l17; /* g */
    gm_trqfvmjtt4sij l18; /* params */
    gm_t5v0c8ia6a5mo l21; /* p */
    gm_b0_1 ret;
};
struct gm_fr_cleanup_alloc_with_n7elj1r {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* handlers */
    void * ret;
};
struct gm_fr_clear_vns7pn2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_coerce_tail_eflm79r {
    gm_frame h;
    void * ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_cond_99ajlhk {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_tq5j0547p8452 l5; /* p */
    gm_t0d02142k4tu8 l8; /* pat */
    gm_b16_8 ret;
};
struct gm_fr_declare_3l5mhoj {
    gm_frame h;
    gm_ta6d02vm4prht l2; /* b */
    gm_tkhefsnf04npe l4; /* v */
    gm_ts78ca2amthgu l5; /* c */
    gm_ts78ca2amthgu l6; /* <tmp> */
    gm_b0_1 ret;
};
struct gm_fr_declare_temps_a7fc14v {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* stmts */
    void * ret;
};
struct gm_fr_defer_stmt_hm15mru {
    gm_frame h;
    gm_tj44oivvogvtl l11; /* p */
    gm_t4tm0650nn5to l15; /* o */
    gm_trqfvmjtt4sij l17; /* stmts */
    gm_trcmmd12cefb1 ret;
};
struct gm_fr_depth_fr7pn6n {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_early_fallback_error_4lq49mb {
    gm_frame h;
    gm_t4gut2c9fj1kt l5; /* d */
    gm_t4gut2c9fj1kt ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_3g747ka {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3v2gjd4_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6trg8r7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7athnlt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_atsvnjv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_c3p9jvl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_f6g91fe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fdfu2r0 {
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
struct gm_fr_empty_slice_jbu9fo3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jvoelso {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lgqbbc4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_li9u7hg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lio7tu0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ojer7i1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_oldiiq9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_p5lo8ed_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qlbp545 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qm5tp1g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qmcc4fe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_tcmn71c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_u0hn964 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vefkkhp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vhibpt8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_enter_fn_vo5kel1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_enter_module_scope_011vo5a {
    gm_frame h;
    gm_td7pkamr64l0c l1; /* saved */
    gm_td7pkamr64l0c ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_9huj44a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_count_omtt6qd {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_error_expr_o6qt7e2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_exit_fn_kj6vbu8 {
    gm_frame h;
    gm_tjhr0bdm69ios l1; /* f */
    gm_tk9n3vlila9qg l2; /* out */
    gm_tk9n3vlila9qg ret;
};
struct gm_fr_expect_bool_cdo5g1q {
    gm_frame h;
    gm_t53at80pfdus3 l2; /* k */
    void * ret;
};
struct gm_fr_finish_block_body_4vol3tv {
    gm_frame h;
    void * ret;
};
struct gm_fr_finish_m8t0599 {
    gm_frame h;
    gm_tl93vjpcesj48 l7; /* n */
    gm_b0_1 ret;
};
struct gm_fr_fn_body_37q3l3a {
    gm_frame h;
    gm_t79rbdv4rafe5 l4; /* b */
    void * ret;
};
struct gm_fr_fn_cx_hgvq15e {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* scopes */
    gm_trqfvmjtt4sij l5; /* depths */
    gm_tadioo4aimqh5 ret;
};
struct gm_fr_forget_label_breaks_vl4mn72 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_07fj847 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9i45r57 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_biupho2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cn0m7al {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ggjb732 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_n7840ue {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p8e3d4v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_q32bjcv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r1s7qdu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s8qs6vn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_infer_table_6o0km8j {
    gm_frame h;
    gm_t6igi6646q59o ret;
};
struct gm_fr_is_bool_ajhjgeg {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_leave_module_scope_4hp5mc4 {
    gm_frame h;
    gm_td7pkamr64l0c l1; /* saved */
    gm_b0_1 ret;
};
struct gm_fr_list_084fcd6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_0bj26n7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_0ouok33 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_1jabh22 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_58nr42v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5tqpoea {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6dnse27 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7ltkg0u {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_88khgsi {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_clrolmo {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_d0n30gc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_dktpmml {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_e6ie1fq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fs7kvfg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fu87ckm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_g3vmkan_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_lgereu6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p0pjtrh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p9s2t99 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rp32tbu {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_t7903ef {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_taqq58r {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_tmk0paj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v5d1o9b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v5d1o9b_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_load_frame_r6k3kmp {
    gm_frame h;
    gm_tjhr0bdm69ios l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_local_at_p388mm4 {
    gm_frame h;
    gm_tmb01slovb6mb ret;
};
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_lookup_local_6f38t7p {
    gm_frame h;
    gm_trf21hcupcc4r ret;
};
struct gm_fr_lookup_local_at_ntm4scs {
    gm_frame h;
    gm_ts06rfofvi8k9 ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_tmun1frmr8p8u l1; /* kind */
    void * ret;
};
struct gm_fr_never_cause_p5ir1i2 {
    gm_frame h;
    gm_tsth9qu1dv0g3 l2; /* callee */
    gm_tnvnsr1bfvtbd ret;
};
struct gm_fr_never_ty_b949mgo {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_new_label_3207tcb {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_new_local_003h9es {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_note_capture_0p0af7r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_pop_8sodrk9 {
    gm_frame h;
    gm_td8hfgklo8dil ret;
};
struct gm_fr_pop_dt2bd2s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_pop_f3uajlg_2 {
    gm_frame h;
    gm_tjhr0bdm69ios l2; /* x */
    gm_ta7fvse6v13pf ret;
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
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_00ljs05 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_0ie7e7i {
    gm_frame h;
    gm_tcuumjkg5eni6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_8h1r7s6_2 {
    gm_frame h;
    gm_tjhr0bdm69ios l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_am7bo0v {
    gm_frame h;
    gm_tmb01slovb6mb l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud {
    gm_frame h;
    gm_tv13gn27706gj l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp {
    gm_frame h;
    gm_tq5j0547p8452 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_f5fsh94 {
    gm_frame h;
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
struct gm_fr_push_lng5b06 {
    gm_frame h;
    gm_t8enl5g7b22jb l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_nr0n00f {
    gm_frame h;
    gm_tqkeps5cs504c l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ola4v1l {
    gm_frame h;
    gm_toaan3pr4sgk3 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s39fiuo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_scope_mu7j3lg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_temps_upm64pn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4bta8ne {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4bta8ne_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5jip0id {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_78ppoki {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8mal8et {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8r12kcb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_efufsip {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_emnjbt3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5 {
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
struct gm_fr_regrow_igbb8pf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_r51vrc8_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_sh871mr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_sqitcho {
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
struct gm_fr_returning_tail_tdiblvs {
    gm_frame h;
    void * ret;
};
struct gm_fr_save_frame_8libfct {
    gm_frame h;
    gm_tjhr0bdm69ios ret;
};
struct gm_fr_scope_mark_i3b2mvo {
    gm_frame h;
    gm_t66j1im9ip128 ret;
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
struct gm_fr_show_ref_aqt1t7c {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_sink_return_fb9pjsf {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* stmts */
    gm_trqfvmjtt4sij l13; /* sunk */
    void * ret;
};
struct gm_fr_stmt_4145gsn {
    gm_frame h;
    gm_tv2uf4leil5hq l3; /* binding */
    gm_tkacitepg5fk0 l6; /* a */
    gm_t43d6nbdfap6p l11; /* w */
    gm_t79rbdv4rafe5 l12; /* b */
    gm_trcmmd12cefb1 ret;
};
struct gm_fr_stmt_diverges_en1hv79 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmt_expr_evs4ic8 {
    gm_frame h;
    gm_t79rbdv4rafe5 l3; /* b */
    void * ret;
};
struct gm_fr_stmt_never_cause_r2lf089 {
    gm_frame h;
    gm_tnvnsr1bfvtbd ret;
};
struct gm_fr_swap_frame_4j63sdr {
    gm_frame h;
    gm_tjhr0bdm69ios l1; /* f */
    gm_tjhr0bdm69ios l2; /* out */
    gm_tjhr0bdm69ios ret;
};
struct gm_fr_tail_is_value_u2qgdak {
    gm_frame h;
    gm_tv13gn27706gj l1; /* last */
    uint8_t ret;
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
struct gm_fr_truncate_eoppkeo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_try_untyped_8j8up35 {
    gm_frame h;
    gm_ta6d02vm4prht l3; /* b */
    gm_tkhefsnf04npe l4; /* v */
    gm_t3874q2h2pnn3 l7; /* r */
    gm_tkhefsnf04npe l8; /* v */
    gm_tkhefsnf04npe l9; /* x */
    gm_t3874q2h2pnn3 l14; /* a */
    gm_t3874q2h2pnn3 l15; /* b */
    gm_tkhefsnf04npe l16; /* x */
    gm_tkhefsnf04npe l17; /* y */
    gm_tkhefsnf04npe l18; /* v */
    gm_tjvtk3opk6qek ret;
};
struct gm_fr_uninit_message_u2c3peu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ohk62mc {
    gm_frame h;
    void * ret;
};
struct gm_fr_unscope_type_params_bofhhep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsupported_r3r7qdh {
    gm_frame h;
    void * ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_untyped_op_7an9o22 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_when_expr_udsm5j5 {
    gm_frame h;
    gm_t79rbdv4rafe5 l6; /* b */
    void * ret;
};
struct gm_fr_while_loop_86vcgbb {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    void * ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_assign_a0848vq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tjsp7bhdn2e8j a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_binary_9sb7899(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_ts6oqppjh0ba3 a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_binding_cond_v86td9t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_binding_igkhmn1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_body_block_p8u6v23(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_body_when_cond_2coms3p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_bodies_qrmq5ll(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_effects_mrg0sal(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_fn_body_kc8b374(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_pending_handlers_o_sunakri(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_cleanup_alloc_with_n7elj1r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_clear_vns7pn2(void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_tail_eflm79r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_cond_99ajlhk(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_declare_temps_a7fc14v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_defer_stmt_hm15mru(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2);
inline __attribute__((aligned(4))) uint32_t gm_f_depth_fr7pn6n(void * a0);
__attribute__((aligned(4))) void gm_f_early_fallback_error_4lq49mb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_effect_ref_6sjtehp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3g747ka(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7athnlt(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atsvnjv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3p9jvl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_f6g91fe(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fdfu2r0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jvoelso(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lgqbbc4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_li9u7hg(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lio7tu0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojer7i1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oldiiq9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p5lo8ed_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qlbp545(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmcc4fe(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tcmn71c(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u0hn964(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vefkkhp(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vhibpt8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_enter_fn_vo5kel1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
inline __attribute__((aligned(4))) void gm_f_enter_module_scope_011vo5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_exit_fn_kj6vbu8(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_tk9n3vlila9qg gm_f_exit_fn_kj6vbu8_c(void * a0);
__attribute__((aligned(4))) void * gm_f_expect_bool_cdo5g1q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fin_expr_rk98p2r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_finalize_k1g9q48(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_finish_block_body_4vol3tv(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_finish_m8t0599(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_fn_body_37q3l3a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_fn_cx_hgvq15e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_forget_label_breaks_vl4mn72(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_07fj847(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_biupho2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cn0m7al(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ggjb732(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n7840ue(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q32bjcv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r1s7qdu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s8qs6vn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_handlers_of_type_5gareb4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_if_expr_tiak47t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void gm_f_infer_table_6o0km8j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_ambient_m41pl1e(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_bool_ajhjgeg(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_reserved_type_name_tuq4qsj(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_leave_module_scope_4hp5mc4(void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0bj26n7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0ouok33(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1jabh22(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5tqpoea(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6dnse27(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7ltkg0u(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_88khgsi(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_clrolmo(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_d0n30gc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_dktpmml(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_e6ie1fq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fs7kvfg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fu87ckm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lgereu6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rp32tbu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_t7903ef(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_taqq58r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_tmk0paj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_frame_r6k3kmp(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_load_frame_r6k3kmp_c(void * a0, gm_tjhr0bdm69ios a1);
__attribute__((aligned(4))) void gm_f_local_at_p388mm4(void *gm_out, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_tmb01slovb6mb gm_f_local_at_p388mm4_c(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_trf21hcupcc4r gm_f_lookup_local_6f38t7p_c(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lookup_local_at_ntm4scs(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_ts06rfofvi8k9 gm_f_lookup_local_at_ntm4scs_c(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_match_expr_npcoo60(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_names_type_rjdgib9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_negate_fohael7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_never_cause_p5ir1i2(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) gm_tnvnsr1bfvtbd gm_f_never_cause_p5ir1i2_c(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_never_ty_b949mgo(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ulodmu9(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_note_capture_0p0af7r(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_param_has_2r09oc7(void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_8sodrk9(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f3uajlg_2(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_00ljs05(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lng5b06(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nr0n00f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ola4v1l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s39fiuo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_temps_upm64pn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_33kejrs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5jip0id(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_78ppoki(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8mal8et(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_efufsip(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sh871mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_remove_d75fgh2(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_remove_te9updc(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_remove_v59hrnl(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
inline __attribute__((aligned(4))) void * gm_f_returning_tail_tdiblvs(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_save_frame_8libfct(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_tjhr0bdm69ios gm_f_save_frame_8libfct_c(void * a0);
inline __attribute__((aligned(4))) void gm_f_scope_mark_i3b2mvo(void *gm_out, void * a0);
__attribute__((aligned(4))) void gm_f_scope_type_params_2di4dm5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_ref_aqt1t7c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_sink_return_fb9pjsf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_stmt_4145gsn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_stmt_diverges_en1hv79(void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_stmt_diverges_en1hv79_c(void * a0, gm_trcmmd12cefb1 a1);
__attribute__((aligned(4))) void * gm_f_stmt_expr_evs4ic8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_stmt_never_cause_r2lf089(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tnvnsr1bfvtbd gm_f_stmt_never_cause_r2lf089_c(void * a0, gm_trcmmd12cefb1 a1);
inline __attribute__((aligned(4))) void gm_f_swap_frame_4j63sdr(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tjhr0bdm69ios gm_f_swap_frame_4j63sdr_c(void * a0, gm_tjhr0bdm69ios a1);
__attribute__((aligned(4))) uint8_t gm_f_tail_is_value_u2qgdak(void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_try_untyped_8j8up35(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_try_untyped_fj0h8i5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_uninit_message_u2c3peu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void gm_f_unscope_type_params_bofhhep(void * a0, const void * a1);
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_untyped_op_7an9o22(gm_ts6oqppjh0ba3 a0);
__attribute__((aligned(4))) void gm_f_vector_parts_crrfopm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_when_expr_udsm5j5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void * gm_f_while_loop_86vcgbb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_with_expr_vi78dtj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
extern uint8_t gm_c3t36dlh4g5[16] __attribute__((aligned(8)));
extern uint8_t gm_cs7sucfm4lh[1] __attribute__((aligned(1)));
extern uint8_t gm_kff1sef8as8[40] __attribute__((aligned(8)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern uint8_t gm_kst89jsul35[40] __attribute__((aligned(8)));
extern const uint8_t gm_s069kf53uhd4o[45];
extern const uint8_t gm_s1apdqdolbffd[14];
extern const uint8_t gm_s1qrqfh656g4q[6];
extern const uint8_t gm_s3k1sno8a2ipv[70];
extern const uint8_t gm_s7b7j2m1f6fle[71];
extern const uint8_t gm_s846hbv2ad5li[17];
extern const uint8_t gm_s86s8nstj5qij[54];
extern const uint8_t gm_s993c5b6eq922[54];
extern const uint8_t gm_s9abd2e9it4et[67];
extern const uint8_t gm_sadg245agtuao[45];
extern const uint8_t gm_sb3sf0ef436fi[40];
extern const uint8_t gm_seiql9tkbkhim[52];
extern const uint8_t gm_ses9h0rg965i4[54];
extern const uint8_t gm_sf4qubhm4h2hm[32];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfp78bn17ei97[60];
extern const uint8_t gm_she92i1u1a4v5[30];
extern const uint8_t gm_shl6ef6if4a86[80];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_sjeqed5d3f5pb[26];
extern const uint8_t gm_sju4s3ndpnsge[107];
extern const uint8_t gm_sm9otrmuq5hp3[34];
extern const uint8_t gm_souep3pirutur[55];
extern const uint8_t gm_sp6l5tr58ip76[23];
extern const uint8_t gm_sqc0827akcmi8[40];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src276s8986o4r3[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sroje34o1kfta[38];
extern const uint8_t gm_ss6qrj79r47rb[70];
extern const uint8_t gm_sscfkpmei7e4o[29];
extern const uint8_t gm_su8f8u3vs6aep[110];
extern const uint8_t gm_sums36kmdot2i[109];
extern const uint8_t gm_sutvcnnben4aj[59];
extern const uint8_t gm_svfte0jrv51gc[30];
extern const gm_tmpl gm_tpl5b7905cihaqk;
extern const gm_tmpl gm_tpl97n87h3pcva1;
extern const gm_tmpl gm_tpl9dqq7pjdmqnl;
extern const gm_tmpl gm_tplamv2e4uailq7;
extern const gm_tmpl gm_tplcl8es85s6qrs;
extern const gm_tmpl gm_tplg500ggupdf4i;
extern const gm_tmpl gm_tplhatoh83mi4is;
extern const gm_tmpl gm_tpljpjg7sv41er0;
extern const gm_tmpl gm_tpljucl1tv02je2;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tplqrah664loq9e;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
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
    void * t7 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kst89jsul35)));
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
inline __attribute__((aligned(4))) void gm_f_clear_vns7pn2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_vns7pn2 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint32_t gm_f_depth_fr7pn6n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_depth_fr7pn6n F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 640) + 8));
    if (!((uint64_t)(t3) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src276s8986o4r3, 567, 40);
    uint32_t t4 = (uint32_t)t3;
    F.ret = t4;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3g747ka(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3g747ka F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6trg8r7 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7athnlt(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7athnlt F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atsvnjv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atsvnjv F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3p9jvl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_c3p9jvl F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_f6g91fe(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_f6g91fe F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 128)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fdfu2r0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fdfu2r0 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jvoelso(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jvoelso F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lgqbbc4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lgqbbc4 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_li9u7hg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_li9u7hg F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lio7tu0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lio7tu0 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lmbdkhb F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojer7i1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ojer7i1 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oldiiq9(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_oldiiq9 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p5lo8ed_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_p5lo8ed_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 384)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qlbp545(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qlbp545 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmcc4fe(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qmcc4fe F;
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_tcmn71c(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_tcmn71c F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u0hn964(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_u0hn964 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vefkkhp(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vefkkhp F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vhibpt8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vhibpt8 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 696, 10);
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
inline __attribute__((aligned(4))) void gm_f_enter_module_scope_011vo5a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_enter_module_scope_011vo5a F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 200u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t2) + 1688));
        gm_trqfvmjtt4sij t5 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 1728));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 0), t4);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 40), t5);
    }
    {
        void * t6 = gm_l0;
        gm_trqfvmjtt4sij t7;
        gm_f_list_1jabh22((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t6) + 1688), t7);
    }
    {
        void * t8 = gm_l0;
        gm_trqfvmjtt4sij t9;
        gm_f_list_0bj26n7((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t8) + 1728), t9);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 80);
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
inline __attribute__((aligned(4))) uint64_t gm_f_error_count_omtt6qd(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_error_count_omtt6qd F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 48));
    F.ret = t3;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_07fj847(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_07fj847 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sums36kmdot2i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(108));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhatoh83mi4is), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i45r57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9i45r57 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s86s8nstj5qij));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljucl1tv02je2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_biupho2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_biupho2 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svfte0jrv51gc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplamv2e4uailq7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cn0m7al(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cn0m7al F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfp78bn17ei97));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(59));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqrah664loq9e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_e79cvtl F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sig8ahbvm8eb8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll8q455cp9mhi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ggjb732(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ggjb732 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sutvcnnben4aj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg500ggupdf4i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n7840ue(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_n7840ue F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su8f8u3vs6aep));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(109));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9dqq7pjdmqnl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8e3d4v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p8e3d4v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9abd2e9it4et));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljpjg7sv41er0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_q32bjcv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_q32bjcv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3k1sno8a2ipv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl97n87h3pcva1), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r1s7qdu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r1s7qdu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf4qubhm4h2hm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcl8es85s6qrs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s8qs6vn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s8qs6vn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shl6ef6if4a86));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(79));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5b7905cihaqk), t3);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_espvf96 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_ovslcai(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tf5srh4mp4b3i t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 139, 5);
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 32) + 24));
    gm_tf5srh4mp4b3i t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_infer_table_6o0km8j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_infer_table_6o0km8j F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_e6ie1fq((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t3 = gm_f_empty_slice_d914i5u();
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t6igi6646q59o *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6igi6646q59o *)gm_out) + 40), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_bool_ajhjgeg(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_bool_ajhjgeg F;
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
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)4ULL)));
    gm_t53at80pfdus3 t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)4ULL));
    F.ret = t6;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unit_n83ttnb F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* elems */
    GM_STACK_CHECK_SHALLOW(&F, 125u);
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
            gm_f_kind_jcnt4hm((void *)&gm_l3, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)12ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_l2 = t8;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
gm_lb1:;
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
inline __attribute__((aligned(4))) void gm_f_leave_module_scope_4hp5mc4(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_leave_module_scope_4hp5mc4 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        memmove((((uint8_t *)t2) + 1688), ((uint8_t *)a1), 40);
    }
    {
        void * t3 = gm_l0;
        memmove((((uint8_t *)t3) + 1728), (((uint8_t *)a1) + 40), 40);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_0bj26n7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0bj26n7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qmcc4fe();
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
inline __attribute__((aligned(4))) void gm_f_list_0ouok33(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0ouok33 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_tcmn71c();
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
inline __attribute__((aligned(4))) void gm_f_list_1jabh22(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1jabh22 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_f6g91fe();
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
inline __attribute__((aligned(4))) void gm_f_list_5tqpoea(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5tqpoea F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vefkkhp();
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
inline __attribute__((aligned(4))) void gm_f_list_6dnse27(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6dnse27 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lgqbbc4();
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
inline __attribute__((aligned(4))) void gm_f_list_7ltkg0u(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7ltkg0u F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vhibpt8();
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
inline __attribute__((aligned(4))) void gm_f_list_88khgsi(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_88khgsi F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qm5tp1g();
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
inline __attribute__((aligned(4))) void gm_f_list_clrolmo(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_clrolmo F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_li9u7hg();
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
inline __attribute__((aligned(4))) void gm_f_list_d0n30gc(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_d0n30gc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_c3p9jvl();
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
inline __attribute__((aligned(4))) void gm_f_list_dktpmml(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_dktpmml F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_atsvnjv();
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
inline __attribute__((aligned(4))) void gm_f_list_e6ie1fq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_e6ie1fq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_oldiiq9();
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
inline __attribute__((aligned(4))) void gm_f_list_fs7kvfg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fs7kvfg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7athnlt();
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
inline __attribute__((aligned(4))) void gm_f_list_fu87ckm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fu87ckm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3g747ka();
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
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g3vmkan_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p5lo8ed_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj();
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
inline __attribute__((aligned(4))) void gm_f_list_lgereu6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lgereu6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_u0hn964();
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
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p0pjtrh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qlbp545();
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
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p9s2t99 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6trg8r7();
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
inline __attribute__((aligned(4))) void gm_f_list_rp32tbu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rp32tbu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jvoelso();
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
inline __attribute__((aligned(4))) void gm_f_list_t7903ef(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_t7903ef F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lio7tu0();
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
inline __attribute__((aligned(4))) void gm_f_list_taqq58r(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_taqq58r F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ojer7i1();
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
inline __attribute__((aligned(4))) void gm_f_list_tmk0paj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_tmk0paj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fdfu2r0();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb();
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lookup_59juqoo F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* module */
    gm_b16_8 gm_l2; /* name */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 200));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 200) + 8));
    uint64_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcc2qutubarto1, 547, 78);
    void * t6 = (void *)((((uint8_t *)t3) + (uintptr_t)t5 * 184) + 56);
    gm_b16_8 t7 = gm_l2;
    gm_tf5srh4mp4b3i t8 = gm_f_get_espvf96(t6, t7);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_never_ty_b949mgo(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_never_ty_b949mgo F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t53at80pfdus3 t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)5ULL));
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
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t13 = r11;
    if ((uintptr_t)t13 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t13, t9, gm_srcrgc9bkquf6nr, 148, 10);
    uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t13 * 4));
    gm_l2 = t14;
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_sub_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r20;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t18) gm_trap_slice(t23, t24, t18, gm_srcrgc9bkquf6nr, 149, 15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_8sodrk9(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_8sodrk9 F;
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t12 * 32), 32);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 149, 15);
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 40), 40);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 149, 15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f3uajlg_2(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_f3uajlg_2 F;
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
        memset(&(*(gm_ta7fvse6v13pf *)gm_out), 0, sizeof (*(gm_ta7fvse6v13pf *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 384), 384);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 384)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t13), t24);
    {
        gm_tjhr0bdm69ios t25 = GM_LD(gm_tjhr0bdm69ios, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out) + 385, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out) + 386, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out) + 388, 0);
        GM_ST(gm_tjhr0bdm69ios, ((uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out)), t25);
        ((uint8_t *)&(*(gm_ta7fvse6v13pf *)gm_out))[384] = 1;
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 48), 48);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 149, 15);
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
    void * t5 = (void *)(((uint8_t *)t4) + 56);
    gm_tqetrgo0q24b5 t6;
    gm_f_pop_dt2bd2s((void *)&t6, t5);
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 680);
    gm_t9805qtonbsag t9 = gm_f_pop_570g79n(t8);
    {
        {
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 720);
                gm_f_pop_8sodrk9((void *)&gm_l2, t11);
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
                void * t14 = GM_LD(void *, ((uint8_t *)t13));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_00ljs05(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_00ljs05 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lio7tu0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_efufsip((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0ie7e7i F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ojer7i1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_igbb8pf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8h1r7s6_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p5lo8ed_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r51vrc8_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 384), ((uint8_t *)a1), 384);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 384)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_am7bo0v(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_am7bo0v F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6trg8r7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8r12kcb((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)a1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)&F.l1), 80);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_f5fsh94 F;
    void * gm_l0; /* l */
    gm_t4lnf71mruqpt gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_qlbp545();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sqitcho((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lng5b06(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_lng5b06 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_u0hn964();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8mal8et((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)a1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nr0n00f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nr0n00f F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7athnlt();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5jip0id((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ola4v1l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ola4v1l F;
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
        gm_b16_8 t9 = gm_f_empty_slice_f6g91fe();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_78ppoki((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s39fiuo(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s39fiuo F;
    void * gm_l0; /* l */
    gm_t66j1im9ip128 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_li9u7hg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sh871mr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5jip0id(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5jip0id F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_78ppoki(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_78ppoki F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8mal8et(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8mal8et F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8r12kcb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8r12kcb F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_efufsip(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_efufsip F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_igbb8pf F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r51vrc8_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)384ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sh871mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sh871mr F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sqitcho F;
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
    void * t3 = (void *)(((uint8_t *)t2) + 1608);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1648);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1728);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1688);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void * gm_f_returning_tail_tdiblvs(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_returning_tail_tdiblvs F;
    void * gm_l0; /* s */
    void * gm_l1; /* block */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    void * t4 = gm_f_sink_return_fb9pjsf((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_scope_mark_i3b2mvo(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_scope_mark_i3b2mvo F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1608) + 8));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 1648) + 8));
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 1728) + 8));
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 1688) + 8));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 8), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 16), t7);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t66j1im9ip128 *)gm_out) + 24), t9);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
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
inline __attribute__((aligned(4))) void gm_f_swap_frame_4j63sdr(void *gm_out, void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_swap_frame_4j63sdr F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        gm_f_save_frame_8libfct((void *)&F.l2, t2);
    }
    {
        void * t3 = gm_l0;
        gm_f_load_frame_r6k3kmp(t3, &(*(gm_tjhr0bdm69ios *)((uint8_t *)a1)));
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 384);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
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
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_eoppkeo F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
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
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_unit_ohk62mc F;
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
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_unscope_type_params_bofhhep(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unscope_type_params_bofhhep F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* before */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_f_restore_scope_edqq1v8(t2, &(*(gm_t66j1im9ip128 *)((uint8_t *)a1)));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_r3r7qdh F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 132u);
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
    gm_b0_1 t6 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    gm_tl874t2atnlh3 t9 = gm_l1;
    void * t10 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t8, t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_t7lgvp9 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3t36dlh4g5));
    gm_b16_8 t5 = gm_l2;
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_e79cvtl((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b0_1 t9 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t2, t3, t8);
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
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_block_expected_bv4ukm2 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* value */
    gm_tkn42u7na3t81 gm_l3; /* expected */
    void * gm_l5; /* tail */
    uint8_t gm_l6; /* diverges */
    uint64_t gm_l8; /* n */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    void * gm_l12; /* s */
    gm_tbgd14esf0jvi gm_l14; /* c */
    void * gm_l16; /* v */
    void * gm_l17; /* fallback */
    gm_tl874t2atnlh3 gm_l18; /* rest_span */
    void * gm_l24; /* lowered */
    uint64_t gm_l25; /* mark */
    void * gm_l26; /* ex */
    gm_trl2khmuphncd gm_l27; /* x */
    void * gm_l28; /* e */
    gm_tmn7n0n9raou5 gm_l29; /* kind */
    void * gm_l30; /* inner */
    gm_t88rcucg1b7uk gm_l31; /* fallback_ty */
    uint64_t gm_l32; /* k */
    gm_tl874t2atnlh3 gm_l33; /* ospan */
    void * gm_l34; /* e */
    void * gm_l35; /* ex */
    void * gm_l37; /* ex */
    uint64_t gm_l38; /* mark */
    gm_trcmmd12cefb1 gm_l39; /* st */
    void * gm_l40; /* t */
    gm_t88rcucg1b7uk gm_l41; /* ty */
    GM_STACK_CHECK(&F, 3740u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk gm_l42;
    {
        void * t32 = gm_l0;
        gm_b0_1 t33 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t34;
        gm_f_list_ir0h3tc_2((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t34;
        gm_l5 = ((void *)0);
        gm_l6 = ((uint8_t)0);
        memset(&F.l7, 0, sizeof F.l7);
        void * t35 = gm_l1;
        uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t35) + 8) + 8));
        gm_l8 = t36;
        gm_l10 = ((uint64_t)0ULL);
        uint64_t t37 = gm_l8;
        gm_l9 = t37;
        {
            for (;;) {
                {
                    uint64_t t38 = gm_l10;
                    uint64_t t39 = gm_l9;
                    uint8_t t40 = (t38 < t39);
                    if (!t40) {
                        goto gm_lb1;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t41 = gm_l10;
                                        gm_l11 = t41;
                                        void * t42 = gm_l1;
                                        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 8));
                                        uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 8) + 8));
                                        uint64_t t45 = gm_l11;
                                        if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_src276s8986o4r3, 782, 15);
                                        void * t46 = (void *)(((uint8_t *)t43) + (uintptr_t)t45 * 144);
                                        gm_l12 = t46;
                                        uint8_t t47 = gm_l6;
                                        if (t47) {
                                            {
                                                void * t48 = gm_l12;
                                                gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 128));
                                                gm_b16_8 t50;
                                                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_s846hbv2ad5li));
                                                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(16));
                                                gm_t4gut2c9fj1kt t51;
                                                gm_f_error_s6hn871((void *)&t51, (void *)NULL, cx, NULL, t49, t50);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l13 = t51;
                                            }
                                            {
                                                {
                                                    uint8_t t52 = (uint8_t)((((uint8_t *)&F.l7))[32] != 0);
                                                    if (!t52) {
                                                        goto gm_lb7;
                                                    }
                                                    memmove(((uint8_t *)&gm_l14), ((uint8_t *)&F.l7), 32);
                                                    void * t53 = (void *)((uint8_t *)&F.l13);
                                                    gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l14));
                                                    gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 16));
                                                    gm_b0_1 t56 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t53, t54, t55);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb6;
                                                }
gm_lb7:;
                                            }
gm_lb6:;
                                            {
                                                void * t57 = gm_l0;
                                                void * t58 = GM_LD(void *, ((uint8_t *)t57));
                                                gm_b0_1 t59 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t58, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l13)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb1;
                                        }
                                        {
                                            {
                                                {
                                                    void * t60 = gm_l12;
                                                    uint8_t t61 = GM_LD(uint8_t, ((((uint8_t *)t60) + 8) + 0));
                                                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)5ULL));
                                                    if (!t62) {
                                                        goto gm_lb9;
                                                    }
                                                    memmove(((uint8_t *)&F.l15), ((((uint8_t *)t60) + 8) + 8), 64);
                                                    void * t63 = GM_LD(void *, (((((uint8_t *)t60) + 8) + 8) + 64));
                                                    gm_l16 = t63;
                                                    void * t64 = GM_LD(void *, (((((uint8_t *)t60) + 8) + 8) + 72));
                                                    gm_l17 = t64;
                                                }
                                                uint64_t t65 = gm_l11;
                                                uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
                                                if (o67) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 791, 29);
                                                uint64_t t68 = r66;
                                                uint64_t t69 = gm_l8;
                                                uint8_t t70 = (t68 < t69);
                                                if (t70) {
                                                    void * t71 = gm_l1;
                                                    void * t72 = GM_LD(void *, (((uint8_t *)t71) + 8));
                                                    uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t71) + 8) + 8));
                                                    uint64_t t74 = gm_l11;
                                                    uint64_t r75; bool o76 = __builtin_add_overflow(t74, ((uint64_t)1ULL), &r75);
                                                    if (o76) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 791, 49);
                                                    uint64_t t77 = r75;
                                                    if ((uintptr_t)t77 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t77, t73, gm_src276s8986o4r3, 791, 41);
                                                    gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t72) + (uintptr_t)t77 * 144) + 128));
                                                    void * t79 = gm_l1;
                                                    uint32_t t80 = GM_LD(uint32_t, (((uint8_t *)t79) + 24));
                                                    void * t81 = gm_l1;
                                                    uint32_t t82 = GM_LD(uint32_t, ((((uint8_t *)t81) + 24) + 8));
                                                    void * t83 = gm_l1;
                                                    uint32_t t84 = GM_LD(uint32_t, ((((uint8_t *)t83) + 24) + 8));
                                                    gm_tl874t2atnlh3 t85;
                                                    GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t80);
                                                    GM_ST(uint32_t, ((uint8_t *)&t85 + 4), t82);
                                                    GM_ST(uint32_t, ((uint8_t *)&t85 + 8), t84);
                                                    gm_tl874t2atnlh3 t86 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t78), GM_CONV(gm_cseahvg8v7p0vs, t85)));
                                                    gm_l18 = t86;
                                                } else {
                                                    void * t87 = gm_l12;
                                                    uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)t87) + 128));
                                                    void * t89 = gm_l12;
                                                    uint32_t t90 = GM_LD(uint32_t, ((((uint8_t *)t89) + 128) + 8));
                                                    void * t91 = gm_l12;
                                                    uint32_t t92 = GM_LD(uint32_t, ((((uint8_t *)t91) + 128) + 8));
                                                    gm_tl874t2atnlh3 t93;
                                                    GM_ST(uint32_t, ((uint8_t *)&t93 + 0), t88);
                                                    GM_ST(uint32_t, ((uint8_t *)&t93 + 4), t90);
                                                    GM_ST(uint32_t, ((uint8_t *)&t93 + 8), t92);
                                                    gm_l18 = t93;
                                                }
                                                {
                                                    void * t94 = gm_l1;
                                                    uint32_t t95 = GM_LD(uint32_t, ((uint8_t *)t94));
                                                    void * t96 = gm_l1;
                                                    void * t97 = GM_LD(void *, (((uint8_t *)t96) + 8));
                                                    uint64_t t98 = GM_LD(uint64_t, ((((uint8_t *)t96) + 8) + 8));
                                                    uint64_t t99 = gm_l11;
                                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                                                    if (o101) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 792, 56);
                                                    uint64_t t102 = r100;
                                                    uint64_t t103 = (uintptr_t)t102;
                                                    uint64_t t104 = (uintptr_t)t98;
                                                    if (t103 > t104 || t104 > (uintptr_t)t98) gm_trap_slice(t103, t104, t98, gm_src276s8986o4r3, 792, 48);
                                                    uint64_t t105 = ((uintptr_t)t98) - (uintptr_t)t102;
                                                    gm_b16_8 t106;
                                                    GM_ST(void *, (uint8_t *)&t106, (void *)(((uint8_t *)t97 + (uintptr_t)t102 * 144)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(t105));
                                                    gm_tl874t2atnlh3 t107 = gm_l18;
                                                    GM_ST(uint32_t, (uint8_t *)&F.l19 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&F.l19 + 36, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&F.l19 + 0), t95);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 8), t106);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l19 + 24), t107);
                                                }
                                                {
                                                    gm_trqfvmjtt4sij t108;
                                                    gm_f_list_ir0h3tc((void *)&t108, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l20 = t108;
                                                }
                                                {
                                                    void * t109 = (void *)((uint8_t *)&F.l20);
                                                    void * t110 = gm_l12;
                                                    uint32_t t111 = GM_LD(uint32_t, ((uint8_t *)t110));
                                                    void * t112 = gm_l17;
                                                    void * t113 = gm_l17;
                                                    gm_tl874t2atnlh3 t114 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t113) + 72));
                                                    gm_tfko9196qc8h2 t115;
                                                    memset(&t115, 0, sizeof t115);
                                                    GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)2ULL));
                                                    GM_ST(void *, ((uint8_t *)&t115 + 8), t112);
                                                    gm_tv13gn27706gj t116;
                                                    GM_ST(uint32_t, (uint8_t *)&t116 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t116 + 140, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t116 + 0), t111);
                                                    GM_ST(gm_tfko9196qc8h2, ((uint8_t *)&t116 + 8), t115);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t116 + 128), t114);
                                                    gm_b0_1 t117 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t109, &t116);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    void * t118 = gm_l1;
                                                    uint32_t t119 = GM_LD(uint32_t, ((uint8_t *)t118));
                                                    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                    void * t121 = gm_l17;
                                                    gm_tl874t2atnlh3 t122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t121) + 72));
                                                    GM_ST(uint32_t, (uint8_t *)&F.l21 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&F.l21 + 36, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&F.l21 + 0), t119);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&F.l21 + 8), t120);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l21 + 24), t122);
                                                }
                                                {
                                                    gm_trqfvmjtt4sij t123;
                                                    gm_f_list_v5d1o9b((void *)&t123, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l22 = t123;
                                                }
                                                {
                                                    void * t124 = (void *)((uint8_t *)&F.l22);
                                                    void * t125 = gm_l16;
                                                    gm_t0d02142k4tu8 t126 = GM_LD(gm_t0d02142k4tu8, ((uint8_t *)&F.l15));
                                                    gm_tuqaojgkqdcop t127;
                                                    GM_ST(gm_t0d02142k4tu8, ((uint8_t *)&t127 + 0), t126);
                                                    GM_ST(void *, ((uint8_t *)&t127 + 64), t125);
                                                    gm_tq5j0547p8452 t128;
                                                    GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_tuqaojgkqdcop, ((uint8_t *)&t128 + 8), t127);
                                                    gm_b0_1 t129 = gm_f_push_eb7kbhp((void *)NULL, cx, NULL, t124, &t128);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    gm_trqfvmjtt4sij t130;
                                                    gm_f_list_taqq58r((void *)&t130, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l23 = t130;
                                                }
                                                {
                                                    void * t131 = (void *)((uint8_t *)&F.l23);
                                                    gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                                                    gm_tl874t2atnlh3 t133 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l15) + 48));
                                                    void * t134 = gm_l16;
                                                    gm_tl874t2atnlh3 t135 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t134) + 72));
                                                    gm_tl874t2atnlh3 t136 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t133), GM_CONV(gm_cseahvg8v7p0vs, t135)));
                                                    gm_t08olq97rscn3 t137;
                                                    GM_ST(uint32_t, (uint8_t *)&t137 + 28, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t132);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t137 + 16), t136);
                                                    gm_t79rbdv4rafe5 t138 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l19));
                                                    gm_tcuumjkg5eni6 t139;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t139 + 0), t137);
                                                    GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t139 + 32), t138);
                                                    gm_b0_1 t140 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t131, &t139);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                                                    gm_t79rbdv4rafe5 t142 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l21));
                                                    gm_ttja7ii61nila t143;
                                                    GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t143 + 8), t142);
                                                    gm_t9t5bnrf784qu t144;
                                                    GM_ST(uint8_t, (uint8_t *)&t144 + 49, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t144 + 50, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t144 + 52, 0);
                                                    GM_ST(gm_ttja7ii61nila, ((uint8_t *)&t144), t143);
                                                    ((uint8_t *)&t144)[48] = 1;
                                                    void * t145 = gm_l12;
                                                    gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 128));
                                                    gm_t99g4dkn8rrfb t147;
                                                    GM_ST(uint32_t, (uint8_t *)&t147 + 84, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t141);
                                                    GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t147 + 16), t144);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t147 + 72), t146);
                                                    void * t148 = gm_f_new_ulodmu9((void *)NULL, cx, NULL, &t147, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kff1sef8as8)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l24 = t148;
                                                }
                                                void * t149 = gm_l0;
                                                uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)t149) + 1304) + 8));
                                                gm_l25 = t150;
                                                void * t151 = gm_l0;
                                                void * t152 = gm_l24;
                                                uint8_t t153 = gm_l2;
                                                gm_tkn42u7na3t81 t154 = gm_l3;
                                                void * t155 = gm_f_if_expr_tiak47t((void *)NULL, cx, NULL, t151, t152, t153, t154);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l26 = t155;
                                                uint8_t t156 = gm_l2;
                                                uint8_t t157 = (uint8_t)!t156;
                                                if (t157) {
                                                    void * t158 = gm_l0;
                                                    uint64_t t159 = gm_l25;
                                                    void * t160 = (void *)((uint8_t *)&F.l4);
                                                    gm_b0_1 t161 = gm_f_push_temps_upm64pn((void *)NULL, cx, NULL, t158, t159, t160);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    void * t162 = gm_l0;
                                                    void * t163 = GM_LD(void *, ((uint8_t *)t162));
                                                    void * t164 = (void *)(((uint8_t *)t163) + 8);
                                                    void * t165 = gm_l26;
                                                    gm_t88rcucg1b7uk t166 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t165));
                                                    gm_t53at80pfdus3 t167;
                                                    gm_f_kind_jcnt4hm((void *)&t167, t164, GM_CONV(gm_csguankko4lmhd, t166));
                                                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&t167) + 0));
                                                    uint8_t t169 = (uint8_t)((t168 == ((uint8_t)5ULL)));
                                                    gm_t53at80pfdus3 t170;
                                                    memset(&t170, 0, sizeof t170);
                                                    GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)5ULL));
                                                    gm_l6 = t169;
                                                }
                                                {
                                                    {
                                                        void * t171 = gm_l26;
                                                        uint8_t t172 = GM_LD(uint8_t, ((((uint8_t *)t171) + 8) + 0));
                                                        uint8_t t173 = (uint8_t)(t172 == ((uint8_t)46ULL));
                                                        if (!t173) {
                                                            goto gm_lb11;
                                                        }
                                                        memmove(((uint8_t *)&gm_l27), ((((uint8_t *)t171) + 8) + 8), 32);
                                                        {
                                                            {
                                                                uint8_t t174 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l27) + 24)) != 0);
                                                                if (!t174) {
                                                                    goto gm_lb13;
                                                                }
                                                                void * t175 = GM_LD(void *, (((uint8_t *)&gm_l27) + 24));
                                                                gm_l28 = t175;
                                                                {
                                                                    {
                                                                        void * t176 = gm_l28;
                                                                        uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t176) + 8) + 0));
                                                                        uint8_t t178 = (uint8_t)(t177 == ((uint8_t)31ULL));
                                                                        if (!t178) {
                                                                            goto gm_lb15;
                                                                        }
                                                                        gm_tmn7n0n9raou5 t179 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t176) + 8) + 8));
                                                                        gm_l29 = t179;
                                                                        void * t180 = GM_LD(void *, (((((uint8_t *)t176) + 8) + 8) + 8));
                                                                        gm_l30 = t180;
                                                                        gm_tmn7n0n9raou5 t181 = gm_l29;
                                                                        uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&t181) + 0));
                                                                        uint8_t t183 = (uint8_t)((t182 == ((uint8_t)7ULL)));
                                                                        if (!t183) {
                                                                            goto gm_lb15;
                                                                        }
                                                                        void * t184 = gm_l30;
                                                                        gm_t88rcucg1b7uk t185 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t184));
                                                                        gm_tmn7n0n9raou5 t186;
                                                                        GM_ST(uint8_t, (uint8_t *)&t186 + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t186 + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t186 + 4, 0);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)7ULL));
                                                                        gm_l31 = t185;
                                                                        goto gm_lb14;
                                                                    }
gm_lb15:;
                                                                    void * t187 = gm_l28;
                                                                    gm_t88rcucg1b7uk t188 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t187));
                                                                    gm_l31 = t188;
                                                                }
gm_lb14:;
                                                                {
                                                                    {
                                                                        {
                                                                            void * t189 = gm_l0;
                                                                            void * t190 = GM_LD(void *, ((uint8_t *)t189));
                                                                            void * t191 = (void *)(((uint8_t *)t190) + 8);
                                                                            gm_t88rcucg1b7uk t192 = gm_l31;
                                                                            gm_t53at80pfdus3 t193;
                                                                            gm_f_kind_jcnt4hm((void *)&t193, t191, GM_CONV(gm_csguankko4lmhd, t192));
                                                                            uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&t193) + 0));
                                                                            uint8_t t195 = (uint8_t)(!(t194 == ((uint8_t)5ULL)));
                                                                            if (!t195) {
                                                                                goto gm_lb17;
                                                                            }
                                                                        }
                                                                        void * t196 = gm_l0;
                                                                        void * t197 = GM_LD(void *, ((uint8_t *)t196));
                                                                        void * t198 = (void *)(((uint8_t *)t197) + 8);
                                                                        void * t199 = gm_l28;
                                                                        gm_t88rcucg1b7uk t200 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t199));
                                                                        uint8_t t201 = gm_f_is_error_8k27gd1(t198, GM_CONV(gm_csguankko4lmhd, t200));
                                                                        uint8_t t202 = (uint8_t)!t201;
                                                                        if (!t202) {
                                                                            goto gm_lb17;
                                                                        }
                                                                        gm_l32 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t203 = gm_l32;
                                                                                void * t204 = gm_l0;
                                                                                uint64_t t205 = GM_LD(uint64_t, ((((uint8_t *)t204) + 304) + 8));
                                                                                uint8_t t206 = (t203 < t205);
                                                                                if (!t206) {
                                                                                    goto gm_lb18;
                                                                                }
                                                                                {
                                                                                    {
                                                                                        {
                                                                                            void * t207 = gm_l0;
                                                                                            void * t208 = GM_LD(void *, (((uint8_t *)t207) + 304));
                                                                                            uint64_t t209 = GM_LD(uint64_t, ((((uint8_t *)t207) + 304) + 8));
                                                                                            uint64_t t210 = gm_l32;
                                                                                            if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_src276s8986o4r3, 813, 60);
                                                                                            uint8_t t211 = GM_LD(uint8_t, ((((uint8_t *)t208) + (uintptr_t)t210 * 48) + 0));
                                                                                            uint8_t t212 = (uint8_t)(t211 == ((uint8_t)0ULL));
                                                                                            if (!t212) {
                                                                                                goto gm_lb22;
                                                                                            }
                                                                                            gm_tl874t2atnlh3 t213 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t208) + (uintptr_t)t210 * 48) + 8) + 4));
                                                                                            gm_l33 = t213;
                                                                                            gm_tl874t2atnlh3 t214 = gm_l33;
                                                                                            void * t215 = gm_l17;
                                                                                            gm_tl874t2atnlh3 t216 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t215) + 72));
                                                                                            uint8_t t217 = (gm_eqff85ac10o3(((uint8_t *)&t214), ((uint8_t *)&t216)));
                                                                                            if (!t217) {
                                                                                                goto gm_lb22;
                                                                                            }
                                                                                            void * t218 = gm_l0;
                                                                                            void * t219 = (void *)(((uint8_t *)t218) + 304);
                                                                                            uint64_t t220 = gm_l32;
                                                                                            gm_tpm220j5qhjke t221;
                                                                                            gm_f_remove_te9updc((void *)&t221, t219, t220);
                                                                                            goto gm_lb21;
                                                                                        }
gm_lb22:;
                                                                                        uint64_t t222 = gm_l32;
                                                                                        uint64_t r223; bool o224 = __builtin_add_overflow(t222, ((uint64_t)1ULL), &r223);
                                                                                        if (o224) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 816, 33);
                                                                                        uint64_t t225 = r223;
                                                                                        gm_l32 = t225;
                                                                                    }
gm_lb21:;
                                                                                }
gm_lb20:;
                                                                            }
                                                                        }
gm_lb18:;
                                                                        void * t226 = gm_l0;
                                                                        void * t227 = gm_l17;
                                                                        gm_tl874t2atnlh3 t228 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t227) + 72));
                                                                        gm_b16_8 t229;
                                                                        GM_ST(void *, (uint8_t *)&t229, (void *)(gm_sju4s3ndpnsge));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(106));
                                                                        gm_b0_1 t230 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t226, t228, t229);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l6 = ((uint8_t)1);
                                                                        goto gm_lb16;
                                                                    }
gm_lb17:;
                                                                }
gm_lb16:;
                                                                goto gm_lb12;
                                                            }
gm_lb13:;
                                                        }
gm_lb12:;
                                                        goto gm_lb10;
                                                    }
gm_lb11:;
                                                }
gm_lb10:;
                                                uint8_t t231 = gm_l2;
                                                if (t231) {
                                                    void * t232 = gm_l26;
                                                    gm_l5 = t232;
                                                } else {
                                                    void * t233 = (void *)((uint8_t *)&F.l4);
                                                    void * t234 = gm_l26;
                                                    gm_trcmmd12cefb1 t235;
                                                    GM_ST(uint8_t, (uint8_t *)&t235 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t235 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t235 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t235 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t235 + 24, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t235 + 0), ((uint8_t)4ULL));
                                                    GM_ST(void *, ((uint8_t *)&t235 + 8), t234);
                                                    gm_b0_1 t236 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t233, &t235);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb1;
                                            }
gm_lb9:;
                                        }
gm_lb8:;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t237 = gm_l11;
                                                uint64_t r238; bool o239 = __builtin_add_overflow(t237, ((uint64_t)1ULL), &r238);
                                                if (o239) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 827, 12);
                                                uint64_t t240 = r238;
                                                uint64_t t241 = gm_l8;
                                                uint8_t t242 = ((t240 == t241));
                                                if (!t242) {
                                                    goto gm_lb24;
                                                }
                                                uint8_t t243 = gm_l2;
                                                if (!t243) {
                                                    goto gm_lb24;
                                                }
                                                {
                                                    {
                                                        void * t244 = gm_l12;
                                                        uint8_t t245 = GM_LD(uint8_t, ((((uint8_t *)t244) + 8) + 0));
                                                        uint8_t t246 = (uint8_t)(t245 == ((uint8_t)2ULL));
                                                        if (!t246) {
                                                            goto gm_lb26;
                                                        }
                                                        void * t247 = GM_LD(void *, ((((uint8_t *)t244) + 8) + 8));
                                                        gm_l34 = t247;
                                                        void * t248 = gm_l0;
                                                        void * t249 = gm_l34;
                                                        gm_tkn42u7na3t81 t250 = gm_l3;
                                                        void * t251 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t248, t249, t250);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l35 = t251;
                                                        {
                                                            void * t252 = gm_l0;
                                                            void * t253 = GM_LD(void *, ((uint8_t *)t252));
                                                            void * t254 = (void *)(((uint8_t *)t253) + 8);
                                                            void * t255 = gm_l35;
                                                            gm_t88rcucg1b7uk t256 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t255));
                                                            gm_t53at80pfdus3 t257;
                                                            gm_f_kind_jcnt4hm((void *)&t257, t254, GM_CONV(gm_csguankko4lmhd, t256));
                                                            uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&t257) + 0));
                                                            uint8_t t259 = (uint8_t)((t258 == ((uint8_t)5ULL)));
                                                            gm_t53at80pfdus3 t260;
                                                            memset(&t260, 0, sizeof t260);
                                                            GM_ST(uint8_t, ((uint8_t *)&t260 + 0), ((uint8_t)5ULL));
                                                            gm_l6 = t259;
                                                        }
                                                        void * t261 = gm_l35;
                                                        gm_l5 = t261;
                                                        goto gm_lb1;
                                                    }
gm_lb26:;
                                                }
gm_lb25:;
                                                {
                                                    {
                                                        {
                                                            void * t262 = gm_l12;
                                                            uint8_t t263 = GM_LD(uint8_t, ((((uint8_t *)t262) + 8) + 0));
                                                            uint8_t t264 = (uint8_t)(t263 == ((uint8_t)6ULL));
                                                            if (!t264) {
                                                                goto gm_lb28;
                                                            }
                                                            memmove(((uint8_t *)&F.l36), ((((uint8_t *)t262) + 8) + 8), 40);
                                                        }
                                                        void * t265 = gm_l0;
                                                        void * t266 = (void *)((uint8_t *)&F.l36);
                                                        gm_tkn42u7na3t81 t267 = gm_l3;
                                                        void * t268 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t265, t266, ((uint8_t)1), t267);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l37 = t268;
                                                        {
                                                            void * t269 = gm_l0;
                                                            void * t270 = GM_LD(void *, ((uint8_t *)t269));
                                                            void * t271 = (void *)(((uint8_t *)t270) + 8);
                                                            void * t272 = gm_l37;
                                                            gm_t88rcucg1b7uk t273 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t272));
                                                            gm_t53at80pfdus3 t274;
                                                            gm_f_kind_jcnt4hm((void *)&t274, t271, GM_CONV(gm_csguankko4lmhd, t273));
                                                            uint8_t t275 = GM_LD(uint8_t, (((uint8_t *)&t274) + 0));
                                                            uint8_t t276 = (uint8_t)((t275 == ((uint8_t)5ULL)));
                                                            gm_t53at80pfdus3 t277;
                                                            memset(&t277, 0, sizeof t277);
                                                            GM_ST(uint8_t, ((uint8_t *)&t277 + 0), ((uint8_t)5ULL));
                                                            gm_l6 = t276;
                                                        }
                                                        void * t278 = gm_l37;
                                                        gm_l5 = t278;
                                                        goto gm_lb1;
                                                    }
gm_lb28:;
                                                }
gm_lb27:;
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                        }
gm_lb23:;
                                        void * t279 = gm_l0;
                                        uint64_t t280 = GM_LD(uint64_t, ((((uint8_t *)t279) + 1304) + 8));
                                        gm_l38 = t280;
                                    }
                                    {
                                        void * t281 = gm_l0;
                                        void * t282 = gm_l12;
                                        gm_f_stmt_4145gsn((void *)&gm_l39, (void *)NULL, cx, NULL, t281, t282);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t283 = gm_l0;
                                        uint64_t t284 = gm_l38;
                                        void * t285 = (void *)((uint8_t *)&F.l4);
                                        gm_b0_1 t286 = gm_f_push_temps_upm64pn((void *)NULL, cx, NULL, t283, t284, t285);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t287 = gm_l0;
                                        void * t288 = GM_LD(void *, ((uint8_t *)t287));
                                        uint8_t t289 = gm_f_stmt_diverges_en1hv79(t288, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l39)));
                                        gm_l6 = t289;
                                        uint8_t t290 = gm_l6;
                                        if (t290) {
                                            void * t291 = gm_l0;
                                            void * t292 = GM_LD(void *, ((uint8_t *)t291));
                                            gm_trcmmd12cefb1 t293 = GM_LD(gm_trcmmd12cefb1, ((uint8_t *)&gm_l39));
                                            gm_f_stmt_never_cause_r2lf089((void *)&F.l7, t292, &t293);
                                        }
                                        void * t294 = (void *)((uint8_t *)&F.l4);
                                        gm_b0_1 t295 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t294, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l39)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb4;
                                    }
                                }
gm_lb5:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 781, 5);
                            }
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    uint64_t t296 = gm_l10;
                    uint64_t r297; bool o298 = __builtin_add_overflow(t296, ((uint64_t)1ULL), &r297);
                    uint64_t t299 = r297;
                    gm_l10 = t299;
                }
            }
        }
gm_lb1:;
    }
    {
        void * t300 = gm_l0;
        uint64_t t301 = GM_LD(uint64_t, ((((uint8_t *)t300) + 1144) + 8));
        uint8_t t302 = (t301 > ((uint64_t)0ULL));
        if (t302) {
            void * t303 = gm_l0;
            gm_b0_1 t304 = gm_f_check_pending_handlers_o_sunakri((void *)NULL, cx, NULL, t303);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t305 = gm_l0;
        gm_f_pop_scope_g5j7o4e(t305);
        {
            {
                uint8_t t306 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t306) {
                    goto gm_lb30;
                }
                void * t307 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l40 = t307;
                void * t308 = gm_l40;
                gm_t88rcucg1b7uk t309 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t308));
                gm_l41 = t309;
                goto gm_lb29;
            }
gm_lb30:;
            uint8_t t310 = gm_l6;
            if (t310) {
                void * t311 = gm_l0;
                void * t312 = GM_LD(void *, ((uint8_t *)t311));
                void * t313 = (void *)(((uint8_t *)t312) + 8);
                gm_t88rcucg1b7uk t314 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t313);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l42 = t314;
            } else {
                void * t315 = gm_l0;
                void * t316 = GM_LD(void *, ((uint8_t *)t315));
                void * t317 = (void *)(((uint8_t *)t316) + 8);
                gm_t88rcucg1b7uk t318 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t317);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l42 = t318;
            }
            gm_t88rcucg1b7uk t319 = gm_l42;
            gm_l41 = t319;
        }
gm_lb29:;
        gm_t88rcucg1b7uk t320 = gm_l41;
        gm_b16_8 t321 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t322 = gm_l5;
        void * t323 = gm_l1;
        gm_tl874t2atnlh3 t324 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t323) + 24));
        void * t325 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t320, t321, t322, t324);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t325;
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
extern __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
extern __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void * gm_f_body_block_p8u6v23(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_body_block_p8u6v23 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    GM_STACK_CHECK(&F, 125u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l2;
    uint8_t t6 = gm_f_is_unit_n83ttnb(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = gm_l1;
        void * t9 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t7, t8, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = gm_l1;
    gm_t88rcucg1b7uk t12 = gm_l2;
    gm_tkn42u7na3t81 t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    void * t14 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t10, t11, ((uint8_t)1), t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_bodies_qrmq5ll(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_bodies_qrmq5ll F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* i */
    gm_tf5srh4mp4b3i gm_l2; /* next */
    uint64_t gm_l3; /* k */
    gm_t5r2drn9pjqkt gm_l4; /* body */
    GM_STACK_CHECK(&F, 280u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t8 = gm_l0;
                uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 424) + 8));
                gm_l1 = t9;
                gm_tf5srh4mp4b3i t10;
                memset(&t10, 0, sizeof t10);
                gm_l2 = t10;
                {
                    for (;;) {
                        uint64_t t11 = gm_l1;
                        uint8_t t12 = (t11 > ((uint64_t)0ULL));
                        if (!t12) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t13 = gm_l1;
                            uint64_t r14; bool o15 = __builtin_sub_overflow(t13, ((uint64_t)1ULL), &r14);
                            if (o15) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 364, 13);
                            uint64_t t16 = r14;
                            gm_l1 = t16;
                            void * t17 = gm_l0;
                            void * t18 = GM_LD(void *, ((uint8_t *)t17));
                            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 200));
                            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 200) + 8));
                            void * t21 = gm_l0;
                            void * t22 = GM_LD(void *, (((uint8_t *)t21) + 424));
                            uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 424) + 8));
                            uint64_t t24 = gm_l1;
                            if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_src276s8986o4r3, 365, 32);
                            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t22) + (uintptr_t)t24 * 24) + 8));
                            if ((uintptr_t)t25 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t25, t20, gm_src276s8986o4r3, 365, 20);
                            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t19) + (uintptr_t)t25 * 184) + 112));
                            uint8_t t27 = (uint8_t)!t26;
                            if (t27) {
                                uint64_t t28 = gm_l1;
                                gm_tf5srh4mp4b3i t29;
                                GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t29 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t29), t28);
                                ((uint8_t *)&t29)[8] = 1;
                                gm_l2 = t29;
                                goto gm_lb4;
                            }
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
                if (t30) {
                    uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
                    gm_l3 = t31;
                } else {
                    goto gm_lb1;
                }
                void * t32 = gm_l0;
                void * t33 = (void *)(((uint8_t *)t32) + 424);
                uint64_t t34 = gm_l3;
                gm_f_remove_d75fgh2((void *)&gm_l4, t33, t34);
                void * t35 = gm_l0;
                uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                void * t38 = GM_LD(void *, (((uint8_t *)&gm_l4) + 16));
                gm_b0_1 t39 = gm_f_check_fn_body_kc8b374((void *)NULL, cx, NULL, t35, t36, t37, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_check_fn_body_kc8b374(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3) {
    struct gm_fr_check_fn_body_kc8b374 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* fn_id */
    uint64_t gm_l2; /* module */
    void * gm_l3; /* lit */
    gm_t66j1im9ip128 gm_l5; /* scope_len */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint32_t gm_l9; /* g */
    uint8_t gm_l12; /* no_needs */
    gm_b16_8 gm_l13; /* e */
    uint32_t gm_l14; /* hi */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint32_t gm_l22; /* id */
    void * gm_l23; /* body */
    GM_STACK_CHECK(&F, 2880u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l24;
    uint8_t gm_l25;
    {
        {
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 344));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 344) + 8));
            uint32_t t30 = gm_l1;
            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src276s8986o4r3, 378, 12);
            memmove(((uint8_t *)&F.l4), (((uint8_t *)t28) + (uintptr_t)t30 * 200), 200);
        }
        {
            void * t31 = gm_l0;
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            gm_f_scope_type_params_2di4dm5((void *)&gm_l5, (void *)NULL, cx, NULL, t31, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_trqfvmjtt4sij t34;
            gm_f_list_go2qg0b((void *)&t34, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l6 = t34;
        }
        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 80));
        gm_l7 = t35;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t36 = gm_l8;
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t38 = (t36 < t37);
                if (!t38) {
                    goto gm_lb2;
                }
                {
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t41 = gm_l8;
                    {
                        {
                            uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)t39) + (uintptr_t)t41 * 4));
                            gm_l9 = t42;
                            void * t43 = gm_l0;
                            uint32_t t44 = gm_l9;
                            gm_t9qkh0rsooc8d t45;
                            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)2ULL));
                            uint8_t t46 = gm_f_param_has_2r09oc7(t43, t44, t45);
                            if (t46) {
                                void * t47 = (void *)((uint8_t *)&F.l6);
                                uint32_t t48 = gm_l9;
                                gm_b0_1 t49 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 382, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t50 = gm_l8;
                uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
                uint64_t t53 = r51;
                gm_l8 = t53;
            }
        }
gm_lb2:;
        void * t54 = gm_l0;
        void * t55 = (void *)(((uint8_t *)t54) + 2248);
        uint32_t t56 = gm_l1;
        gm_b0_1 t57 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t58 = gm_l0;
            gm_f_enter_module_scope_011vo5a((void *)&F.l10, (void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_ld26_1;
            }
        }
        {
            void * t59 = gm_l0;
            uint64_t t60 = gm_l2;
            gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
            gm_tnpifv20irnph t62 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l4) + 64));
            gm_tadioo4aimqh5 t63;
            gm_f_fn_cx_hgvq15e((void *)&t63, (void *)NULL, cx, NULL, t59, t60, t61, t62);
            if (gm_unw.kind) {
                goto gm_ld26_2;
            }
            F.l11 = t63;
        }
        uint32_t t64 = gm_l1;
        gm_t9805qtonbsag t65;
        GM_ST(uint8_t, (uint8_t *)&t65 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t65 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t65), t64);
        ((uint8_t *)&t65)[4] = 1;
        GM_ST(gm_t9805qtonbsag, (((uint8_t *)&F.l11) + 464), t65);
        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        GM_ST(gm_b16_8, ((((uint8_t *)&F.l11) + 96) + 40), t66);
        gm_l12 = ((uint8_t)0);
        {
            {
                void * t67 = gm_l3;
                uint8_t t68 = (uint8_t)(((((uint8_t *)t67) + 32))[16] != 0);
                if (!t68) {
                    goto gm_lb8;
                }
                gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)t67) + 32));
                gm_l13 = t69;
                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t71 = ((t70 == ((uint64_t)0ULL)));
                gm_l12 = t71;
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
        uint8_t t72 = gm_l12;
        uint8_t t73 = (uint8_t)!t72;
        if (t73) {
            void * t74 = gm_l3;
            uint32_t t75 = GM_LD(uint32_t, ((((uint8_t *)t74) + 56) + 8));
            gm_l14 = t75;
            void * t76 = gm_l3;
            uint32_t t77 = GM_LD(uint32_t, (((uint8_t *)t76) + 56));
            uint32_t t78 = gm_l14;
            uint32_t t79 = gm_l14;
            gm_tl874t2atnlh3 t80;
            GM_ST(uint32_t, ((uint8_t *)&t80 + 0), t77);
            GM_ST(uint32_t, ((uint8_t *)&t80 + 4), t78);
            GM_ST(uint32_t, ((uint8_t *)&t80 + 8), t79);
            void * t81 = gm_l3;
            {
                {
                    uint8_t t82 = (uint8_t)(((((uint8_t *)t81) + 32))[16] != 0);
                    if (t82) {
                        goto gm_lb10;
                    }
                    gm_l24 = ((uint8_t)0);
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    gm_l24 = ((uint8_t)1);
                    goto gm_lb9;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 397, 102);
            }
gm_lb9:;
            uint8_t t83 = gm_l24;
            gm_toceffb697p0u t84;
            GM_ST(uint8_t, (uint8_t *)&t84 + 13, 0);
            GM_ST(uint16_t, (uint8_t *)&t84 + 14, 0);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t84 + 0), t80);
            GM_ST(uint8_t, ((uint8_t *)&t84 + 12), t83);
            gm_trj4m8pa99qp7 t85;
            GM_ST(uint8_t, (uint8_t *)&t85 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t85 + 18, 0);
            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t85), t84);
            ((uint8_t *)&t85)[16] = 1;
            GM_ST(gm_trj4m8pa99qp7, (((uint8_t *)&F.l11) + 472), t85);
        }
        void * t86 = gm_l0;
        gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)t86) + 2400));
        gm_l15 = t87;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t88 = gm_l16;
                uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t90 = (t88 < t89);
                if (!t90) {
                    goto gm_lb12;
                }
                {
                    void * t91 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t93 = gm_l16;
                    {
                        {
                            memmove(((uint8_t *)&F.l17), (((uint8_t *)t91) + (uintptr_t)t93 * 40), 40);
                            uint32_t t94 = GM_LD(uint32_t, ((uint8_t *)&F.l17));
                            uint32_t t95 = gm_l1;
                            uint8_t t96 = ((t94 == t95));
                            if (t96) {
                                void * t97 = (void *)((uint8_t *)&F.l11);
                                gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)&F.l17) + 8));
                                uint32_t t99 = gm_l1;
                                gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l17) + 8) + 16));
                                gm_ta6d02vm4prht t101;
                                memset(&t101, 0, sizeof t101);
                                GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)3ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t101 + 8), t99);
                                gm_b0_1 t102 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t97, t98, &t101, t100);
                                if (gm_unw.kind) {
                                    goto gm_ld26_2;
                                }
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 400, 5);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t103 = gm_l16;
                uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                uint64_t t106 = r104;
                gm_l16 = t106;
            }
        }
gm_lb12:;
        {
            gm_trqfvmjtt4sij t107;
            gm_f_list_go2qg0b((void *)&t107, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld26_2;
            }
            F.l18 = t107;
        }
        gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
        gm_l19 = t108;
        gm_l20 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t109 = gm_l20;
                uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                uint8_t t111 = (t109 < t110);
                if (!t111) {
                    goto gm_lb17;
                }
                {
                    void * t112 = GM_LD(void *, ((uint8_t *)&gm_l19));
                    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint64_t t114 = gm_l20;
                    {
                        {
                            memmove(((uint8_t *)&F.l21), (((uint8_t *)t112) + (uintptr_t)t114 * 56), 56);
                            {
                                {
                                    uint8_t t115 = (uint8_t)(((((uint8_t *)&F.l21) + 40))[4] != 0);
                                    if (t115) {
                                        goto gm_lb23;
                                    }
                                    gm_l25 = ((uint8_t)0);
                                    goto gm_lb22;
                                }
gm_lb23:;
                                {
                                    gm_l25 = ((uint8_t)1);
                                    goto gm_lb22;
                                }
gm_lb24:;
                                gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 405, 12);
                            }
gm_lb22:;
                            uint8_t t116 = gm_l25;
                            if (t116) {
                                goto gm_lb19;
                            }
                            void * t117 = (void *)((uint8_t *)&F.l11);
                            gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                            gm_t88rcucg1b7uk t119 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l21) + 16));
                            gm_tl874t2atnlh3 t120 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l21) + 20));
                            uint32_t t121 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t117, t118, t119, ((uint8_t)0), t120);
                            if (gm_unw.kind) {
                                goto gm_ld26_2;
                            }
                            gm_l22 = t121;
                            void * t122 = GM_LD(void *, (((uint8_t *)&F.l11) + 16));
                            uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)&F.l11) + 16) + 8));
                            uint32_t t124 = gm_l22;
                            if ((uintptr_t)t124 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t124, t123, gm_src276s8986o4r3, 407, 9);
                            gm_t9qkh0rsooc8d t125;
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t122) + (uintptr_t)t124 * 40) + 36), t125);
                            gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                            gm_b16_8 t127;
                            GM_ST(void *, (uint8_t *)&t127, (void *)(gm_sfdbfrv46lihd));
                            GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(1));
                            uint8_t t128 = (!gm_eq0iqiubfm7e(((uint8_t *)&t126), ((uint8_t *)&t127)));
                            if (t128) {
                                void * t129 = (void *)((uint8_t *)&F.l11);
                                gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                uint32_t t131 = gm_l22;
                                gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l21) + 20));
                                gm_ta6d02vm4prht t133;
                                memset(&t133, 0, sizeof t133);
                                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t133 + 8), t131);
                                gm_b0_1 t134 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t129, t130, &t133, t132);
                                if (gm_unw.kind) {
                                    goto gm_ld26_2;
                                }
                            }
                            void * t135 = (void *)((uint8_t *)&F.l18);
                            uint32_t t136 = gm_l22;
                            gm_b0_1 t137 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t135, t136);
                            if (gm_unw.kind) {
                                goto gm_ld26_2;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 404, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t138 = gm_l20;
                uint64_t r139; bool o140 = __builtin_add_overflow(t138, ((uint64_t)1ULL), &r139);
                uint64_t t141 = r139;
                gm_l20 = t141;
            }
        }
gm_lb17:;
        void * t142 = (void *)((uint8_t *)&F.l11);
        void * t143 = gm_l3;
        void * t144 = (void *)(((uint8_t *)t143) + 88);
        void * t145 = gm_f_fn_body_37q3l3a((void *)NULL, cx, NULL, t142, t144);
        if (gm_unw.kind) {
            goto gm_ld26_2;
        }
        gm_l23 = t145;
        void * t146 = (void *)((uint8_t *)&F.l11);
        void * t147 = gm_l23;
        gm_b0_1 t148 = gm_f_finish_m8t0599((void *)NULL, cx, NULL, t146, t147);
        if (gm_unw.kind) {
            goto gm_ld26_2;
        }
        {
            void * t149 = gm_l0;
            gm_f_unscope_type_params_bofhhep(t149, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l5)));
        }
        {
            void * t150 = gm_l0;
            void * t151 = GM_LD(void *, (((uint8_t *)t150) + 384));
            uint64_t t152 = GM_LD(uint64_t, ((((uint8_t *)t150) + 384) + 8));
            uint32_t t153 = gm_l1;
            if ((uintptr_t)t153 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t153, t152, gm_src276s8986o4r3, 414, 5);
            gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
            gm_b16_8 t155 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 16));
            void * t156 = gm_l23;
            gm_t9805qtonbsag t157;
            memset(&t157, 0, sizeof t157);
            gm_t9qkh0rsooc8d t158;
            GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)0ULL));
            gm_tdgfduqjheqdm t159;
            GM_ST(uint8_t, (uint8_t *)&t159 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t159 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t159 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t159 + 57, 0);
            GM_ST(uint16_t, (uint8_t *)&t159 + 58, 0);
            GM_ST(uint32_t, (uint8_t *)&t159 + 60, 0);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t159 + 0), t158);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 8), t154);
            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 24), t155);
            GM_ST(void *, ((uint8_t *)&t159 + 40), t156);
            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t159 + 48), t157);
            GM_ST(uint8_t, ((uint8_t *)&t159 + 56), ((uint8_t)0));
            GM_ST(gm_tdgfduqjheqdm, (((uint8_t *)t151) + (uintptr_t)t153 * 64), t159);
        }
    }
    {
        void * t160 = gm_l0;
        gm_f_leave_module_scope_4hp5mc4(t160, &(*(gm_td7pkamr64l0c *)((uint8_t *)&F.l10)));
    }
    {
        void * t161 = gm_l0;
        void * t162 = (void *)(((uint8_t *)t161) + 2248);
        gm_t9805qtonbsag t163 = gm_f_pop_570g79n(t162);
    }
    goto gm_ls164;
gm_ld26_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t165 = gm_l0;
        gm_f_leave_module_scope_4hp5mc4(t165, &(*(gm_td7pkamr64l0c *)((uint8_t *)&F.l10)));
        gm_unw = gm_saved;
    }
gm_ld26_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t166 = gm_l0;
        void * t167 = (void *)(((uint8_t *)t166) + 2248);
        gm_t9805qtonbsag t168 = gm_f_pop_570g79n(t167);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls164:;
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
__attribute__((aligned(4))) void * gm_f_cleanup_alloc_with_n7elj1r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_cleanup_alloc_with_n7elj1r F;
    void * gm_l0; /* cx */
    void * gm_l1; /* x */
    void * gm_l2; /* s */
    uint64_t gm_l3; /* prelude */
    uint64_t gm_l4; /* d */
    uint32_t gm_l5; /* f */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    void * gm_l7; /* value */
    uint32_t gm_l9; /* label */
    GM_STACK_CHECK(&F, 1040u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tp38dar543rag gm_l11;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    gm_l2 = t5;
    void * t6 = gm_l2;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    uint8_t t8 = (uint8_t)(((((uint8_t *)t7) + 320))[8] != 0);
    if (t8) {
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 320));
        gm_l3 = t9;
    } else {
        void * t10 = gm_l1;
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l2;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    uint64_t t13 = gm_l3;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s1apdqdolbffd));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(13));
    gm_tf5srh4mp4b3i t15 = gm_f_lookup_59juqoo(t12, t13, t14);
    gm_l10 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
    if (t16) {
        uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
        gm_l4 = t17;
    } else {
        void * t18 = gm_l1;
        F.ret = t18;
        goto gm_fret;
    }
    {
        {
            {
                void * t19 = gm_l2;
                uint64_t t20 = gm_l4;
                gm_f_resolve_decl_pus042v((void *)&gm_l11, (void *)NULL, cx, NULL, t19, t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)5ULL));
            if (!t22) {
                goto gm_lb2;
            }
            uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
            gm_l5 = t23;
            void * t24 = gm_l2;
            void * t25 = GM_LD(void *, (((uint8_t *)t24) + 344));
            uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 344) + 8));
            uint32_t t27 = gm_l5;
            if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src276s8986o4r3, 938, 11);
            gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t25) + (uintptr_t)t27 * 200) + 56));
            gm_l6 = t28;
            {
                gm_t88rcucg1b7uk t29 = gm_l6;
                uint32_t t30 = gm_l5;
                gm_tsth9qu1dv0g3 t31;
                memset(&t31, 0, sizeof t31);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 8), t30);
                gm_b16_8 t32 = gm_f_empty_slice_g3tddrb_2();
                gm_to76jli3bqddq t33;
                GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_b16_8, ((uint8_t *)&t33 + 40), t32);
                void * t34 = gm_l1;
                gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t34) + 72));
                gm_tmun1frmr8p8u t36;
                GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)33ULL));
                GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t36 + 8), t33);
                void * t37 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t29, &t36, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t37;
            }
            {
                gm_trqfvmjtt4sij t38;
                gm_f_list_p0pjtrh((void *)&t38, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t38;
            }
            {
                void * t39 = (void *)((uint8_t *)&F.l8);
                void * t40 = gm_l2;
                gm_t88rcucg1b7uk t41 = gm_l6;
                gm_b16_8 t42 = gm_f_handlers_of_type_5gareb4((void *)NULL, cx, NULL, t40, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t43 = gm_l7;
                gm_tpe1hv3fekn05 t44;
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t42);
                GM_ST(void *, ((uint8_t *)&t44 + 16), t43);
                gm_t4lnf71mruqpt t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t45 + 8), t44);
                gm_b0_1 t46 = gm_f_push_f5fsh94((void *)NULL, cx, NULL, t39, &t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t47 = gm_l0;
                gm_th2lqbo77pvsc t48;
                memset(&t48, 0, sizeof t48);
                gm_tkn42u7na3t81 t49;
                memset(&t49, 0, sizeof t49);
                gm_t1qr0p6kln6tf t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)2ULL));
                GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t50 + 4), t49);
                uint32_t t51 = gm_f_new_label_3207tcb((void *)NULL, cx, NULL, t47, &t48, ((uint8_t)0), t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t51;
            }
            {
                void * t52 = gm_l0;
                void * t53 = (void *)(((uint8_t *)t52) + 216);
                gm_te5gbhu3us3k4 t54;
                gm_f_pop_ruvva9t((void *)&t54, t53);
            }
            {
                void * t55 = gm_l1;
                gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t55));
                uint32_t t57 = gm_l9;
                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                void * t59 = gm_l1;
                gm_t710lsrq1m8gk t60;
                GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 0), t57);
                GM_ST(gm_b16_8, ((uint8_t *)&t60 + 8), t58);
                GM_ST(void *, ((uint8_t *)&t60 + 24), ((void *)0));
                GM_ST(void *, ((uint8_t *)&t60 + 32), t59);
                void * t61 = gm_l1;
                gm_tl874t2atnlh3 t62 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t61) + 72));
                gm_tmun1frmr8p8u t63;
                GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t63 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)58ULL));
                GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t63 + 8), t60);
                void * t64 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t56, &t63, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t64;
                goto gm_fret;
            }
        }
gm_lb2:;
        void * t65 = gm_l1;
        F.ret = t65;
        goto gm_fret;
        F.ret = ((void *)0);
        goto gm_fret;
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
inline __attribute__((aligned(4))) void * gm_f_coerce_tail_eflm79r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coerce_tail_eflm79r F;
    void * gm_l0; /* cx */
    void * gm_l1; /* block */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l3; /* tb */
    void * gm_l4; /* t */
    GM_STACK_CHECK(&F, 199u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)45ULL));
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = GM_LD(void *, ((((uint8_t *)t4) + 8) + 8));
            gm_l3 = t7;
            void * t8 = gm_l3;
            uint8_t t9 = (uint8_t)(GM_LD(void *, (((uint8_t *)t8) + 16)) != 0);
            if (t9) {
                void * t10 = GM_LD(void *, (((uint8_t *)t8) + 16));
                gm_l4 = t10;
            } else {
                void * t11 = gm_l0;
                void * t12 = gm_l1;
                gm_t88rcucg1b7uk t13 = gm_l2;
                void * t14 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t11, t12, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t14;
                goto gm_fret;
            }
            void * t15 = gm_l3;
            void * t16 = gm_l0;
            void * t17 = gm_l4;
            gm_t88rcucg1b7uk t18 = gm_l2;
            void * t19 = gm_f_coerce_tail_eflm79r((void *)NULL, cx, NULL, t16, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(void *, (((uint8_t *)t15) + 16), t19);
            void * t20 = gm_l1;
            gm_t88rcucg1b7uk t21 = gm_l2;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t20), t21);
            void * t22 = gm_l1;
            F.ret = t22;
            goto gm_fret;
        }
gm_lb2:;
        void * t23 = gm_l0;
        void * t24 = gm_l1;
        gm_t88rcucg1b7uk t25 = gm_l2;
        void * t26 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t23, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t26;
        goto gm_fret;
        F.ret = ((void *)0);
        goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cond_99ajlhk(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_cond_99ajlhk F;
    void * gm_l0; /* cx */
    void * gm_l1; /* c */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l6; /* e */
    void * gm_l7; /* ex */
    void * gm_l9; /* value */
    GM_STACK_CHECK(&F, 425u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t10;
    gm_f_list_v5d1o9b_2((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t10;
    void * t11 = gm_l1;
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    gm_l3 = t12;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l4;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t18 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t16) + (uintptr_t)t18 * 80), 80);
                        {
                            {
                                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                                if (!t20) {
                                    goto gm_lb7;
                                }
                                void * t21 = GM_LD(void *, (((uint8_t *)&F.l5) + 8));
                                gm_l6 = t21;
                                void * t22 = gm_l0;
                                void * t23 = gm_l6;
                                void * t24 = gm_l0;
                                void * t25 = GM_LD(void *, ((uint8_t *)t24));
                                void * t26 = (void *)(((uint8_t *)t25) + 8);
                                gm_t88rcucg1b7uk t27 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t26);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tkn42u7na3t81 t28;
                                GM_ST(uint8_t, (uint8_t *)&t28 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t28 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28), t27);
                                ((uint8_t *)&t28)[4] = 1;
                                void * t29 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t22, t23, t28);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l7 = t29;
                                void * t30 = (void *)((uint8_t *)&F.l2);
                                void * t31 = gm_l0;
                                void * t32 = gm_l7;
                                void * t33 = gm_f_expect_bool_cdo5g1q((void *)NULL, cx, NULL, t31, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tlr9dp305htm7 t34;
                                GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t34 + 16, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
                                GM_ST(void *, ((uint8_t *)&t34 + 8), t33);
                                gm_b0_1 t35 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t30, &t34);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                                if (!t37) {
                                    goto gm_lb8;
                                }
                                {
                                    memmove(((uint8_t *)&F.l8), (((uint8_t *)&F.l5) + 8), 64);
                                }
                                void * t38 = GM_LD(void *, ((((uint8_t *)&F.l5) + 8) + 64));
                                gm_l9 = t38;
                                {
                                    void * t39 = (void *)((uint8_t *)&F.l2);
                                    void * t40 = gm_l0;
                                    void * t41 = (void *)((uint8_t *)&F.l8);
                                    void * t42 = gm_l9;
                                    gm_tlr9dp305htm7 t43;
                                    gm_f_binding_cond_v86td9t((void *)&t43, (void *)NULL, cx, NULL, t40, t41, t42);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t44 = gm_f_push_eb7kbhp_2((void *)NULL, cx, NULL, t39, &t43);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 1002, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 1001, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l4;
            uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
            uint64_t t48 = r46;
            gm_l4 = t48;
        }
    }
gm_lb1:;
    gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    F.ret = t49;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_declare_3l5mhoj F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    gm_tl874t2atnlh3 gm_l9; /* <tmp> */
    uint32_t gm_l10; /* id */
    GM_STACK_CHECK(&F, 1971u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    uint8_t gm_l11;
    gm_trf21hcupcc4r gm_l12;
    gm_b16_8 t12 = gm_l1;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sfdbfrv46lihd));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(1));
    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
    if (t14) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t15 = gm_l0;
        gm_b16_8 t16 = gm_l1;
        gm_f_lookup_local_6f38t7p((void *)&gm_l12, t15, t16);
    }
    {
        {
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l12))[112] != 0);
            if (t17) {
                goto gm_lb2;
            }
            gm_l11 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l11 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 517, 8);
    }
gm_lb1:;
    uint8_t t18 = gm_l11;
    if (t18) {
        void * t19 = gm_l0;
        gm_tl874t2atnlh3 t20 = gm_l3;
        gm_b16_8 t21 = gm_l1;
        gm_tnpifv20irnph t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
        gm_b16_8 t23 = gm_f_format_q32bjcv((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        gm_b0_1 t25 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t19, t20, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        {
            {
                {
                    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t27 = (uint8_t)(!(t26 == ((uint8_t)2ULL)));
                    if (!t27) {
                        goto gm_lb5;
                    }
                }
                void * t28 = gm_l0;
                void * t29 = GM_LD(void *, ((uint8_t *)t28));
                void * t30 = gm_l0;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
                gm_b16_8 t32 = gm_l1;
                uint8_t t33 = gm_f_names_type_rjdgib9((void *)NULL, cx, NULL, t29, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (!t33) {
                    goto gm_lb5;
                }
                void * t34 = gm_l0;
                gm_tl874t2atnlh3 t35 = gm_l3;
                gm_b16_8 t36 = gm_l1;
                gm_tnpifv20irnph t37;
                GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
                gm_b16_8 t38 = gm_f_format_p8e3d4v((void *)NULL, cx, NULL, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
                gm_b0_1 t40 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t34, t35, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb4;
            }
gm_lb5:;
            gm_b16_8 t41 = gm_l1;
            uint8_t t42 = gm_f_is_reserved_type_name_tuq4qsj(t41);
            if (t42) {
                void * t43 = gm_l0;
                gm_tl874t2atnlh3 t44 = gm_l3;
                gm_b16_8 t45 = gm_l1;
                gm_tnpifv20irnph t46;
                GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t45);
                gm_b16_8 t47 = gm_f_format_9i45r57((void *)NULL, cx, NULL, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
                gm_b0_1 t49 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t43, t44, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
gm_lb4:;
    }
    {
        {
            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)1ULL));
            if (!t51) {
                goto gm_lb7;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)&F.l2) + 8), 104);
            }
            {
                void * t52 = gm_l0;
                void * t53 = GM_LD(void *, ((uint8_t *)t52));
                void * t54 = (void *)(((uint8_t *)t53) + 1688);
                gm_b16_8 t55 = gm_l1;
                gm_tkhefsnf04npe t56 = GM_LD(gm_tkhefsnf04npe, ((uint8_t *)&F.l4));
                gm_t8nnd8bi0pgta t57;
                GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tkhefsnf04npe, ((uint8_t *)&t57 + 8), t56);
                gm_toaan3pr4sgk3 t58;
                GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t55);
                GM_ST(gm_t8nnd8bi0pgta, ((uint8_t *)&t58 + 16), t57);
                gm_b0_1 t59 = gm_f_push_ola4v1l((void *)NULL, cx, NULL, t54, &t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)4ULL));
            if (!t61) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l2) + 8), 40);
            }
            {
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, ((uint8_t *)t62));
                void * t64 = (void *)(((uint8_t *)t63) + 1688);
                gm_b16_8 t65 = gm_l1;
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l5), 40);
                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l6));
                gm_l7 = t66;
                gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 8));
                gm_l8 = t67;
                gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 24));
                gm_l9 = t68;
                gm_t88rcucg1b7uk t69 = gm_l7;
                gm_b16_8 t70 = gm_l8;
                gm_tl874t2atnlh3 t71 = gm_l9;
                gm_ts78ca2amthgu t72;
                GM_ST(uint32_t, (uint8_t *)&t72 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t72 + 0), t69);
                GM_ST(gm_b16_8, ((uint8_t *)&t72 + 8), t70);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t72 + 24), t71);
                gm_t8nnd8bi0pgta t73;
                memset(&t73, 0, sizeof t73);
                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)1ULL));
                GM_ST(gm_ts78ca2amthgu, ((uint8_t *)&t73 + 8), t72);
                gm_toaan3pr4sgk3 t74;
                GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t65);
                GM_ST(gm_t8nnd8bi0pgta, ((uint8_t *)&t74 + 16), t73);
                gm_b0_1 t75 = gm_f_push_ola4v1l((void *)NULL, cx, NULL, t64, &t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb8:;
        {
            uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)0ULL));
            if (!t77) {
                goto gm_lb9;
            }
            uint32_t t78 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 8));
            gm_l10 = t78;
            {
                void * t79 = gm_l0;
                void * t80 = GM_LD(void *, ((uint8_t *)t79));
                void * t81 = (void *)(((uint8_t *)t80) + 1688);
                gm_b16_8 t82 = gm_l1;
                void * t83 = gm_l0;
                void * t84 = GM_LD(void *, (((uint8_t *)t83) + 16));
                uint64_t t85 = GM_LD(uint64_t, ((((uint8_t *)t83) + 16) + 8));
                uint32_t t86 = gm_l10;
                if ((uintptr_t)t86 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t86, t85, gm_src276s8986o4r3, 529, 83);
                uint8_t t87 = GM_LD(uint8_t, ((((uint8_t *)t84) + (uintptr_t)t86 * 40) + 20));
                gm_t8nnd8bi0pgta t88;
                memset(&t88, 0, sizeof t88);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)2ULL));
                GM_ST(uint8_t, ((uint8_t *)&t88 + 8), t87);
                gm_toaan3pr4sgk3 t89;
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t82);
                GM_ST(gm_t8nnd8bi0pgta, ((uint8_t *)&t89 + 16), t88);
                gm_b0_1 t90 = gm_f_push_ola4v1l((void *)NULL, cx, NULL, t81, &t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb6;
        }
gm_lb9:;
        {
            goto gm_lb6;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 526, 5);
    }
gm_lb6:;
    {
        void * t91 = gm_l0;
        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 56));
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 56) + 8));
        void * t94 = gm_l0;
        uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)t94) + 56) + 8));
        uint64_t r96; bool o97 = __builtin_sub_overflow(t95, ((uint64_t)1ULL), &r96);
        if (o97) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 532, 15);
        uint64_t t98 = r96;
        if ((uintptr_t)t98 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t98, t93, gm_src276s8986o4r3, 532, 5);
        void * t99 = (void *)(((uint8_t *)t92) + (uintptr_t)t98 * 40);
        gm_b16_8 t100 = gm_l1;
        gm_ta6d02vm4prht t101 = GM_LD(gm_ta6d02vm4prht, ((uint8_t *)&F.l2));
        gm_tqkeps5cs504c t102;
        GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t100);
        GM_ST(gm_ta6d02vm4prht, ((uint8_t *)&t102 + 16), t101);
        gm_b0_1 t103 = gm_f_push_nr0n00f((void *)NULL, cx, NULL, t99, &t102);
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
inline __attribute__((aligned(4))) void * gm_f_declare_temps_a7fc14v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_declare_temps_a7fc14v F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* mark */
    void * gm_l2; /* e */
    GM_STACK_CHECK(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1304) + 8));
    uint64_t t4 = gm_l1;
    uint8_t t5 = (t3 <= t4);
    if (t5) {
        void * t6 = gm_l2;
        F.ret = t6;
        goto gm_fret;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_ir0h3tc_2((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    void * t8 = gm_l0;
    uint64_t t9 = gm_l1;
    void * t10 = (void *)((uint8_t *)&F.l3);
    gm_b0_1 t11 = gm_f_push_temps_upm64pn((void *)NULL, cx, NULL, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = gm_l2;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    void * t15 = gm_l2;
    void * t16 = gm_l2;
    gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t16) + 72));
    void * t18 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t13, t14, t15, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_defer_stmt_hm15mru(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2) {
    struct gm_fr_defer_stmt_hm15mru F;
    void * gm_l0; /* cx */
    uint8_t gm_l1; /* is_err */
    void * gm_l2; /* body */
    uint8_t gm_l3; /* was */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* performed_base */
    gm_trcmmd12cefb1 gm_l6; /* inner */
    uint8_t gm_l7; /* allocates */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint8_t gm_l12; /* exits */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* e */
    void * gm_l18; /* x */
    GM_STACK_CHECK(&F, 893u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t17) + 584));
    gm_l3 = t18;
    void * t19 = gm_l0;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 592));
    gm_l4 = t20;
    void * t21 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t21) + 584), ((uint8_t)1));
    void * t22 = gm_l0;
    void * t23 = gm_l0;
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 216) + 8));
    GM_ST(uint64_t, (((uint8_t *)t22) + 592), t24);
    void * t25 = gm_l0;
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 176) + 8));
    gm_l5 = t26;
    void * t27 = gm_l0;
    gm_b0_1 t28 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t29 = gm_l0;
        void * t30 = gm_l2;
        gm_f_stmt_4145gsn((void *)&gm_l6, (void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t31 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t31);
    gm_l7 = ((uint8_t)0);
    uint64_t t32 = gm_l5;
    gm_l9 = t32;
    void * t33 = gm_l0;
    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t33) + 176) + 8));
    gm_l8 = t34;
    {
        for (;;) {
            uint64_t t35 = gm_l9;
            uint64_t t36 = gm_l8;
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t38 = gm_l9;
                        gm_l10 = t38;
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 176));
                        uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 176) + 8));
                        uint64_t t42 = gm_l10;
                        if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_src276s8986o4r3, 903, 14);
                        memmove(((uint8_t *)&F.l11), (((uint8_t *)t40) + (uintptr_t)t42 * 40), 40);
                        gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 24));
                        void * t44 = gm_l0;
                        gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 600));
                        uint8_t t46 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t45) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t45))) + i * 12, ((uint8_t *)&t43))) { t46 = 1; break; }
                        uint8_t t47 = (uint8_t)(t46);
                        if (t47) {
                            goto gm_lb3;
                        }
                        {
                            {
                                void * t48 = gm_l0;
                                void * t49 = GM_LD(void *, ((uint8_t *)t48));
                                uint32_t t50 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                uint8_t t51 = gm_f_is_ambient_m41pl1e(t49, t50);
                                if (!t51) {
                                    goto gm_lb7;
                                }
                                void * t52 = gm_l0;
                                void * t53 = GM_LD(void *, ((uint8_t *)t52));
                                void * t54 = (void *)(((uint8_t *)t53) + 8);
                                uint32_t t55 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                gm_b16_8 t56 = gm_f_effect_name_prpp0ip(t54, t55);
                                gm_b16_8 t57;
                                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s1qrqfh656g4q));
                                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(5));
                                uint8_t t58 = (gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t57)));
                                if (!t58) {
                                    goto gm_lb7;
                                }
                                gm_l7 = ((uint8_t)1);
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        gm_l12 = ((uint8_t)0);
                        void * t59 = gm_l0;
                        void * t60 = GM_LD(void *, ((uint8_t *)t59));
                        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 1048));
                        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 1048) + 8));
                        uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                        if ((uintptr_t)t63 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t63, t62, gm_src276s8986o4r3, 910, 18);
                        gm_b16_8 t64 = GM_LD(gm_b16_8, ((((uint8_t *)t61) + (uintptr_t)t63 * 56) + 40));
                        gm_l13 = t64;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t65 = gm_l14;
                                uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t67 = (t65 < t66);
                                if (!t67) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t68 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t70 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t68) + (uintptr_t)t70 * 56), 56);
                                            gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l15) + 16));
                                            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&t71) + 0));
                                            uint8_t t73 = (uint8_t)(!(t72 == ((uint8_t)0ULL)));
                                            gm_t9qkh0rsooc8d t74;
                                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                                            if (t73) {
                                                gm_l12 = ((uint8_t)1);
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 910, 9);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t75 = gm_l14;
                                uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                                uint64_t t78 = r76;
                                gm_l14 = t78;
                            }
                        }
gm_lb8:;
                        uint8_t t79 = gm_l12;
                        if (t79) {
                            void * t80 = gm_l0;
                            gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 24));
                            void * t82 = gm_l0;
                            void * t83 = GM_LD(void *, ((uint8_t *)t82));
                            void * t84 = (void *)(((uint8_t *)t83) + 8);
                            void * t85 = (void *)((uint8_t *)&F.l11);
                            gm_b16_8 t86 = gm_f_show_ref_aqt1t7c((void *)NULL, cx, NULL, t84, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t87;
                            GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t86);
                            gm_b16_8 t88 = gm_f_format_n7840ue((void *)NULL, cx, NULL, t87);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                            gm_b0_1 t90 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t80, t81, t89);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 902, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t91 = gm_l9;
            uint64_t r92; bool o93 = __builtin_add_overflow(t91, ((uint64_t)1ULL), &r92);
            uint64_t t94 = r92;
            gm_l9 = t94;
        }
    }
gm_lb1:;
    void * t95 = gm_l0;
    uint8_t t96 = gm_l3;
    GM_ST(uint8_t, (((uint8_t *)t95) + 584), t96);
    void * t97 = gm_l0;
    uint64_t t98 = gm_l4;
    GM_ST(uint64_t, (((uint8_t *)t97) + 592), t98);
    {
        {
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)4ULL));
            if (!t100) {
                goto gm_lb14;
            }
            void * t101 = GM_LD(void *, (((uint8_t *)&gm_l6) + 8));
            gm_l16 = t101;
            void * t102 = gm_l16;
            gm_l18 = t102;
            goto gm_lb13;
        }
gm_lb14:;
        {
            {
                gm_trqfvmjtt4sij t103;
                gm_f_list_ir0h3tc_2((void *)&t103, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l17 = t103;
            }
            {
                void * t104 = (void *)((uint8_t *)&F.l17);
                gm_b0_1 t105 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t104, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l6)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t106 = gm_l0;
            void * t107 = GM_LD(void *, ((uint8_t *)t106));
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
            void * t109 = gm_l2;
            gm_tl874t2atnlh3 t110 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t109) + 128));
            void * t111 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t107, t108, t110);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l18 = t111;
            goto gm_lb13;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 919, 10);
    }
gm_lb13:;
    void * t112 = gm_l18;
    gm_l18 = t112;
    uint8_t t113 = gm_l7;
    if (t113) {
        void * t114 = gm_l0;
        void * t115 = gm_l18;
        void * t116 = gm_f_cleanup_alloc_with_n7elj1r((void *)NULL, cx, NULL, t114, t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t116;
    }
    {
        uint8_t t117 = gm_l1;
        void * t118 = gm_l18;
        gm_tgtub0v94d5u5 t119;
        GM_ST(uint8_t, (uint8_t *)&t119 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t119 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t119 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t119 + 0), t117);
        GM_ST(void *, ((uint8_t *)&t119 + 8), t118);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)5ULL));
        GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t119);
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
extern __attribute__((aligned(4))) uint32_t gm_f_depth_fr7pn6n(void * a0);
inline __attribute__((aligned(4))) void gm_f_early_fallback_error_4lq49mb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_early_fallback_error_4lq49mb F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* settled_at */
    gm_b16_8 gm_l4; /* t */
    GM_STACK_CHECK(&F, 424u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_b16_8 t4 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    {
        gm_tl874t2atnlh3 t5 = gm_l1;
        gm_b16_8 t6 = gm_l4;
        gm_tnpifv20irnph t7;
        GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_07fj847((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_t4gut2c9fj1kt t10;
        gm_f_error_s6hn871((void *)&t10, (void *)NULL, cx, NULL, t5, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t10;
    }
    void * t11 = (void *)((uint8_t *)&F.l5);
    gm_tl874t2atnlh3 t12 = gm_l3;
    gm_b16_8 t13 = gm_l4;
    gm_tnpifv20irnph t14;
    GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t13);
    gm_b16_8 t15 = gm_f_format_r1s7qdu((void *)NULL, cx, NULL, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t11, t12, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l5), 184);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_enter_fn_vo5kel1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3) {
    struct gm_fr_enter_fn_vo5kel1 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* fn_id */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    gm_tnpifv20irnph gm_l3; /* declared */
    GM_STACK_CHECK(&F, 928u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 640);
        void * t4 = gm_l0;
        gm_tjhr0bdm69ios t5;
        gm_f_save_frame_8libfct((void *)&t5, t4);
        gm_b0_1 t6 = gm_f_push_8h1r7s6_2((void *)NULL, cx, NULL, t3, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t7 = gm_l0;
        gm_trqfvmjtt4sij t8;
        gm_f_list_go2qg0b((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t7) + 1304), t8);
    }
    {
        void * t9 = gm_l0;
        gm_trqfvmjtt4sij t10;
        gm_f_list_084fcd6((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t9) + 1104), t10);
    }
    {
        void * t11 = gm_l0;
        gm_t403eokj7ifg9 t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(gm_t403eokj7ifg9, (((uint8_t *)t11) + 864), t12);
    }
    void * t13 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t13) + 808), ((uint8_t)0));
    void * t14 = gm_l0;
    gm_tkn42u7na3t81 t15;
    memset(&t15, 0, sizeof t15);
    GM_ST(gm_tkn42u7na3t81, (((uint8_t *)t14) + 812), t15);
    {
        void * t16 = gm_l0;
        gm_trqfvmjtt4sij t17;
        gm_f_list_p9s2t99((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t16) + 16), t17);
    }
    void * t18 = gm_l0;
    gm_t88rcucg1b7uk t19 = gm_l2;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t18) + 152), t19);
    void * t20 = gm_l0;
    gm_tnpifv20irnph t21 = gm_l3;
    GM_ST(gm_tnpifv20irnph, (((uint8_t *)t20) + 160), t21);
    {
        void * t22 = gm_l0;
        gm_trqfvmjtt4sij t23;
        gm_f_list_7ltkg0u((void *)&t23, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t22) + 176), t23);
    }
    {
        void * t24 = gm_l0;
        gm_trqfvmjtt4sij t25;
        gm_f_list_lgereu6((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t24) + 216), t25);
    }
    void * t26 = gm_l0;
    GM_ST(uint32_t, (((uint8_t *)t26) + 256), ((uint32_t)0ULL));
    void * t27 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t27) + 584), ((uint8_t)0));
    void * t28 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t28) + 592), ((uint64_t)0ULL));
    void * t29 = gm_l0;
    uint32_t t30 = gm_l1;
    gm_t9805qtonbsag t31;
    GM_ST(uint8_t, (uint8_t *)&t31 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t31 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t31), t30);
    ((uint8_t *)&t31)[4] = 1;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t29) + 464), t31);
    void * t32 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t32) + 760), ((uint8_t)0));
    void * t33 = gm_l0;
    gm_b0_1 t34 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t33);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void gm_f_exit_fn_kj6vbu8(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_exit_fn_kj6vbu8 F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 547u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_ta7fvse6v13pf gm_l3;
    void * t2 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t2);
    {
        void * t3 = gm_l0;
        void * t4 = (void *)(((uint8_t *)t3) + 640);
        gm_f_pop_f3uajlg_2((void *)&gm_l3, t4);
    }
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[384] != 0);
    if (t5) {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l3), 384);
    } else {
        void * t6 = gm_l0;
        gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 16));
        void * t8 = gm_l0;
        gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 176));
        void * t10 = gm_l0;
        uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 760));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tk9n3vlila9qg *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tk9n3vlila9qg *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tk9n3vlila9qg *)gm_out) + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tk9n3vlila9qg *)gm_out) + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tk9n3vlila9qg *)gm_out) + 16), t9);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tk9n3vlila9qg *)gm_out) + 32), t11);
        goto gm_fdone;
    }
    {
        void * t12 = gm_l0;
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 16));
        void * t14 = gm_l0;
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 176));
        void * t16 = gm_l0;
        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t16) + 760));
        GM_ST(uint8_t, (uint8_t *)&F.l2 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l2 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l2 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 16), t15);
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 32), t17);
    }
    {
        void * t18 = gm_l0;
        gm_f_load_frame_r6k3kmp(t18, &(*(gm_tjhr0bdm69ios *)((uint8_t *)&F.l1)));
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tk9n3vlila9qg gm_f_exit_fn_kj6vbu8_c(void * a0) { gm_tk9n3vlila9qg gm_r; gm_f_exit_fn_kj6vbu8(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) void * gm_f_expect_bool_cdo5g1q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expect_bool_cdo5g1q F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l3; /* t */
    uint8_t gm_l4; /* mask */
    gm_tlcm4lvu3g1a8 gm_l5; /* p */
    gm_b16_8 gm_l6; /* hint */
    GM_STACK_CHECK(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tb7u19loo3j87 gm_l7;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    void * t9 = gm_l1;
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
    gm_f_kind_jcnt4hm((void *)&F.l2, t8, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            {
                uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                uint8_t t12 = (uint8_t)(!(t11 == ((uint8_t)4ULL)));
                if (!t12) {
                    goto gm_lb2;
                }
            }
            {
                uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                uint8_t t14 = (uint8_t)(!(t13 == ((uint8_t)5ULL)));
                if (!t14) {
                    goto gm_lb2;
                }
            }
            {
                uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                uint8_t t16 = (uint8_t)(!(t15 == ((uint8_t)26ULL)));
                if (!t16) {
                    goto gm_lb2;
                }
            }
            void * t17 = gm_l0;
            void * t18 = (void *)(((uint8_t *)t17) + 96);
            void * t19 = gm_l0;
            void * t20 = GM_LD(void *, ((uint8_t *)t19));
            void * t21 = gm_l1;
            gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
            gm_t88rcucg1b7uk t23 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t18, t20, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t23;
            gm_l4 = ((uint8_t)0);
            {
                {
                    void * t24 = gm_l0;
                    void * t25 = GM_LD(void *, ((uint8_t *)t24));
                    void * t26 = (void *)(((uint8_t *)t25) + 8);
                    gm_t88rcucg1b7uk t27 = gm_l3;
                    gm_f_vector_parts_crrfopm((void *)&gm_l7, t26, GM_CONV(gm_csguankko4lmhd, t27));
                    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
                    if (!t28) {
                        goto gm_lb4;
                    }
                    gm_tlcm4lvu3g1a8 t29 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l7));
                    gm_l5 = t29;
                    void * t30 = gm_l0;
                    void * t31 = GM_LD(void *, ((uint8_t *)t30));
                    void * t32 = (void *)(((uint8_t *)t31) + 8);
                    gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t34 = gm_f_is_bool_ajhjgeg(t32, GM_CONV(gm_csguankko4lmhd, t33));
                    gm_l4 = t34;
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            uint8_t t35 = gm_l4;
            if (t35) {
                gm_b16_8 t36;
                GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s069kf53uhd4o));
                GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(44));
                gm_l6 = t36;
            } else {
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_she92i1u1a4v5));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(29));
                gm_l6 = t37;
            }
            {
                void * t38 = gm_l0;
                void * t39 = gm_l1;
                gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
                void * t41 = gm_l0;
                gm_t88rcucg1b7uk t42 = gm_l3;
                gm_b16_8 t43 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t41, t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t44 = gm_l6;
                gm_t6j6smj7qoctu t45;
                GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t43);
                GM_ST(gm_b16_8, ((uint8_t *)&t45 + 16), t44);
                gm_b16_8 t46 = gm_f_format_biupho2((void *)NULL, cx, NULL, &t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
                gm_b0_1 t48 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t38, t40, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t49 = gm_l1;
    F.ret = t49;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_finish_block_body_4vol3tv(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_finish_block_body_4vol3tv F;
    void * gm_l0; /* cx */
    void * gm_l1; /* block */
    void * gm_l2; /* b */
    gm_t88rcucg1b7uk gm_l3; /* ret */
    void * gm_l4; /* tys */
    GM_STACK_CHECK(&F, 572u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t5) + 152));
    gm_l3 = t6;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_l4 = t9;
    void * t10 = gm_l4;
    gm_t88rcucg1b7uk t11 = gm_l3;
    uint8_t t12 = gm_f_is_unit_n83ttnb(t10, GM_CONV(gm_csguankko4lmhd, t11));
    if (t12) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t13 = gm_l4;
        void * t14 = gm_l1;
        gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
        gm_t53at80pfdus3 t16;
        gm_f_kind_jcnt4hm((void *)&t16, t13, GM_CONV(gm_csguankko4lmhd, t15));
        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&t16) + 0));
        uint8_t t18 = (uint8_t)((t17 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t19;
        memset(&t19, 0, sizeof t19);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)5ULL));
        gm_l6 = t18;
    }
    uint8_t t20 = gm_l6;
    if (t20) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t21 = gm_l4;
        void * t22 = gm_l1;
        gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t22));
        uint8_t t24 = gm_f_is_error_8k27gd1(t21, GM_CONV(gm_csguankko4lmhd, t23));
        gm_l5 = t24;
    }
    uint8_t t25 = gm_l5;
    if (t25) {
        void * t26 = gm_l1;
        F.ret = t26;
        goto gm_fret;
    }
    void * t27 = gm_l4;
    void * t28 = gm_l1;
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
    uint8_t t30 = gm_f_is_unit_n83ttnb(t27, GM_CONV(gm_csguankko4lmhd, t29));
    uint8_t t31 = (uint8_t)!t30;
    if (t31) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t32 = gm_l2;
        uint8_t t33 = gm_f_tail_is_value_u2qgdak(t32);
        gm_l7 = t33;
    }
    uint8_t t34 = gm_l7;
    if (t34) {
        void * t35 = gm_l0;
        void * t36 = GM_LD(void *, ((uint8_t *)t35));
        void * t37 = gm_l0;
        void * t38 = gm_l1;
        gm_t88rcucg1b7uk t39 = gm_l3;
        void * t40 = gm_f_coerce_tail_eflm79r((void *)NULL, cx, NULL, t37, t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t41 = gm_f_returning_tail_tdiblvs((void *)NULL, cx, NULL, t36, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t41;
        goto gm_fret;
    }
    void * t42 = gm_l0;
    void * t43 = gm_l1;
    gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t43));
    gm_t88rcucg1b7uk t45 = gm_l3;
    gm_f_coercion_steps_ibqvhta((void *)&gm_l9, (void *)NULL, cx, NULL, t42, t44, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (t46) {
                goto gm_lb2;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 713, 8);
    }
gm_lb1:;
    uint8_t t47 = gm_l8;
    if (t47) {
        void * t48 = gm_l0;
        void * t49 = gm_l2;
        uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)t49) + 24));
        void * t51 = gm_l2;
        uint32_t t52 = GM_LD(uint32_t, ((((uint8_t *)t51) + 24) + 8));
        void * t53 = gm_l2;
        uint32_t t54 = GM_LD(uint32_t, ((((uint8_t *)t53) + 24) + 8));
        gm_tl874t2atnlh3 t55;
        GM_ST(uint32_t, ((uint8_t *)&t55 + 0), t50);
        GM_ST(uint32_t, ((uint8_t *)&t55 + 4), t52);
        GM_ST(uint32_t, ((uint8_t *)&t55 + 8), t54);
        void * t56 = gm_l0;
        gm_t88rcucg1b7uk t57 = gm_l3;
        gm_b16_8 t58 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t59;
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t58);
        gm_b16_8 t60 = gm_f_format_s8qs6vn((void *)NULL, cx, NULL, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
        gm_b0_1 t62 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t48, t55, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t63 = gm_l1;
        F.ret = t63;
        goto gm_fret;
    }
    void * t64 = gm_l0;
    void * t65 = gm_l1;
    gm_t88rcucg1b7uk t66 = gm_l3;
    void * t67 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t64, t65, t66);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_finish_m8t0599(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_finish_m8t0599 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* body */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l8; /* root */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    void * gm_l12; /* sig */
    void * gm_l13; /* def */
    GM_STACK_CHECK(&F, 804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t19 = gm_l0;
    void * t20 = gm_l1;
    gm_b0_1 t21 = gm_f_finalize_k1g9q48((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t22 = gm_l0;
    gm_b0_1 t23 = gm_f_check_effects_mrg0sal((void *)NULL, cx, NULL, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 16) + 8));
    gm_l2 = t25;
    {
        for (;;) {
            uint64_t t26 = gm_l3;
            uint64_t t27 = gm_l2;
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t29 = gm_l3;
                        gm_l4 = t29;
                        void * t30 = gm_l0;
                        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 16));
                        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 16) + 8));
                        uint64_t t33 = gm_l4;
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_src276s8986o4r3, 423, 9);
                        void * t34 = gm_l0;
                        void * t35 = (void *)(((uint8_t *)t34) + 96);
                        void * t36 = gm_l0;
                        void * t37 = GM_LD(void *, ((uint8_t *)t36));
                        void * t38 = gm_l0;
                        void * t39 = GM_LD(void *, (((uint8_t *)t38) + 16));
                        uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 16) + 8));
                        uint64_t t41 = gm_l4;
                        if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_src276s8986o4r3, 423, 50);
                        gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t39) + (uintptr_t)t41 * 40) + 16));
                        gm_t88rcucg1b7uk t43 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t35, t37, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(gm_t88rcucg1b7uk, ((((uint8_t *)t31) + (uintptr_t)t33 * 40) + 16), t43);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 422, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l3;
            uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
            uint64_t t47 = r45;
            gm_l3 = t47;
        }
    }
gm_lb1:;
    void * t48 = gm_l0;
    gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)t48) + 768));
    gm_l5 = t49;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t50 = gm_l6;
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t52 = (t50 < t51);
            if (!t52) {
                goto gm_lb6;
            }
            {
                void * t53 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t55 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t53) + (uintptr_t)t55 * 48), 48);
                        {
                            {
                                void * t56 = gm_l0;
                                uint8_t t57 = (uint8_t)(((((uint8_t *)t56) + 464))[4] != 0);
                                if (!t57) {
                                    goto gm_lb12;
                                }
                                uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)t56) + 464));
                                gm_l8 = t58;
                                void * t59 = gm_l0;
                                void * t60 = GM_LD(void *, ((uint8_t *)t59));
                                void * t61 = (void *)(((uint8_t *)t60) + 2984);
                                uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&F.l7));
                                uint32_t t63 = gm_l8;
                                gm_b0_1 t64 = gm_f_put_33kejrs((void *)NULL, cx, NULL, t61, t62, t63);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        void * t65 = gm_l0;
                        void * t66 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                        gm_b0_1 t67 = gm_f_fin_expr_rk98p2r((void *)NULL, cx, NULL, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = ((uint64_t)0ULL);
                        uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 24) + 8));
                        gm_l9 = t68;
                        {
                            for (;;) {
                                uint64_t t69 = gm_l10;
                                uint64_t t70 = gm_l9;
                                uint8_t t71 = (t69 < t70);
                                if (!t71) {
                                    goto gm_lb13;
                                }
                                {
                                    {
                                        {
                                            uint64_t t72 = gm_l10;
                                            gm_l11 = t72;
                                            void * t73 = GM_LD(void *, (((uint8_t *)&F.l7) + 24));
                                            uint64_t t74 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 24) + 8));
                                            uint64_t t75 = gm_l11;
                                            void * t76 = gm_l0;
                                            void * t77 = (void *)(((uint8_t *)t76) + 96);
                                            void * t78 = gm_l0;
                                            void * t79 = GM_LD(void *, ((uint8_t *)t78));
                                            void * t80 = GM_LD(void *, (((uint8_t *)&F.l7) + 24));
                                            uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 24) + 8));
                                            uint64_t t82 = gm_l11;
                                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t80) + (uintptr_t)t82 * 40) + 16));
                                            gm_t88rcucg1b7uk t84 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t77, t79, t83);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            GM_ST(gm_t88rcucg1b7uk, ((((uint8_t *)t73) + (uintptr_t)t75 * 40) + 16), t84);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 428, 9);
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                uint64_t t85 = gm_l10;
                                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                                uint64_t t88 = r86;
                                gm_l10 = t88;
                            }
                        }
gm_lb13:;
                        void * t89 = gm_l0;
                        void * t90 = GM_LD(void *, ((uint8_t *)t89));
                        void * t91 = GM_LD(void *, (((uint8_t *)t90) + 344));
                        uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)t90) + 344) + 8));
                        uint32_t t93 = GM_LD(uint32_t, ((uint8_t *)&F.l7));
                        if ((uintptr_t)t93 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t93, t92, gm_src276s8986o4r3, 430, 17);
                        void * t94 = (void *)(((uint8_t *)t91) + (uintptr_t)t93 * 200);
                        gm_l12 = t94;
                        void * t95 = gm_l12;
                        void * t96 = gm_l0;
                        void * t97 = (void *)(((uint8_t *)t96) + 96);
                        void * t98 = gm_l0;
                        void * t99 = GM_LD(void *, ((uint8_t *)t98));
                        void * t100 = gm_l12;
                        gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t100) + 56));
                        gm_t88rcucg1b7uk t102 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t97, t99, t101);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t95) + 56), t102);
                        void * t103 = gm_l0;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        void * t105 = GM_LD(void *, (((uint8_t *)t104) + 384));
                        uint64_t t106 = GM_LD(uint64_t, ((((uint8_t *)t104) + 384) + 8));
                        uint32_t t107 = GM_LD(uint32_t, ((uint8_t *)&F.l7));
                        if ((uintptr_t)t107 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t107, t106, gm_src276s8986o4r3, 432, 17);
                        void * t108 = (void *)(((uint8_t *)t105) + (uintptr_t)t107 * 64);
                        gm_l13 = t108;
                        void * t109 = gm_l13;
                        gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 8));
                        GM_ST(gm_b16_8, (((uint8_t *)t109) + 8), t110);
                        void * t111 = gm_l13;
                        gm_b16_8 t112 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 24));
                        GM_ST(gm_b16_8, (((uint8_t *)t111) + 24), t112);
                        void * t113 = gm_l13;
                        void * t114 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                        GM_ST(void *, (((uint8_t *)t113) + 40), t114);
                        void * t115 = gm_l13;
                        GM_ST(uint8_t, (((uint8_t *)t115) + 56), ((uint8_t)1));
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 425, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t116 = gm_l6;
            uint64_t r117; bool o118 = __builtin_add_overflow(t116, ((uint64_t)1ULL), &r117);
            uint64_t t119 = r117;
            gm_l6 = t119;
        }
    }
gm_lb6:;
    void * t120 = gm_l0;
    void * t121 = (void *)(((uint8_t *)t120) + 768);
    gm_f_clear_vns7pn2(t121);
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
inline __attribute__((aligned(4))) void * gm_f_fn_body_37q3l3a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_body_37q3l3a F;
    void * gm_l0; /* cx */
    void * gm_l1; /* body */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    void * gm_l3; /* e */
    void * gm_l5; /* checked */
    GM_STACK_CHECK(&F, 216u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t5) + 152));
    gm_l2 = t6;
    void * t7 = gm_l1;
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            void * t10 = GM_LD(void *, (((uint8_t *)t7) + 8));
            gm_l3 = t10;
            void * t11 = gm_l0;
            void * t12 = gm_l0;
            void * t13 = gm_l3;
            gm_t88rcucg1b7uk t14 = gm_l2;
            gm_tkn42u7na3t81 t15;
            GM_ST(uint8_t, (uint8_t *)&t15 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t15 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t15), t14);
            ((uint8_t *)&t15)[4] = 1;
            void * t16 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t12, t13, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t17 = gm_l2;
            void * t18 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t11, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t18;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t7) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l4), (((uint8_t *)t7) + 8), 40);
            void * t21 = gm_l0;
            void * t22 = gm_l0;
            void * t23 = (void *)((uint8_t *)&F.l4);
            gm_t88rcucg1b7uk t24 = gm_l2;
            void * t25 = gm_f_body_block_p8u6v23((void *)NULL, cx, NULL, t22, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t26 = (void *)((uint8_t *)&F.l4);
            void * t27 = gm_f_finish_block_body_4vol3tv((void *)NULL, cx, NULL, t21, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t27;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 674, 16);
    }
gm_lb1:;
    void * t28 = gm_l0;
    void * t29 = gm_l5;
    void * t30 = gm_f_declare_temps_a7fc14v((void *)NULL, cx, NULL, t28, ((uint64_t)0ULL), t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t30;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_fn_cx_hgvq15e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3) {
    struct gm_fr_fn_cx_hgvq15e F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* module */
    gm_t88rcucg1b7uk gm_l2; /* ret */
    gm_tnpifv20irnph gm_l3; /* declared */
    GM_STACK_CHECK(&F, 1500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_t7903ef((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l4);
        gm_trqfvmjtt4sij t4;
        gm_f_list_fs7kvfg((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t5 = gm_f_push_00ljs05((void *)NULL, cx, NULL, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_go2qg0b((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t6;
    }
    void * t7 = (void *)((uint8_t *)&F.l5);
    gm_b0_1 t8 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t7, ((uint32_t)0ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t9 = gm_l0;
        uint64_t t10 = gm_l1;
        gm_trqfvmjtt4sij t11;
        gm_f_list_p9s2t99((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t12 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_t6igi6646q59o t13;
        gm_f_infer_table_6o0km8j((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t14 = gm_l2;
        gm_tnpifv20irnph t15 = gm_l3;
        gm_trqfvmjtt4sij t16;
        gm_f_list_7ltkg0u((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t17;
        gm_f_list_lgereu6((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t18;
        gm_f_list_d0n30gc((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t19;
        gm_f_list_88khgsi((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t20;
        gm_f_list_7s4om10((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t21;
        gm_f_list_7s4om10((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t22;
        gm_f_list_dktpmml((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t23;
        memset(&t23, 0, sizeof t23);
        gm_trj4m8pa99qp7 t24;
        memset(&t24, 0, sizeof t24);
        gm_trqfvmjtt4sij t25;
        gm_f_list_5tqpoea((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t26;
        gm_f_list_0ouok33((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t27;
        gm_f_list_7s4om10((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t28;
        gm_f_list_g3vmkan_2((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t29 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_trqfvmjtt4sij t30;
        gm_f_list_clrolmo((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t31;
        gm_f_list_rp32tbu((void *)&t31, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tkn42u7na3t81 t32;
        memset(&t32, 0, sizeof t32);
        gm_trqfvmjtt4sij t33;
        gm_f_list_go2qg0b((void *)&t33, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t403eokj7ifg9 t34;
        memset(&t34, 0, sizeof t34);
        gm_trqfvmjtt4sij t35;
        gm_f_list_fu87ckm((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t36;
        gm_f_list_7s4om10((void *)&t36, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t37;
        gm_f_list_7s4om10((void *)&t37, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t38;
        gm_f_list_084fcd6((void *)&t38, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t39;
        gm_f_list_tmk0paj((void *)&t39, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t40;
        gm_f_list_6dnse27((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t41;
        gm_f_list_7ltkg0u((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t42;
        gm_f_list_ir0h3tc_2((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t43;
        gm_f_list_go2qg0b((void *)&t43, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t44;
        gm_f_list_7s4om10((void *)&t44, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tadioo4aimqh5 *)gm_out), 0, sizeof (*(gm_tadioo4aimqh5 *)gm_out));
        GM_ST(void *, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 0), t9);
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 8), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 16), t11);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 56), t12);
        GM_ST(gm_t6igi6646q59o, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 96), t13);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 152), t14);
        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 160), t15);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 176), t16);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 216), t17);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 256), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 264), t18);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 304), t19);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 344), t20);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 384), t21);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 424), t22);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 464), t23);
        GM_ST(gm_trj4m8pa99qp7, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 472), t24);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 496), t25);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 536), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 544), t26);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 584), ((uint8_t)0));
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 592), ((uint64_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 600), t27);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 640), t28);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 680), t29);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 720), t30);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 760), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 768), t31);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 808), ((uint8_t)0));
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 812), t32);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 824), t33);
        GM_ST(gm_t403eokj7ifg9, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 864), t34);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 984), t35);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1024), t36);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1064), t37);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1104), t38);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1144), t39);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1184), t40);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1224), t41);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1264), t42);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1304), t43);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1344), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1352), t44);
        GM_ST(void *, ((uint8_t *)&(*(gm_tadioo4aimqh5 *)gm_out) + 1392), ((void *)0));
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
inline __attribute__((aligned(4))) uint8_t gm_f_forget_label_breaks_vl4mn72(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_forget_label_breaks_vl4mn72 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* id */
    uint8_t gm_l2; /* found */
    uint64_t gm_l3; /* i */
    uint32_t gm_l4; /* depth */
    GM_STACK_CHECK_SHALLOW(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint8_t)0);
    gm_l3 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_depth_fr7pn6n(t7);
    gm_l4 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            void * t10 = gm_l0;
            uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 496) + 8));
            uint8_t t12 = (t9 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 496));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 496) + 8));
                        uint64_t t16 = gm_l3;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_src276s8986o4r3, 1046, 12);
                        uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)t14) + (uintptr_t)t16 * 32) + 4));
                        uint32_t t18 = gm_l1;
                        uint8_t t19 = ((t17 == t18));
                        if (!t19) {
                            goto gm_lb5;
                        }
                        void * t20 = gm_l0;
                        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 496));
                        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 496) + 8));
                        uint64_t t23 = gm_l3;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_src276s8986o4r3, 1046, 47);
                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 32));
                        uint32_t t25 = gm_l4;
                        uint8_t t26 = ((t24 == t25));
                        if (!t26) {
                            goto gm_lb5;
                        }
                        gm_l2 = ((uint8_t)1);
                        void * t27 = gm_l0;
                        void * t28 = (void *)(((uint8_t *)t27) + 496);
                        uint64_t t29 = gm_l3;
                        gm_totpdkk0mbgg9 t30;
                        gm_f_remove_v59hrnl((void *)&t30, t28, t29);
                        goto gm_lb4;
                    }
gm_lb5:;
                    uint64_t t31 = gm_l3;
                    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
                    if (o33) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 1050, 13);
                    uint64_t t34 = r32;
                    gm_l3 = t34;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t35 = gm_l2;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_load_frame_r6k3kmp(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_load_frame_r6k3kmp F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        memmove((((uint8_t *)t2) + 16), ((uint8_t *)a1), 40);
    }
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 40));
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t3) + 152), t4);
    void * t5 = gm_l0;
    gm_tnpifv20irnph t6 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)a1) + 48));
    GM_ST(gm_tnpifv20irnph, (((uint8_t *)t5) + 160), t6);
    {
        void * t7 = gm_l0;
        memmove((((uint8_t *)t7) + 176), (((uint8_t *)a1) + 64), 40);
    }
    {
        void * t8 = gm_l0;
        memmove((((uint8_t *)t8) + 216), (((uint8_t *)a1) + 104), 40);
    }
    void * t9 = gm_l0;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)a1) + 144));
    GM_ST(uint32_t, (((uint8_t *)t9) + 256), t10);
    void * t11 = gm_l0;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a1) + 148));
    GM_ST(uint8_t, (((uint8_t *)t11) + 584), t12);
    void * t13 = gm_l0;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)a1) + 152));
    GM_ST(uint64_t, (((uint8_t *)t13) + 592), t14);
    void * t15 = gm_l0;
    gm_t9805qtonbsag t16 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)a1) + 160));
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t15) + 464), t16);
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a1) + 168));
    GM_ST(uint8_t, (((uint8_t *)t17) + 760), t18);
    void * t19 = gm_l0;
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)a1) + 169));
    GM_ST(uint8_t, (((uint8_t *)t19) + 808), t20);
    void * t21 = gm_l0;
    gm_tkn42u7na3t81 t22 = GM_LD(gm_tkn42u7na3t81, (((uint8_t *)a1) + 172));
    GM_ST(gm_tkn42u7na3t81, (((uint8_t *)t21) + 812), t22);
    {
        void * t23 = gm_l0;
        memmove((((uint8_t *)t23) + 864), (((uint8_t *)a1) + 184), 120);
    }
    {
        void * t24 = gm_l0;
        memmove((((uint8_t *)t24) + 1104), (((uint8_t *)a1) + 304), 40);
    }
    {
        void * t25 = gm_l0;
        memmove((((uint8_t *)t25) + 1304), (((uint8_t *)a1) + 344), 40);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) void gm_f_load_frame_r6k3kmp_c(void * a0, gm_tjhr0bdm69ios a1) { gm_f_load_frame_r6k3kmp(a0, &a1); }
inline __attribute__((aligned(4))) void gm_f_local_at_p388mm4(void *gm_out, void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_local_at_p388mm4 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* depth */
    uint32_t gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint32_t t4 = gm_f_depth_fr7pn6n(t3);
    uint8_t t5 = ((t2 == t4));
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 16));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 16) + 8));
        uint32_t t9 = gm_l2;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_src276s8986o4r3, 571, 37);
        memmove(gm_out, (((uint8_t *)t7) + (uintptr_t)t9 * 40), 40);
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 640));
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 640) + 8));
    uint32_t t13 = gm_l1;
    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_src276s8986o4r3, 572, 5);
    void * t14 = GM_LD(void *, (((uint8_t *)t11) + (uintptr_t)t13 * 384));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t11) + (uintptr_t)t13 * 384) + 8));
    uint32_t t16 = gm_l2;
    if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_src276s8986o4r3, 572, 5);
    memmove(gm_out, (((uint8_t *)t14) + (uintptr_t)t16 * 40), 40);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tmb01slovb6mb gm_f_local_at_p388mm4_c(void * a0, uint32_t a1, uint32_t a2) { gm_tmb01slovb6mb gm_r; gm_f_local_at_p388mm4(&gm_r, a0, a1, a2); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lookup_local_6f38t7p F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* scope */
    uint64_t gm_l4; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 56) + 8));
    gm_l2 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t10 > ((uint64_t)0ULL));
            if (!t11) {
                goto gm_lb1;
            }
            {
                uint64_t t12 = gm_l2;
                uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
                if (o14) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 502, 9);
                uint64_t t15 = r13;
                gm_l2 = t15;
                void * t16 = gm_l0;
                void * t17 = GM_LD(void *, (((uint8_t *)t16) + 56));
                uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 56) + 8));
                uint64_t t19 = gm_l2;
                if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src276s8986o4r3, 503, 18);
                gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t17) + (uintptr_t)t19 * 40));
                gm_l3 = t20;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                gm_l4 = t21;
                {
                    for (;;) {
                        uint64_t t22 = gm_l4;
                        uint8_t t23 = (t22 > ((uint64_t)0ULL));
                        if (!t23) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t24 = gm_l4;
                            uint64_t r25; bool o26 = __builtin_sub_overflow(t24, ((uint64_t)1ULL), &r25);
                            if (o26) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 506, 13);
                            uint64_t t27 = r25;
                            gm_l4 = t27;
                            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t30 = gm_l4;
                            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src276s8986o4r3, 507, 16);
                            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t28) + (uintptr_t)t30 * 128));
                            gm_b16_8 t32 = gm_l1;
                            uint8_t t33 = (gm_eq0iqiubfm7e(((uint8_t *)&t31), ((uint8_t *)&t32)));
                            if (t33) {
                                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t36 = gm_l4;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_src276s8986o4r3, 507, 47);
                                gm_ta6d02vm4prht t37 = GM_LD(gm_ta6d02vm4prht, ((((uint8_t *)t34) + (uintptr_t)t36 * 128) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_trf21hcupcc4r *)gm_out) + 113, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_trf21hcupcc4r *)gm_out) + 114, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_trf21hcupcc4r *)gm_out) + 116, 0);
                                GM_ST(gm_ta6d02vm4prht, ((uint8_t *)&(*(gm_trf21hcupcc4r *)gm_out)), t37);
                                ((uint8_t *)&(*(gm_trf21hcupcc4r *)gm_out))[112] = 1;
                                goto gm_fdone;
                            }
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_trf21hcupcc4r *)gm_out), 0, sizeof (*(gm_trf21hcupcc4r *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_trf21hcupcc4r gm_f_lookup_local_6f38t7p_c(void * a0, gm_b16_8 a1) { gm_trf21hcupcc4r gm_r; gm_f_lookup_local_6f38t7p(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_lookup_local_at_ntm4scs(void *gm_out, void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lookup_local_at_ntm4scs F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* scope */
    uint64_t gm_l4; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 527u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 56) + 8));
    gm_l2 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t10 > ((uint64_t)0ULL));
            if (!t11) {
                goto gm_lb1;
            }
            {
                uint64_t t12 = gm_l2;
                uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
                if (o14) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 551, 9);
                uint64_t t15 = r13;
                gm_l2 = t15;
                void * t16 = gm_l0;
                void * t17 = GM_LD(void *, (((uint8_t *)t16) + 56));
                uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 56) + 8));
                uint64_t t19 = gm_l2;
                if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src276s8986o4r3, 552, 18);
                gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t17) + (uintptr_t)t19 * 40));
                gm_l3 = t20;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                gm_l4 = t21;
                {
                    for (;;) {
                        uint64_t t22 = gm_l4;
                        uint8_t t23 = (t22 > ((uint64_t)0ULL));
                        if (!t23) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t24 = gm_l4;
                            uint64_t r25; bool o26 = __builtin_sub_overflow(t24, ((uint64_t)1ULL), &r25);
                            if (o26) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 555, 13);
                            uint64_t t27 = r25;
                            gm_l4 = t27;
                            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t30 = gm_l4;
                            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src276s8986o4r3, 556, 16);
                            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t28) + (uintptr_t)t30 * 128));
                            gm_b16_8 t32 = gm_l1;
                            uint8_t t33 = (gm_eq0iqiubfm7e(((uint8_t *)&t31), ((uint8_t *)&t32)));
                            if (t33) {
                                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t36 = gm_l4;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_src276s8986o4r3, 556, 57);
                                void * t37 = gm_l0;
                                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 680));
                                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 680) + 8));
                                uint64_t t40 = gm_l2;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src276s8986o4r3, 556, 80);
                                uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                                gm_ta6d02vm4prht t42 = GM_LD(gm_ta6d02vm4prht, ((((uint8_t *)t34) + (uintptr_t)t36 * 128) + 16));
                                gm_t4j6lt2cmq7hq t43;
                                GM_ST(uint32_t, (uint8_t *)&t43 + 116, 0);
                                GM_ST(gm_ta6d02vm4prht, ((uint8_t *)&t43 + 0), t42);
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 112), t41);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ts06rfofvi8k9 *)gm_out) + 121, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ts06rfofvi8k9 *)gm_out) + 122, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ts06rfofvi8k9 *)gm_out) + 124, 0);
                                GM_ST(gm_t4j6lt2cmq7hq, ((uint8_t *)&(*(gm_ts06rfofvi8k9 *)gm_out)), t43);
                                ((uint8_t *)&(*(gm_ts06rfofvi8k9 *)gm_out))[120] = 1;
                                goto gm_fdone;
                            }
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_ts06rfofvi8k9 *)gm_out), 0, sizeof (*(gm_ts06rfofvi8k9 *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_ts06rfofvi8k9 gm_f_lookup_local_at_ntm4scs_c(void * a0, gm_b16_8 a1) { gm_ts06rfofvi8k9 gm_r; gm_f_lookup_local_at_ntm4scs(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_never_cause_p5ir1i2(void *gm_out, void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_never_cause_p5ir1i2 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    void * gm_l3; /* b */
    void * gm_l4; /* t */
    gm_b16_8 gm_l5; /* why */
    GM_STACK_CHECK(&F, 608u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l6;
    uint8_t gm_l7;
    void * t21 = gm_l1;
    {
        {
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)47ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sqc0827akcmi8));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(39));
            gm_l5 = t24;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)50ULL));
            if (!t26) {
                goto gm_lb3;
            }
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sm9otrmuq5hp3));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(33));
            gm_l5 = t27;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)48ULL));
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30;
            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sscfkpmei7e4o));
            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(28));
            gm_l5 = t30;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)49ULL));
            if (!t32) {
                goto gm_lb5;
            }
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_ses9h0rg965i4));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(53));
            gm_l5 = t33;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)51ULL));
            if (!t35) {
                goto gm_lb6;
            }
            gm_b16_8 t36;
            GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sp6l5tr58ip76));
            GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(22));
            gm_l5 = t36;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)33ULL));
            if (!t38) {
                goto gm_lb7;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t21) + 8) + 8), 40);
            {
                {
                    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t40 = (uint8_t)(t39 == ((uint8_t)1ULL));
                    if (!t40) {
                        goto gm_lb9;
                    }
                    gm_l7 = ((uint8_t)1);
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb8;
                }
gm_lb10:;
                gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 1101, 32);
            }
gm_lb8:;
            uint8_t t41 = gm_l7;
            if (t41) {
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s7b7j2m1f6fle));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(70));
                gm_l6 = t42;
            } else {
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_seiql9tkbkhim));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(51));
                gm_l6 = t43;
            }
            gm_b16_8 t44 = gm_l6;
            gm_l5 = t44;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)46ULL));
            if (!t46) {
                goto gm_lb11;
            }
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_souep3pirutur));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(54));
            gm_l5 = t47;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)41ULL));
            if (!t49) {
                goto gm_lb12;
            }
            gm_b16_8 t50;
            GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sjeqed5d3f5pb));
            GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(25));
            gm_l5 = t50;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)52ULL));
            if (!t52) {
                goto gm_lb13;
            }
            gm_b16_8 t53;
            GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sroje34o1kfta));
            GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(37));
            gm_l5 = t53;
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)43ULL));
            if (!t55) {
                goto gm_lb14;
            }
            gm_b16_8 t56;
            GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s993c5b6eq922));
            GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(53));
            gm_l5 = t56;
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)58ULL));
            if (!t58) {
                goto gm_lb15;
            }
            gm_b16_8 t59;
            GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sb3sf0ef436fi));
            GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(39));
            gm_l5 = t59;
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)45ULL));
            if (!t61) {
                goto gm_lb16;
            }
            void * t62 = GM_LD(void *, ((((uint8_t *)t21) + 8) + 8));
            gm_l3 = t62;
            {
                {
                    void * t63 = gm_l3;
                    uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)t63) + 16)) != 0);
                    if (!t64) {
                        goto gm_lb18;
                    }
                    void * t65 = GM_LD(void *, (((uint8_t *)t63) + 16));
                    gm_l4 = t65;
                    {
                        void * t66 = gm_l0;
                        void * t67 = (void *)(((uint8_t *)t66) + 8);
                        void * t68 = gm_l4;
                        gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t68));
                        gm_t53at80pfdus3 t70;
                        gm_f_kind_jcnt4hm((void *)&t70, t67, GM_CONV(gm_csguankko4lmhd, t69));
                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                        uint8_t t72 = (uint8_t)((t71 == ((uint8_t)5ULL)));
                        if (!t72) {
                            goto gm_lb18;
                        }
                    }
                    {
                        void * t73 = gm_l0;
                        void * t74 = gm_l4;
                        gm_f_never_cause_p5ir1i2((void *)&(*(gm_tnvnsr1bfvtbd *)gm_out), t73, t74);
                        goto gm_fdone;
                    }
                }
gm_lb18:;
            }
gm_lb17:;
            void * t75 = gm_l3;
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 8));
            uint8_t t77 = (t76 > ((uint64_t)0ULL));
            if (t77) {
                void * t78 = gm_l0;
                void * t79 = gm_l3;
                void * t80 = GM_LD(void *, ((uint8_t *)t79));
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)t79) + 8));
                void * t82 = gm_l3;
                uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 8));
                uint64_t r84; bool o85 = __builtin_sub_overflow(t83, ((uint64_t)1ULL), &r84);
                if (o85) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 1109, 69);
                uint64_t t86 = r84;
                if ((uintptr_t)t86 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t86, t81, gm_src276s8986o4r3, 1109, 61);
                gm_trcmmd12cefb1 t87 = GM_LD(gm_trcmmd12cefb1, (((uint8_t *)t80) + (uintptr_t)t86 * 32));
                gm_f_stmt_never_cause_r2lf089((void *)&(*(gm_tnvnsr1bfvtbd *)gm_out), t78, &t87);
                goto gm_fdone;
            }
            memset(&(*(gm_tnvnsr1bfvtbd *)gm_out), 0, sizeof (*(gm_tnvnsr1bfvtbd *)gm_out));
            goto gm_fdone;
        }
gm_lb16:;
        {
            memset(&(*(gm_tnvnsr1bfvtbd *)gm_out), 0, sizeof (*(gm_tnvnsr1bfvtbd *)gm_out));
            goto gm_fdone;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 1095, 19);
    }
gm_lb1:;
    {
        void * t88 = gm_l1;
        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 72));
        gm_b16_8 t90 = gm_l5;
        gm_tbgd14esf0jvi t91;
        GM_ST(uint32_t, (uint8_t *)&t91 + 12, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t91 + 0), t89);
        GM_ST(gm_b16_8, ((uint8_t *)&t91 + 16), t90);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tnvnsr1bfvtbd *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tnvnsr1bfvtbd *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tnvnsr1bfvtbd *)gm_out) + 36, 0);
        GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&(*(gm_tnvnsr1bfvtbd *)gm_out)), t91);
        ((uint8_t *)&(*(gm_tnvnsr1bfvtbd *)gm_out))[32] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tnvnsr1bfvtbd gm_f_never_cause_p5ir1i2_c(void * a0, void * a1) { gm_tnvnsr1bfvtbd gm_r; gm_f_never_cause_p5ir1i2(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3) {
    struct gm_fr_new_label_3207tcb F;
    void * gm_l0; /* cx */
    gm_th2lqbo77pvsc gm_l1; /* name */
    uint8_t gm_l2; /* is_loop */
    gm_t1qr0p6kln6tf gm_l3; /* value */
    uint32_t gm_l4; /* id */
    GM_STACK_CHECK(&F, 202u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 256));
    gm_l4 = t3;
    void * t4 = gm_l0;
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 256));
    uint32_t r7; bool o8 = __builtin_add_overflow(t6, ((uint32_t)1ULL), &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 663, 5);
    uint32_t t9 = r7;
    GM_ST(uint32_t, (((uint8_t *)t4) + 256), t9);
    {
        void * t10 = gm_l0;
        void * t11 = (void *)(((uint8_t *)t10) + 216);
        uint32_t t12 = gm_l4;
        uint8_t t13 = gm_l2;
        gm_t1qr0p6kln6tf t14 = gm_l3;
        gm_th2lqbo77pvsc t15 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l1));
        gm_t8enl5g7b22jb t16;
        GM_ST(uint8_t, (uint8_t *)&t16 + 29, 0);
        GM_ST(uint16_t, (uint8_t *)&t16 + 30, 0);
        GM_ST(uint32_t, (uint8_t *)&t16 + 44, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t16 + 0), t15);
        GM_ST(uint32_t, ((uint8_t *)&t16 + 24), t12);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 28), t13);
        GM_ST(gm_t1qr0p6kln6tf, ((uint8_t *)&t16 + 32), t14);
        gm_b0_1 t17 = gm_f_push_lng5b06((void *)NULL, cx, NULL, t11, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t18 = gm_l4;
    F.ret = t18;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_new_local_003h9es F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    uint8_t gm_l3; /* mutable */
    gm_tl874t2atnlh3 gm_l4; /* span */
    GM_STACK_CHECK(&F, 167u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 16);
    gm_b16_8 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    uint8_t t6 = gm_l3;
    gm_tl874t2atnlh3 t7 = gm_l4;
    gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)gm_cs7sucfm4lh));
    gm_tmb01slovb6mb t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 21, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 22, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 37, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 38, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t9 + 16), t5);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 20), t6);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t9 + 24), t7);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 36), t8);
    gm_b0_1 t10 = gm_f_push_am7bo0v((void *)NULL, cx, NULL, t3, &t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 16) + 8));
    uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `-`", gm_src276s8986o4r3, 447, 6);
    uint64_t t15 = r13;
    if (!((uint64_t)(t15) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src276s8986o4r3, 447, 5);
    uint32_t t16 = (uint32_t)t15;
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
inline __attribute__((aligned(4))) void gm_f_note_capture_0p0af7r(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_note_capture_0p0af7r F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* depth */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t7 = gm_l1;
    void * t8 = gm_l0;
    uint32_t t9 = gm_f_depth_fr7pn6n(t8);
    uint8_t t10 = (t7 >= t9);
    if (t10) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t11 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t11) + 760), ((uint8_t)1));
    uint32_t t12 = gm_l1;
    uint64_t t13 = (uint64_t)t12;
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_src276s8986o4r3, 579, 14);
    uint64_t t16 = r14;
    gm_l3 = t16;
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 640) + 8));
    gm_l2 = t18;
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = gm_l2;
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t22 = gm_l3;
                        gm_l4 = t22;
                        void * t23 = gm_l0;
                        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 640));
                        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 640) + 8));
                        uint64_t t26 = gm_l4;
                        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_src276s8986o4r3, 579, 47);
                        GM_ST(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 384) + 168), ((uint8_t)1));
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 579, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l3;
            uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
            uint64_t t30 = r28;
            gm_l3 = t30;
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
extern __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_push_scope_mu7j3lg F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 56);
        gm_trqfvmjtt4sij t4;
        gm_f_list_fs7kvfg((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t5 = gm_f_push_00ljs05((void *)NULL, cx, NULL, t3, &t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 680);
    void * t8 = gm_l0;
    uint32_t t9 = gm_f_depth_fr7pn6n(t8);
    gm_b0_1 t10 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t11 = gm_l0;
        void * t12 = (void *)(((uint8_t *)t11) + 720);
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        gm_t66j1im9ip128 t15;
        gm_f_scope_mark_i3b2mvo((void *)&t15, t14);
        gm_b0_1 t16 = gm_f_push_s39fiuo((void *)NULL, cx, NULL, t12, &t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_temps_upm64pn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2) {
    struct gm_fr_push_temps_upm64pn F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* mark */
    void * gm_l2; /* stmts */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* t */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 1304));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 1304) + 8));
    uint64_t t10 = gm_l1;
    uint64_t t11 = (uintptr_t)t10;
    uint64_t t12 = (uintptr_t)t9;
    if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_src276s8986o4r3, 692, 14);
    uint64_t t13 = ((uintptr_t)t9) - (uintptr_t)t10;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)t10 * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
    gm_l3 = t14;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l4;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t20 = gm_l4;
                {
                    {
                        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                        gm_l5 = t21;
                        void * t22 = gm_l2;
                        uint32_t t23 = gm_l5;
                        gm_ttggq7ng4kp3p t24;
                        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t23);
                        GM_ST(void *, ((uint8_t *)&t24 + 8), ((void *)0));
                        gm_trcmmd12cefb1 t25;
                        GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t25 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t25 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t25 + 8), t24);
                        gm_b0_1 t26 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t22, &t25);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 692, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l4;
            uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
            uint64_t t30 = r28;
            gm_l4 = t30;
        }
    }
gm_lb1:;
    void * t31 = gm_l0;
    void * t32 = (void *)(((uint8_t *)t31) + 1304);
    uint64_t t33 = gm_l1;
    gm_f_truncate_eoppkeo(t32, t33);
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
extern __attribute__((aligned(4))) void * gm_f_returning_tail_tdiblvs(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_save_frame_8libfct(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_save_frame_8libfct F;
    void * gm_l0; /* cx */
    GM_STACK_CHECK_SHALLOW(&F, 499u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t3) + 152));
    void * t5 = gm_l0;
    gm_tnpifv20irnph t6 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)t5) + 160));
    void * t7 = gm_l0;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t9) + 256));
    void * t11 = gm_l0;
    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t11) + 584));
    void * t13 = gm_l0;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 592));
    void * t15 = gm_l0;
    gm_t9805qtonbsag t16 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t15) + 464));
    void * t17 = gm_l0;
    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t17) + 760));
    void * t19 = gm_l0;
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t19) + 808));
    void * t21 = gm_l0;
    gm_tkn42u7na3t81 t22 = GM_LD(gm_tkn42u7na3t81, (((uint8_t *)t21) + 812));
    void * t23 = gm_l0;
    void * t24 = gm_l0;
    void * t25 = gm_l0;
    gm_trqfvmjtt4sij t26 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t2) + 16));
    gm_trqfvmjtt4sij t27 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t7) + 176));
    gm_trqfvmjtt4sij t28 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t8) + 216));
    gm_t403eokj7ifg9 t29 = GM_LD(gm_t403eokj7ifg9, (((uint8_t *)t23) + 864));
    gm_trqfvmjtt4sij t30 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t24) + 1104));
    gm_trqfvmjtt4sij t31 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t25) + 1304));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 44, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 149, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 150, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 170, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 180, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 0), t26);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 40), t4);
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 48), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 64), t27);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 104), t28);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 144), t10);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 148), t12);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 152), t14);
    GM_ST(gm_t9805qtonbsag, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 160), t16);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 168), t18);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 169), t20);
    GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 172), t22);
    GM_ST(gm_t403eokj7ifg9, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 184), t29);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 304), t30);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tjhr0bdm69ios *)gm_out) + 344), t31);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tjhr0bdm69ios gm_f_save_frame_8libfct_c(void * a0) { gm_tjhr0bdm69ios gm_r; gm_f_save_frame_8libfct(&gm_r, a0); return gm_r; }
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_sink_return_fb9pjsf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_sink_return_fb9pjsf F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* nv */
    void * gm_l3; /* tb */
    void * gm_l4; /* t */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_trcmmd12cefb1 gm_l8; /* st */
    gm_trl2khmuphncd gm_l9; /* x */
    void * gm_l10; /* el */
    void * gm_l11; /* scrutinee */
    gm_b16_8 gm_l12; /* arms */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l16; /* arm */
    GM_STACK_CHECK(&F, 1584u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 8);
    gm_t88rcucg1b7uk t19 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t19;
    {
        void * t20 = gm_l0;
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        void * t22 = gm_l1;
        gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t22));
        gm_t53at80pfdus3 t24;
        gm_f_kind_jcnt4hm((void *)&t24, t21, GM_CONV(gm_csguankko4lmhd, t23));
        uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t24) + 0));
        uint8_t t26 = (uint8_t)((t25 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t27;
        memset(&t27, 0, sizeof t27);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)5ULL));
        if (t26) {
            void * t28 = gm_l1;
            F.ret = t28;
            goto gm_fret;
        }
    }
    void * t29 = gm_l1;
    {
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)45ULL));
            if (!t31) {
                goto gm_lb2;
            }
            void * t32 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
            gm_l3 = t32;
            void * t33 = gm_l3;
            uint8_t t34 = (uint8_t)(GM_LD(void *, (((uint8_t *)t33) + 16)) != 0);
            if (t34) {
                void * t35 = GM_LD(void *, (((uint8_t *)t33) + 16));
                gm_l4 = t35;
            } else {
                gm_t88rcucg1b7uk t36 = gm_l2;
                void * t37 = gm_l1;
                gm_ttggq7ng4kp3p t38;
                GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t38 + 0), ((uint32_t)0ULL));
                GM_ST(void *, ((uint8_t *)&t38 + 8), t37);
                void * t39 = gm_l1;
                gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
                gm_tmun1frmr8p8u t41;
                memset(&t41, 0, sizeof t41);
                GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)50ULL));
                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t41 + 8), t38);
                void * t42 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t36, &t41, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t42;
                goto gm_fret;
            }
            {
                gm_trqfvmjtt4sij t43;
                gm_f_list_ir0h3tc_2((void *)&t43, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t43;
            }
            void * t44 = gm_l3;
            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)t44));
            gm_l6 = t45;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t46 = gm_l7;
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t48 = (t46 < t47);
                    if (!t48) {
                        goto gm_lb3;
                    }
                    {
                        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t51 = gm_l7;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l8), (((uint8_t *)t49) + (uintptr_t)t51 * 32), 32);
                                }
                                {
                                    void * t52 = (void *)((uint8_t *)&F.l5);
                                    gm_b0_1 t53 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t52, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l8)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 745, 13);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t54 = gm_l7;
                    uint64_t r55; bool o56 = __builtin_add_overflow(t54, ((uint64_t)1ULL), &r55);
                    uint64_t t57 = r55;
                    gm_l7 = t57;
                }
            }
gm_lb3:;
            {
                void * t58 = (void *)((uint8_t *)&F.l5);
                void * t59 = gm_l0;
                void * t60 = gm_l4;
                void * t61 = gm_f_sink_return_fb9pjsf((void *)NULL, cx, NULL, t59, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trcmmd12cefb1 t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t62 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t62 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t62 + 8), t61);
                gm_b0_1 t63 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t58, &t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_t88rcucg1b7uk t64 = gm_l2;
            gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            void * t66 = gm_l1;
            gm_tl874t2atnlh3 t67 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t66) + 72));
            void * t68 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t64, t65, ((void *)0), t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t68;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)46ULL));
            if (!t70) {
                goto gm_lb8;
            }
            {
                memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t29) + 8) + 8), 32);
            }
            uint8_t t71 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l9) + 24)) != 0);
            if (t71) {
                void * t72 = GM_LD(void *, (((uint8_t *)&gm_l9) + 24));
                gm_l10 = t72;
            } else {
                gm_t88rcucg1b7uk t73 = gm_l2;
                void * t74 = gm_l1;
                gm_ttggq7ng4kp3p t75;
                GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t75 + 0), ((uint32_t)0ULL));
                GM_ST(void *, ((uint8_t *)&t75 + 8), t74);
                void * t76 = gm_l1;
                gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t76) + 72));
                gm_tmun1frmr8p8u t78;
                memset(&t78, 0, sizeof t78);
                GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)50ULL));
                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t78 + 8), t75);
                void * t79 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t73, &t78, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t79;
                goto gm_fret;
            }
            {
                gm_t88rcucg1b7uk t80 = gm_l2;
                gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                void * t82 = gm_l0;
                void * t83 = GM_LD(void *, (((uint8_t *)&gm_l9) + 16));
                void * t84 = gm_f_sink_return_fb9pjsf((void *)NULL, cx, NULL, t82, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t85 = gm_l0;
                void * t86 = gm_l10;
                void * t87 = gm_f_sink_return_fb9pjsf((void *)NULL, cx, NULL, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trl2khmuphncd t88;
                GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t81);
                GM_ST(void *, ((uint8_t *)&t88 + 16), t84);
                GM_ST(void *, ((uint8_t *)&t88 + 24), t87);
                void * t89 = gm_l1;
                gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t89) + 72));
                gm_tmun1frmr8p8u t91;
                GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t91 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t91 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t91 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)46ULL));
                GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t91 + 8), t88);
                void * t92 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t80, &t91, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t92;
                goto gm_fret;
            }
        }
gm_lb8:;
        {
            uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
            uint8_t t94 = (uint8_t)(t93 == ((uint8_t)43ULL));
            if (!t94) {
                goto gm_lb9;
            }
            void * t95 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
            gm_l11 = t95;
            gm_b16_8 t96 = GM_LD(gm_b16_8, (((((uint8_t *)t29) + 8) + 8) + 8));
            gm_l12 = t96;
            {
                gm_trqfvmjtt4sij t97;
                gm_f_list_58nr42v_2((void *)&t97, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l13 = t97;
            }
            gm_b16_8 t98 = gm_l12;
            gm_l14 = t98;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t99 = gm_l15;
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t101 = (t99 < t100);
                    if (!t101) {
                        goto gm_lb10;
                    }
                    {
                        void * t102 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t104 = gm_l15;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l16), (((uint8_t *)t102) + (uintptr_t)t104 * 24), 24);
                                }
                                {
                                    void * t105 = (void *)((uint8_t *)&F.l13);
                                    void * t106 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                    void * t107 = GM_LD(void *, (((uint8_t *)&gm_l16) + 8));
                                    void * t108 = gm_l0;
                                    void * t109 = GM_LD(void *, (((uint8_t *)&gm_l16) + 16));
                                    void * t110 = gm_f_sink_return_fb9pjsf((void *)NULL, cx, NULL, t108, t109);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tbbqefuhv2r8h t111;
                                    GM_ST(void *, ((uint8_t *)&t111 + 0), t106);
                                    GM_ST(void *, ((uint8_t *)&t111 + 8), t107);
                                    GM_ST(void *, ((uint8_t *)&t111 + 16), t110);
                                    gm_b0_1 t112 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t105, &t111);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 755, 13);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t113 = gm_l15;
                    uint64_t r114; bool o115 = __builtin_add_overflow(t113, ((uint64_t)1ULL), &r114);
                    uint64_t t116 = r114;
                    gm_l15 = t116;
                }
            }
gm_lb10:;
            {
                gm_t88rcucg1b7uk t117 = gm_l2;
                void * t118 = gm_l11;
                gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                gm_tkaapcii86udk t120;
                GM_ST(void *, ((uint8_t *)&t120 + 0), t118);
                GM_ST(gm_b16_8, ((uint8_t *)&t120 + 8), t119);
                void * t121 = gm_l1;
                gm_tl874t2atnlh3 t122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t121) + 72));
                gm_tmun1frmr8p8u t123;
                memset(&t123, 0, sizeof t123);
                GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)43ULL));
                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t123 + 8), t120);
                void * t124 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t117, &t123, t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t124;
                goto gm_fret;
            }
        }
gm_lb9:;
        {
            gm_t88rcucg1b7uk t125 = gm_l2;
            void * t126 = gm_l1;
            gm_ttggq7ng4kp3p t127;
            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t127 + 0), ((uint32_t)0ULL));
            GM_ST(void *, ((uint8_t *)&t127 + 8), t126);
            void * t128 = gm_l1;
            gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t128) + 72));
            gm_tmun1frmr8p8u t130;
            memset(&t130, 0, sizeof t130);
            GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)50ULL));
            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t130 + 8), t127);
            void * t131 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t125, &t130, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t131;
            goto gm_fret;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 741, 5);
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
__attribute__((aligned(4))) void gm_f_stmt_4145gsn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmt_4145gsn F;
    void * gm_l0; /* cx */
    void * gm_l1; /* s */
    gm_b16_8 gm_l2; /* attrs */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l7; /* places */
    gm_tjsp7bhdn2e8j gm_l8; /* op */
    void * gm_l9; /* value */
    void * gm_l10; /* e */
    uint8_t gm_l13; /* is_err */
    void * gm_l14; /* body */
    void * gm_l15; /* value */
    GM_STACK_CHECK(&F, 635u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t15 = gm_l1;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
            if (!t17) {
                goto gm_lb2;
            }
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((((uint8_t *)t15) + 8) + 8));
            gm_l2 = t18;
            {
                memmove(((uint8_t *)&F.l3), (((((uint8_t *)t15) + 8) + 8) + 16), 64);
            }
            gm_b16_8 t19 = gm_l2;
            gm_l4 = t19;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t20 = gm_l5;
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t22 = (t20 < t21);
                    if (!t22) {
                        goto gm_lb3;
                    }
                    {
                        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t25 = gm_l5;
                        {
                            {
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)t23) + (uintptr_t)t25 * 72), 72);
                                void * t26 = gm_l0;
                                gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 56));
                                gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                gm_tnpifv20irnph t29;
                                GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
                                gm_b16_8 t30 = gm_f_format_ggjb732((void *)NULL, cx, NULL, t29);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                                gm_b0_1 t32 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t26, t27, t31);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 857, 13);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t33 = gm_l5;
                    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                    uint64_t t36 = r34;
                    gm_l5 = t36;
                }
            }
gm_lb3:;
            {
                void * t37 = gm_l0;
                void * t38 = (void *)((uint8_t *)&F.l3);
                gm_f_binding_igkhmn1((void *)&(*(gm_trcmmd12cefb1 *)gm_out), (void *)NULL, cx, NULL, t37, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)1ULL));
            if (!t40) {
                goto gm_lb8;
            }
            gm_b16_8 t41 = GM_LD(gm_b16_8, ((((uint8_t *)t15) + 8) + 8));
            gm_l7 = t41;
            gm_tjsp7bhdn2e8j t42 = GM_LD(gm_tjsp7bhdn2e8j, (((((uint8_t *)t15) + 8) + 8) + 16));
            gm_l8 = t42;
            void * t43 = GM_LD(void *, (((((uint8_t *)t15) + 8) + 8) + 24));
            gm_l9 = t43;
            void * t44 = gm_l0;
            gm_b16_8 t45 = gm_l7;
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
            gm_tjsp7bhdn2e8j t47 = gm_l8;
            void * t48 = gm_l9;
            void * t49 = gm_l1;
            gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + 128));
            gm_f_assign_a0848vq((void *)&(*(gm_trcmmd12cefb1 *)gm_out), (void *)NULL, cx, NULL, t44, t46, t47, t48, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb8:;
        {
            uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)2ULL));
            if (!t52) {
                goto gm_lb9;
            }
            void * t53 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
            gm_l10 = t53;
            void * t54 = gm_l0;
            void * t55 = gm_l10;
            void * t56 = gm_f_stmt_expr_evs4ic8((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)4ULL));
            GM_ST(void *, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t56);
            goto gm_fdone;
        }
gm_lb9:;
        {
            uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)4ULL));
            if (!t58) {
                goto gm_lb10;
            }
            {
                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t15) + 8) + 8), 112);
            }
            {
                void * t59 = gm_l0;
                void * t60 = (void *)(((uint8_t *)&F.l11) + 40);
                void * t61 = (void *)(((uint8_t *)&F.l11) + 72);
                void * t62 = gm_l1;
                gm_tl874t2atnlh3 t63 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t62) + 128));
                void * t64 = gm_f_while_loop_86vcgbb((void *)NULL, cx, NULL, t59, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l11)), t60, t61, t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t64);
                goto gm_fdone;
            }
        }
gm_lb10:;
        {
            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)6ULL));
            if (!t66) {
                goto gm_lb11;
            }
            {
                memmove(((uint8_t *)&F.l12), ((((uint8_t *)t15) + 8) + 8), 40);
            }
            {
                void * t67 = gm_l0;
                void * t68 = (void *)((uint8_t *)&F.l12);
                void * t69 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t67, t68, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t69);
                goto gm_fdone;
            }
        }
gm_lb11:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)3ULL));
            if (!t71) {
                goto gm_lb12;
            }
            uint8_t t72 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 8));
            gm_l13 = t72;
            void * t73 = GM_LD(void *, (((((uint8_t *)t15) + 8) + 8) + 8));
            gm_l14 = t73;
            void * t74 = gm_l0;
            uint8_t t75 = gm_l13;
            void * t76 = gm_l14;
            gm_f_defer_stmt_hm15mru((void *)&(*(gm_trcmmd12cefb1 *)gm_out), (void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb12:;
        {
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)5ULL));
            if (!t78) {
                goto gm_lb13;
            }
            void * t79 = GM_LD(void *, (((((uint8_t *)t15) + 8) + 8) + 64));
            gm_l15 = t79;
            void * t80 = gm_l0;
            void * t81 = gm_l1;
            gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t81) + 128));
            gm_b16_8 t83;
            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_ss6qrj79r47rb));
            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(69));
            gm_b0_1 t84 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t80, t82, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t85 = gm_l0;
            void * t86 = gm_l15;
            gm_tkn42u7na3t81 t87;
            memset(&t87, 0, sizeof t87);
            void * t88 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t85, t86, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)4ULL));
            GM_ST(void *, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t88);
            goto gm_fdone;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 855, 5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_stmt_diverges_en1hv79(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stmt_diverges_en1hv79 F;
    void * gm_l0; /* s */
    gm_trcmmd12cefb1 gm_l1; /* st */
    void * gm_l2; /* e */
    void * gm_l3; /* x */
    void * gm_l4; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 534u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)4ULL));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = GM_LD(void *, (((uint8_t *)a1) + 8));
            gm_l2 = t14;
            {
                void * t15 = gm_l0;
                void * t16 = (void *)(((uint8_t *)t15) + 8);
                void * t17 = gm_l2;
                gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
                gm_t53at80pfdus3 t19;
                gm_f_kind_jcnt4hm((void *)&t19, t16, GM_CONV(gm_csguankko4lmhd, t18));
                uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
                uint8_t t21 = (uint8_t)((t20 == ((uint8_t)5ULL)));
                gm_t53at80pfdus3 t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)5ULL));
                gm_l5 = t21;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)0ULL));
            if (!t24) {
                goto gm_lb3;
            }
            uint8_t t25 = (uint8_t)(GM_LD(void *, ((((uint8_t *)a1) + 8) + 8)) != 0);
            if (t25) {
                goto gm_lb3;
            }
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
            if (!t27) {
                goto gm_lb4;
            }
            uint8_t t28 = (uint8_t)(GM_LD(void *, ((((uint8_t *)a1) + 8) + 8)) != 0);
            if (!t28) {
                goto gm_lb4;
            }
            void * t29 = GM_LD(void *, ((((uint8_t *)a1) + 8) + 8));
            gm_l3 = t29;
            {
                void * t30 = gm_l0;
                void * t31 = (void *)(((uint8_t *)t30) + 8);
                void * t32 = gm_l3;
                gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t32));
                gm_t53at80pfdus3 t34;
                gm_f_kind_jcnt4hm((void *)&t34, t31, GM_CONV(gm_csguankko4lmhd, t33));
                uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&t34) + 0));
                uint8_t t36 = (uint8_t)((t35 == ((uint8_t)5ULL)));
                gm_t53at80pfdus3 t37;
                memset(&t37, 0, sizeof t37);
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)5ULL));
                gm_l5 = t36;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)2ULL));
            if (!t39) {
                goto gm_lb5;
            }
            void * t40 = GM_LD(void *, ((((uint8_t *)a1) + 8) + 8));
            gm_l4 = t40;
            {
                void * t41 = gm_l0;
                void * t42 = (void *)(((uint8_t *)t41) + 8);
                void * t43 = gm_l4;
                gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t43));
                gm_t53at80pfdus3 t45;
                gm_f_kind_jcnt4hm((void *)&t45, t42, GM_CONV(gm_csguankko4lmhd, t44));
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&t45) + 0));
                uint8_t t47 = (uint8_t)((t46 == ((uint8_t)5ULL)));
                gm_t53at80pfdus3 t48;
                memset(&t48, 0, sizeof t48);
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)5ULL));
                gm_l5 = t47;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)1ULL));
                    if (!t50) {
                        goto gm_lb8;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
                    if (!t52) {
                        goto gm_lb9;
                    }
                    goto gm_lb7;
                }
gm_lb9:;
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)5ULL));
                    if (!t54) {
                        goto gm_lb10;
                    }
                    goto gm_lb7;
                }
gm_lb10:;
                goto gm_lb6;
            }
gm_lb7:;
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 1074, 56);
    }
gm_lb1:;
    uint8_t t55 = gm_l5;
    F.ret = t55;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_stmt_diverges_en1hv79_c(void * a0, gm_trcmmd12cefb1 a1) { return gm_f_stmt_diverges_en1hv79(a0, &a1); }
__attribute__((aligned(4))) void * gm_f_stmt_expr_evs4ic8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmt_expr_evs4ic8 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    void * gm_l2; /* i */
    void * gm_l4; /* f */
    void * gm_l5; /* m */
    void * gm_l6; /* w */
    void * gm_l7; /* w */
    uint64_t gm_l8; /* errors */
    void * gm_l9; /* x */
    void * gm_l10; /* ex */
    GM_STACK_CHECK(&F, 597u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l1;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)41ULL));
            if (!t12) {
                goto gm_lb2;
            }
            void * t13 = GM_LD(void *, ((((uint8_t *)t10) + 8) + 8));
            gm_l2 = t13;
            void * t14 = gm_l0;
            void * t15 = gm_l2;
            gm_tkn42u7na3t81 t16;
            memset(&t16, 0, sizeof t16);
            void * t17 = gm_f_if_expr_tiak47t((void *)NULL, cx, NULL, t14, t15, ((uint8_t)0), t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)46ULL));
            if (!t19) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t10) + 8) + 8), 40);
            void * t20 = gm_l0;
            void * t21 = (void *)((uint8_t *)&F.l3);
            void * t22 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t20, t21, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)44ULL));
            if (!t24) {
                goto gm_lb4;
            }
            void * t25 = GM_LD(void *, ((((uint8_t *)t10) + 8) + 8));
            gm_l4 = t25;
            void * t26 = gm_l0;
            void * t27 = gm_l4;
            void * t28 = gm_f_for_loop_b6hjsbq((void *)NULL, cx, NULL, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t28;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)42ULL));
            if (!t30) {
                goto gm_lb5;
            }
            void * t31 = GM_LD(void *, ((((uint8_t *)t10) + 8) + 8));
            gm_l5 = t31;
            void * t32 = gm_l0;
            void * t33 = gm_l5;
            gm_tkn42u7na3t81 t34;
            memset(&t34, 0, sizeof t34);
            void * t35 = gm_f_match_expr_npcoo60((void *)NULL, cx, NULL, t32, t33, ((uint8_t)0), t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t35;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)43ULL));
            if (!t37) {
                goto gm_lb6;
            }
            void * t38 = GM_LD(void *, ((((uint8_t *)t10) + 8) + 8));
            gm_l6 = t38;
            void * t39 = gm_l0;
            void * t40 = gm_l6;
            gm_tkn42u7na3t81 t41;
            memset(&t41, 0, sizeof t41);
            void * t42 = gm_f_with_expr_vi78dtj((void *)NULL, cx, NULL, t39, t40, ((uint8_t)0), t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t42;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t10) + 8) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)45ULL));
            if (!t44) {
                goto gm_lb7;
            }
            void * t45 = GM_LD(void *, ((((uint8_t *)t10) + 8) + 8));
            gm_l7 = t45;
            void * t46 = gm_l0;
            void * t47 = gm_l7;
            gm_tkn42u7na3t81 t48;
            memset(&t48, 0, sizeof t48);
            void * t49 = gm_f_when_expr_udsm5j5((void *)NULL, cx, NULL, t46, t47, ((uint8_t)0), t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t49;
            goto gm_lb1;
        }
gm_lb7:;
        {
            void * t50 = gm_l0;
            void * t51 = GM_LD(void *, ((uint8_t *)t50));
            void * t52 = GM_LD(void *, ((uint8_t *)t51));
            void * t53 = GM_LD(void *, (((uint8_t *)t52) + 8));
            uint64_t t54 = gm_f_error_count_omtt6qd(t53);
            gm_l8 = t54;
            void * t55 = gm_l0;
            void * t56 = gm_l1;
            gm_tkn42u7na3t81 t57;
            memset(&t57, 0, sizeof t57);
            void * t58 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t55, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t58;
            void * t59 = gm_l0;
            void * t60 = GM_LD(void *, ((uint8_t *)t59));
            void * t61 = GM_LD(void *, ((uint8_t *)t60));
            void * t62 = GM_LD(void *, (((uint8_t *)t61) + 8));
            uint64_t t63 = gm_f_error_count_omtt6qd(t62);
            uint64_t t64 = gm_l8;
            uint8_t t65 = (!(t63 == t64));
            if (t65) {
                void * t66 = gm_l9;
                F.ret = t66;
                goto gm_fret;
            }
            void * t67 = gm_l9;
            gm_l10 = t67;
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 949, 11);
    }
gm_lb1:;
    void * t68 = gm_l10;
    gm_l10 = t68;
    void * t69 = gm_l0;
    void * t70 = (void *)(((uint8_t *)t69) + 304);
    void * t71 = gm_l10;
    gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t71));
    void * t73 = gm_l1;
    gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t73) + 72));
    gm_t2i8ne5ibd7v4 t75;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t75 + 0), t72);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t75 + 4), t74);
    gm_tpm220j5qhjke t76;
    GM_ST(uint8_t, (uint8_t *)&t76 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t76 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t76 + 24, 0);
    GM_ST(uint64_t, (uint8_t *)&t76 + 32, 0);
    GM_ST(uint64_t, (uint8_t *)&t76 + 40, 0);
    GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)0ULL));
    GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t76 + 8), t75);
    gm_b0_1 t77 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t70, &t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t78 = gm_l10;
    F.ret = t78;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_stmt_never_cause_r2lf089(void *gm_out, void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stmt_never_cause_r2lf089 F;
    void * gm_l0; /* s */
    gm_trcmmd12cefb1 gm_l1; /* st */
    void * gm_l2; /* e */
    void * gm_l3; /* x */
    void * gm_l4; /* v */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)4ULL));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
            gm_l2 = t14;
            void * t15 = gm_l0;
            void * t16 = gm_l2;
            gm_f_never_cause_p5ir1i2((void *)&(*(gm_tnvnsr1bfvtbd *)gm_out), t15, t16);
            goto gm_fdone;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint8_t t19 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l1) + 8) + 8)) != 0);
            if (t19) {
                goto gm_lb3;
            }
            memset(&(*(gm_tnvnsr1bfvtbd *)gm_out), 0, sizeof (*(gm_tnvnsr1bfvtbd *)gm_out));
            goto gm_fdone;
        }
gm_lb3:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb4;
            }
            uint8_t t22 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&gm_l1) + 8) + 8)) != 0);
            if (!t22) {
                goto gm_lb4;
            }
            void * t23 = GM_LD(void *, ((((uint8_t *)&gm_l1) + 8) + 8));
            gm_l3 = t23;
            void * t24 = gm_l0;
            void * t25 = gm_l3;
            gm_f_never_cause_p5ir1i2((void *)&(*(gm_tnvnsr1bfvtbd *)gm_out), t24, t25);
            goto gm_fdone;
        }
gm_lb4:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)2ULL));
            if (!t27) {
                goto gm_lb5;
            }
            void * t28 = GM_LD(void *, ((((uint8_t *)&gm_l1) + 8) + 8));
            gm_l4 = t28;
            void * t29 = gm_l0;
            void * t30 = gm_l4;
            gm_f_never_cause_p5ir1i2((void *)&(*(gm_tnvnsr1bfvtbd *)gm_out), t29, t30);
            goto gm_fdone;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)1ULL));
                    if (!t32) {
                        goto gm_lb8;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)3ULL));
                    if (!t34) {
                        goto gm_lb9;
                    }
                    goto gm_lb7;
                }
gm_lb9:;
                {
                    uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)5ULL));
                    if (!t36) {
                        goto gm_lb10;
                    }
                    goto gm_lb7;
                }
gm_lb10:;
                goto gm_lb6;
            }
gm_lb7:;
            memset(&(*(gm_tnvnsr1bfvtbd *)gm_out), 0, sizeof (*(gm_tnvnsr1bfvtbd *)gm_out));
            goto gm_fdone;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 1084, 5);
    }
gm_lb1:;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tnvnsr1bfvtbd gm_f_stmt_never_cause_r2lf089_c(void * a0, gm_trcmmd12cefb1 a1) { gm_tnvnsr1bfvtbd gm_r; gm_f_stmt_never_cause_r2lf089(&gm_r, a0, &a1); return gm_r; }
extern __attribute__((aligned(4))) void gm_f_swap_frame_4j63sdr(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tjhr0bdm69ios gm_f_swap_frame_4j63sdr_c(void * a0, gm_tjhr0bdm69ios a1) { gm_tjhr0bdm69ios gm_r; gm_f_swap_frame_4j63sdr(&gm_r, a0, &a1); return gm_r; }
inline __attribute__((aligned(4))) uint8_t gm_f_tail_is_value_u2qgdak(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tail_is_value_u2qgdak F;
    void * gm_l0; /* b */
    void * gm_l2; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf1r6s7nfog00 gm_l3;
    gm_tf1r6s7nfog00 gm_l4;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    uint64_t r15; bool o16 = __builtin_sub_overflow(t14, ((uint64_t)1ULL), &r15);
    uint64_t t17 = r15;
    uint8_t t18 = (t17 < t14);
    if (t18) {
        gm_tv13gn27706gj t19 = GM_LD(gm_tv13gn27706gj, (((uint8_t *)t13) + (uintptr_t)t17 * 144));
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 145, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 146, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 148, 0);
        GM_ST(gm_tv13gn27706gj, ((uint8_t *)&gm_l3), t19);
        ((uint8_t *)&gm_l3)[144] = 1;
    } else {
        memset(&gm_l3, 0, sizeof gm_l3);
    }
    memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l3), 152);
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l4))[144] != 0);
    if (t20) {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l4), 144);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)2ULL));
            if (!t22) {
                goto gm_lb2;
            }
            void * t23 = GM_LD(void *, ((((uint8_t *)&F.l1) + 8) + 8));
            gm_l2 = t23;
            void * t24 = gm_l2;
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)41ULL));
                    if (!t26) {
                        goto gm_lb4;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb4:;
                {
                    uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)42ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb5:;
                {
                    uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)44ULL));
                    if (!t30) {
                        goto gm_lb6;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb6:;
                {
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)43ULL));
                    if (!t32) {
                        goto gm_lb7;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb7:;
                {
                    uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)46ULL));
                    if (!t34) {
                        goto gm_lb8;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb8:;
                {
                    uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)45ULL));
                    if (!t36) {
                        goto gm_lb9;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb9:;
                {
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb10:;
                gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 767, 5);
            }
gm_lb3:;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
gm_lb1:;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_try_untyped_8j8up35(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_try_untyped_8j8up35 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t08olq97rscn3 gm_l2; /* id */
    void * gm_l5; /* inner */
    void * gm_l6; /* operand */
    gm_b16_8 gm_l10; /* m */
    gm_ts6oqppjh0ba3 gm_l11; /* op */
    void * gm_l12; /* lhs */
    void * gm_l13; /* rhs */
    gm_b16_8 gm_l19; /* m */
    GM_STACK_CHECK(&F, 3016u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trf21hcupcc4r gm_l20;
    gm_tjvtk3opk6qek gm_l21;
    gm_to2ej4qlmp937 gm_l22;
    gm_tjvtk3opk6qek gm_l23;
    gm_tjvtk3opk6qek gm_l24;
    gm_to2ej4qlmp937 gm_l25;
    void * t22 = gm_l1;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)6ULL));
            if (!t24) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t22) + 8) + 8), 32);
            }
            {
                void * t25 = gm_l0;
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                gm_f_lookup_local_6f38t7p((void *)&gm_l20, t25, t26);
            }
            uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l20))[112] != 0);
            if (t27) {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l20), 112);
            } else {
                void * t28 = gm_l0;
                void * t29 = GM_LD(void *, ((uint8_t *)t28));
                void * t30 = gm_l0;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 8));
                void * t32 = gm_l1;
                gm_f_try_untyped_fj0h8i5((void *)&(*(gm_tjvtk3opk6qek *)gm_out), (void *)NULL, cx, NULL, t29, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
            {
                {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)1ULL));
                    if (!t34) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)&F.l3) + 8), 104);
                    }
                    {
                        gm_tkhefsnf04npe t35 = GM_LD(gm_tkhefsnf04npe, ((uint8_t *)&F.l4));
                        gm_t3874q2h2pnn3 t36;
                        GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tkhefsnf04npe, ((uint8_t *)&t36 + 8), t35);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                        GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t36);
                        ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                        goto gm_fdone;
                    }
                    gm_tjvtk3opk6qek t37 = GM_ZERO(gm_tjvtk3opk6qek);
                    memmove(gm_out, ((uint8_t *)&t37), 120);
                    goto gm_fdone;
                }
gm_lb4:;
                memset(&(*(gm_tjvtk3opk6qek *)gm_out), 0, sizeof (*(gm_tjvtk3opk6qek *)gm_out));
                goto gm_fdone;
                gm_tjvtk3opk6qek t38 = GM_ZERO(gm_tjvtk3opk6qek);
                memmove(gm_out, ((uint8_t *)&t38), 120);
                goto gm_fdone;
            }
gm_lb3:;
        }
gm_lb2:;
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)9ULL));
            if (!t40) {
                goto gm_lb5;
            }
            void * t41 = GM_LD(void *, ((((uint8_t *)t22) + 8) + 8));
            gm_l5 = t41;
            void * t42 = gm_l0;
            void * t43 = gm_l5;
            gm_f_try_untyped_8j8up35((void *)&(*(gm_tjvtk3opk6qek *)gm_out), (void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb5:;
        {
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)12ULL));
            if (!t45) {
                goto gm_lb6;
            }
            uint8_t t46 = GM_LD(uint8_t, (((((uint8_t *)t22) + 8) + 8) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)0ULL));
            if (!t47) {
                goto gm_lb6;
            }
            void * t48 = GM_LD(void *, (((((uint8_t *)t22) + 8) + 8) + 8));
            gm_l6 = t48;
            void * t49 = gm_l0;
            void * t50 = gm_l6;
            gm_f_try_untyped_8j8up35((void *)&gm_l21, (void *)NULL, cx, NULL, t49, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t51 = (uint8_t)((((uint8_t *)&gm_l21))[112] != 0);
            if (t51) {
                memmove(((uint8_t *)&F.l7), ((uint8_t *)&gm_l21), 112);
            } else {
                memset(&(*(gm_tjvtk3opk6qek *)gm_out), 0, sizeof (*(gm_tjvtk3opk6qek *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                    if (!t53) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&F.l7) + 8), 104);
                    }
                    {
                        void * t54 = (void *)((uint8_t *)&F.l8);
                        gm_f_negate_fohael7((void *)&gm_l22, (void *)NULL, cx, NULL, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)0ULL));
                            if (!t56) {
                                goto gm_lb10;
                            }
                            {
                                memmove(((uint8_t *)&F.l9), (((uint8_t *)&gm_l22) + 8), 104);
                            }
                            {
                                gm_tkhefsnf04npe t57 = GM_LD(gm_tkhefsnf04npe, ((uint8_t *)&F.l9));
                                gm_t3874q2h2pnn3 t58;
                                GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tkhefsnf04npe, ((uint8_t *)&t58 + 8), t57);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                                GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t58);
                                ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                                goto gm_fdone;
                            }
                        }
gm_lb10:;
                        {
                            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)1ULL));
                            if (!t60) {
                                goto gm_lb11;
                            }
                            gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                            gm_l10 = t61;
                            void * t62 = gm_l0;
                            void * t63 = gm_l1;
                            gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t63) + 72));
                            gm_b16_8 t65 = gm_l10;
                            gm_b0_1 t66 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t62, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_t3874q2h2pnn3 t67;
                                memset(&t67, 0, sizeof t67);
                                GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)1ULL));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                                GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t67);
                                ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                                goto gm_fdone;
                            }
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 466, 13);
                    }
gm_lb9:;
                }
gm_lb8:;
                {
                    gm_t3874q2h2pnn3 t68;
                    memset(&t68, 0, sizeof t68);
                    GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)1ULL));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                    GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t68);
                    ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                    goto gm_fdone;
                }
                gm_tjvtk3opk6qek t69 = GM_ZERO(gm_tjvtk3opk6qek);
                memmove(gm_out, ((uint8_t *)&t69), 120);
                goto gm_fdone;
            }
gm_lb7:;
        }
gm_lb6:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)13ULL));
            if (!t71) {
                goto gm_lb12;
            }
            gm_ts6oqppjh0ba3 t72 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t22) + 8) + 8));
            gm_l11 = t72;
            void * t73 = GM_LD(void *, (((((uint8_t *)t22) + 8) + 8) + 8));
            gm_l12 = t73;
            void * t74 = GM_LD(void *, (((((uint8_t *)t22) + 8) + 8) + 16));
            gm_l13 = t74;
            gm_ts6oqppjh0ba3 t75 = gm_l11;
            uint8_t t76 = gm_f_untyped_op_7an9o22(t75);
            uint8_t t77 = (uint8_t)!t76;
            if (t77) {
                memset(&(*(gm_tjvtk3opk6qek *)gm_out), 0, sizeof (*(gm_tjvtk3opk6qek *)gm_out));
                goto gm_fdone;
            }
            {
                void * t78 = gm_l0;
                void * t79 = gm_l12;
                gm_f_try_untyped_8j8up35((void *)&gm_l23, (void *)NULL, cx, NULL, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t80 = (uint8_t)((((uint8_t *)&gm_l23))[112] != 0);
            if (t80) {
                memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l23), 112);
            } else {
                memset(&(*(gm_tjvtk3opk6qek *)gm_out), 0, sizeof (*(gm_tjvtk3opk6qek *)gm_out));
                goto gm_fdone;
            }
            {
                void * t81 = gm_l0;
                void * t82 = gm_l13;
                gm_f_try_untyped_8j8up35((void *)&gm_l24, (void *)NULL, cx, NULL, t81, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l24))[112] != 0);
            if (t83) {
                memmove(((uint8_t *)&F.l15), ((uint8_t *)&gm_l24), 112);
            } else {
                memset(&(*(gm_tjvtk3opk6qek *)gm_out), 0, sizeof (*(gm_tjvtk3opk6qek *)gm_out));
                goto gm_fdone;
            }
            {
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
                    if (!t85) {
                        goto gm_lb14;
                    }
                    memmove(((uint8_t *)&F.l16), (((uint8_t *)&F.l14) + 8), 104);
                    {
                        {
                            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)0ULL));
                            if (!t87) {
                                goto gm_lb16;
                            }
                            {
                                memmove(((uint8_t *)&F.l17), (((uint8_t *)&F.l15) + 8), 104);
                            }
                            {
                                gm_ts6oqppjh0ba3 t88 = gm_l11;
                                void * t89 = (void *)((uint8_t *)&F.l16);
                                void * t90 = (void *)((uint8_t *)&F.l17);
                                gm_f_binary_9sb7899((void *)&gm_l25, (void *)NULL, cx, NULL, t88, t89, t90);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                                    if (!t92) {
                                        goto gm_lb18;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l18), (((uint8_t *)&gm_l25) + 8), 104);
                                    }
                                    {
                                        gm_tkhefsnf04npe t93 = GM_LD(gm_tkhefsnf04npe, ((uint8_t *)&F.l18));
                                        gm_t3874q2h2pnn3 t94;
                                        GM_ST(uint8_t, (uint8_t *)&t94 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t94 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t94 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_tkhefsnf04npe, ((uint8_t *)&t94 + 8), t93);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                                        GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t94);
                                        ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                                        goto gm_fdone;
                                    }
                                }
gm_lb18:;
                                {
                                    uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                    uint8_t t96 = (uint8_t)(t95 == ((uint8_t)1ULL));
                                    if (!t96) {
                                        goto gm_lb19;
                                    }
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l25) + 8));
                                    gm_l19 = t97;
                                    void * t98 = gm_l0;
                                    void * t99 = gm_l1;
                                    gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t99) + 72));
                                    gm_b16_8 t101 = gm_l19;
                                    gm_b0_1 t102 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t98, t100, t101);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        gm_t3874q2h2pnn3 t103;
                                        memset(&t103, 0, sizeof t103);
                                        GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)1ULL));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                                        GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t103);
                                        ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                                        goto gm_fdone;
                                    }
                                }
gm_lb19:;
                                gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 480, 13);
                            }
gm_lb17:;
                        }
gm_lb16:;
                        {
                            gm_t3874q2h2pnn3 t104;
                            memset(&t104, 0, sizeof t104);
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                            GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t104);
                            ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                            goto gm_fdone;
                        }
                        gm_tjvtk3opk6qek t105 = GM_ZERO(gm_tjvtk3opk6qek);
                        memmove(gm_out, ((uint8_t *)&t105), 120);
                        goto gm_fdone;
                    }
gm_lb15:;
                }
gm_lb14:;
                {
                    gm_t3874q2h2pnn3 t106;
                    memset(&t106, 0, sizeof t106);
                    GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)1ULL));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 113, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 114, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out) + 116, 0);
                    GM_ST(gm_t3874q2h2pnn3, ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out)), t106);
                    ((uint8_t *)&(*(gm_tjvtk3opk6qek *)gm_out))[112] = 1;
                    goto gm_fdone;
                }
                gm_tjvtk3opk6qek t107 = GM_ZERO(gm_tjvtk3opk6qek);
                memmove(gm_out, ((uint8_t *)&t107), 120);
                goto gm_fdone;
            }
gm_lb13:;
        }
gm_lb12:;
        {
            void * t108 = gm_l0;
            void * t109 = GM_LD(void *, ((uint8_t *)t108));
            void * t110 = gm_l0;
            uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
            void * t112 = gm_l1;
            gm_f_try_untyped_fj0h8i5((void *)&(*(gm_tjvtk3opk6qek *)gm_out), (void *)NULL, cx, NULL, t109, t111, t112);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 456, 5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_uninit_message_u2c3peu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_uninit_message_u2c3peu F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* hint */
    GM_STACK_CHECK(&F, 280u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_t53at80pfdus3 gm_l4;
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l4, t6, GM_CONV(gm_csguankko4lmhd, t7));
    }
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)11ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 1035, 16);
    }
gm_lb1:;
    uint8_t t10 = gm_l3;
    if (t10) {
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sadg245agtuao));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(44));
        gm_l2 = t11;
    } else {
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(0));
        gm_l2 = t12;
    }
    {
        void * t13 = gm_l0;
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_b16_8 t15 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = gm_l2;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_cn0m7al((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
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
extern __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
extern __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint8_t gm_f_untyped_op_7an9o22(gm_ts6oqppjh0ba3 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_untyped_op_7an9o22 F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    gm_t9qkh0rsooc8d gm_l1; /* f */
    gm_t9qkh0rsooc8d gm_l2; /* f */
    gm_t9qkh0rsooc8d gm_l3; /* f */
    gm_t9qkh0rsooc8d gm_l4; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    {
        {
            {
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)0ULL));
                    if (!t25) {
                        goto gm_lb4;
                    }
                    gm_t9qkh0rsooc8d t26 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
                    gm_l1 = t26;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                    if (!t28) {
                        goto gm_lb5;
                    }
                    gm_t9qkh0rsooc8d t29 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
                    gm_l1 = t29;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)2ULL));
                    if (!t31) {
                        goto gm_lb6;
                    }
                    gm_t9qkh0rsooc8d t32 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
                    gm_l1 = t32;
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)3ULL));
                    if (!t34) {
                        goto gm_lb7;
                    }
                    gm_t9qkh0rsooc8d t35 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l0) + 1));
                    gm_l1 = t35;
                    goto gm_lb3;
                }
gm_lb7:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_t9qkh0rsooc8d t36 = gm_l1;
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&t36) + 0));
            uint8_t t38 = (uint8_t)((t37 == ((uint8_t)0ULL)));
            gm_t9qkh0rsooc8d t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)0ULL));
            gm_l5 = t38;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)4ULL));
                    if (!t41) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)5ULL));
                    if (!t43) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)6ULL));
                    if (!t45) {
                        goto gm_lb12;
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)7ULL));
                    if (!t47) {
                        goto gm_lb13;
                    }
                    goto gm_lb9;
                }
gm_lb13:;
                {
                    uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)8ULL));
                    if (!t49) {
                        goto gm_lb14;
                    }
                    goto gm_lb9;
                }
gm_lb14:;
                {
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)9ULL));
                    if (!t51) {
                        goto gm_lb15;
                    }
                    goto gm_lb9;
                }
gm_lb15:;
                {
                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)16ULL));
                    if (!t53) {
                        goto gm_lb16;
                    }
                    goto gm_lb9;
                }
gm_lb16:;
                {
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)17ULL));
                    if (!t55) {
                        goto gm_lb17;
                    }
                    goto gm_lb9;
                }
gm_lb17:;
                {
                    uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t57 = (uint8_t)(t56 == ((uint8_t)18ULL));
                    if (!t57) {
                        goto gm_lb18;
                    }
                    goto gm_lb9;
                }
gm_lb18:;
                {
                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t59 = (uint8_t)(t58 == ((uint8_t)19ULL));
                    if (!t59) {
                        goto gm_lb19;
                    }
                    goto gm_lb9;
                }
gm_lb19:;
                {
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)12ULL));
                    if (!t61) {
                        goto gm_lb20;
                    }
                    goto gm_lb9;
                }
gm_lb20:;
                {
                    uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)13ULL));
                    if (!t63) {
                        goto gm_lb21;
                    }
                    goto gm_lb9;
                }
gm_lb21:;
                goto gm_lb8;
            }
gm_lb9:;
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb22:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 493, 44);
    }
gm_lb1:;
    uint8_t t64 = gm_l5;
    F.ret = t64;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_when_expr_udsm5j5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_when_expr_udsm5j5 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* w */
    uint8_t gm_l2; /* value_ */
    gm_tkn42u7na3t81 gm_l3; /* expected */
    uint8_t gm_l4; /* value */
    uint8_t gm_l5; /* taken */
    void * gm_l7; /* inner */
    GM_STACK_CHECK(&F, 399u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    void * gm_l11;
    uint8_t t9 = gm_l2;
    if (t9) {
        void * t10 = gm_l1;
        {
            {
                uint8_t t11 = (uint8_t)(((((uint8_t *)t10) + 48))[48] != 0);
                if (t11) {
                    goto gm_lb2;
                }
                gm_l9 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l9 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 878, 25);
        }
gm_lb1:;
        uint8_t t12 = gm_l9;
        gm_l8 = t12;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t13 = gm_l8;
    gm_l4 = t13;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    void * t16 = gm_l0;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
    void * t18 = gm_l1;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    gm_tqs5p4n2tq19v t20 = gm_f_body_when_cond_2coms3p((void *)NULL, cx, NULL, t15, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t20;
    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
    if (t21) {
        uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
        gm_l5 = t22;
    } else {
        uint8_t t23 = gm_l4;
        if (t23) {
            void * t24 = gm_l0;
            void * t25 = GM_LD(void *, ((uint8_t *)t24));
            void * t26 = gm_l1;
            gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 104));
            void * t28 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t25, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t28;
        } else {
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            void * t31 = gm_l1;
            gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 104));
            void * t33 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t30, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t33;
        }
        void * t34 = gm_l11;
        F.ret = t34;
        goto gm_fret;
    }
    uint8_t t35 = gm_l5;
    if (t35) {
        void * t36 = gm_l0;
        void * t37 = gm_l1;
        void * t38 = (void *)(((uint8_t *)t37) + 8);
        uint8_t t39 = gm_l4;
        gm_tkn42u7na3t81 t40 = gm_l3;
        void * t41 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t36, t38, t39, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t41;
        goto gm_fret;
    }
    void * t42 = gm_l1;
    {
        {
            uint8_t t43 = (uint8_t)(((((uint8_t *)t42) + 48))[48] != 0);
            if (!t43) {
                goto gm_lb5;
            }
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t42) + 48) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
            if (!t45) {
                goto gm_lb5;
            }
            memmove(((uint8_t *)&F.l6), ((((uint8_t *)t42) + 48) + 8), 40);
            void * t46 = gm_l0;
            void * t47 = (void *)((uint8_t *)&F.l6);
            uint8_t t48 = gm_l4;
            gm_tkn42u7na3t81 t49 = gm_l3;
            void * t50 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t46, t47, t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t50;
            goto gm_fret;
        }
gm_lb5:;
        {
            uint8_t t51 = (uint8_t)(((((uint8_t *)t42) + 48))[48] != 0);
            if (!t51) {
                goto gm_lb6;
            }
            uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t42) + 48) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)1ULL));
            if (!t53) {
                goto gm_lb6;
            }
            void * t54 = GM_LD(void *, ((((uint8_t *)t42) + 48) + 8));
            gm_l7 = t54;
            void * t55 = gm_l0;
            void * t56 = gm_l7;
            uint8_t t57 = gm_l4;
            gm_tkn42u7na3t81 t58 = gm_l3;
            void * t59 = gm_f_when_expr_udsm5j5((void *)NULL, cx, NULL, t55, t56, t57, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t59;
            goto gm_fret;
        }
gm_lb6:;
        {
            uint8_t t60 = (uint8_t)(((((uint8_t *)t42) + 48))[48] != 0);
            if (t60) {
                goto gm_lb7;
            }
            void * t61 = gm_l0;
            void * t62 = GM_LD(void *, ((uint8_t *)t61));
            void * t63 = gm_l1;
            gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t63) + 104));
            void * t65 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t62, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t65;
            goto gm_fret;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 881, 5);
    }
gm_lb4:;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_while_loop_86vcgbb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_while_loop_86vcgbb F;
    void * gm_l0; /* cx */
    void * gm_l2; /* cond */
    void * gm_l3; /* body */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_th2lqbo77pvsc gm_l5; /* name */
    gm_t08olq97rscn3 gm_l6; /* l */
    gm_b16_8 gm_l7; /* c */
    uint32_t gm_l8; /* id */
    void * gm_l9; /* b */
    uint8_t gm_l10; /* infinite */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_tlr9dp305htm7 gm_l13; /* part */
    void * gm_l14; /* x */
    uint8_t gm_l15; /* breaks */
    gm_t88rcucg1b7uk gm_l16; /* ty */
    void * gm_l17; /* blk */
    GM_STACK_CHECK(&F, 1018u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t16 = gm_l0;
    gm_b0_1 t17 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&gm_l5, 0, sizeof gm_l5);
    }
    {
        {
            uint8_t t18 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l6), ((uint8_t *)&F.l1), 32);
            }
            {
                void * t19 = gm_l0;
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 16));
                gm_ta6d02vm4prht t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
                gm_b0_1 t23 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t19, t20, &t22, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l5), t24);
                ((uint8_t *)&gm_l5)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t25 = gm_l0;
    void * t26 = gm_l2;
    gm_b16_8 t27 = gm_f_cond_99ajlhk((void *)NULL, cx, NULL, t25, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t27;
    {
        void * t28 = gm_l0;
        gm_t1qr0p6kln6tf t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)0ULL));
        uint32_t t30 = gm_f_new_label_3207tcb((void *)NULL, cx, NULL, t28, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l5)), ((uint8_t)1), t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t30;
    }
    void * t31 = gm_l0;
    void * t32 = gm_l3;
    void * t33 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t31, t32, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t33;
    {
        void * t34 = gm_l0;
        void * t35 = (void *)(((uint8_t *)t34) + 216);
        gm_te5gbhu3us3k4 t36;
        gm_f_pop_ruvva9t((void *)&t36, t35);
    }
    void * t37 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t37);
    gm_l10 = ((uint8_t)1);
    gm_b16_8 t38 = gm_l7;
    gm_l11 = t38;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t39 = gm_l12;
            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb3;
            }
            {
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t44 = gm_l12;
                {
                    {
                        memmove(((uint8_t *)&gm_l13), (((uint8_t *)t42) + (uintptr_t)t44 * 24), 24);
                        {
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)0ULL));
                                if (!t46) {
                                    goto gm_lb9;
                                }
                                void * t47 = GM_LD(void *, (((uint8_t *)&gm_l13) + 8));
                                gm_l14 = t47;
                                {
                                    void * t48 = gm_l14;
                                    uint8_t t49 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 0));
                                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)3ULL));
                                    if (t50) {
                                        uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t48) + 8) + 8));
                                        t50 = (uint8_t)(t51 == ((uint8_t)1));
                                    }
                                    uint8_t t52 = (uint8_t)(!t50);
                                    gm_tmun1frmr8p8u t53 = GM_LD(gm_tmun1frmr8p8u, (((uint8_t *)t48) + 8));
                                    gm_tmun1frmr8p8u t54;
                                    memset(&t54, 0, sizeof t54);
                                    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)3ULL));
                                    GM_ST(uint8_t, ((uint8_t *)&t54 + 8), ((uint8_t)1));
                                    if (t52) {
                                        gm_l10 = ((uint8_t)0);
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            {
                                uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)1ULL));
                                if (!t56) {
                                    goto gm_lb10;
                                }
                                gm_l10 = ((uint8_t)0);
                                goto gm_lb8;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 987, 9);
                        }
gm_lb8:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src276s8986o4r3, 986, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t57 = gm_l12;
            uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
            uint64_t t60 = r58;
            gm_l12 = t60;
        }
    }
gm_lb3:;
    void * t61 = gm_l0;
    uint32_t t62 = gm_l8;
    uint8_t t63 = gm_f_forget_label_breaks_vl4mn72(t61, t62);
    gm_l15 = t63;
    {
        {
            uint8_t t64 = gm_l10;
            if (!t64) {
                goto gm_lb12;
            }
            uint8_t t65 = gm_l15;
            uint8_t t66 = (uint8_t)!t65;
            if (!t66) {
                goto gm_lb12;
            }
            void * t67 = gm_l0;
            void * t68 = GM_LD(void *, ((uint8_t *)t67));
            void * t69 = (void *)(((uint8_t *)t68) + 8);
            gm_t88rcucg1b7uk t70 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t70;
            goto gm_lb11;
        }
gm_lb12:;
        void * t71 = gm_l0;
        void * t72 = GM_LD(void *, ((uint8_t *)t71));
        void * t73 = (void *)(((uint8_t *)t72) + 8);
        gm_t88rcucg1b7uk t74 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t74;
    }
gm_lb11:;
    {
        {
            void * t75 = gm_l9;
            uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t75) + 8) + 0));
            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)45ULL));
            if (!t77) {
                goto gm_lb14;
            }
            void * t78 = GM_LD(void *, ((((uint8_t *)t75) + 8) + 8));
            gm_l17 = t78;
            {
                gm_t88rcucg1b7uk t79 = gm_l16;
                uint32_t t80 = gm_l8;
                gm_b16_8 t81 = gm_l7;
                void * t82 = gm_l17;
                gm_t710lsrq1m8gk t83;
                GM_ST(uint32_t, (uint8_t *)&t83 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t83 + 0), t80);
                GM_ST(gm_b16_8, ((uint8_t *)&t83 + 8), t81);
                GM_ST(void *, ((uint8_t *)&t83 + 24), t82);
                GM_ST(void *, ((uint8_t *)&t83 + 32), ((void *)0));
                gm_tl874t2atnlh3 t84 = gm_l4;
                gm_tmun1frmr8p8u t85;
                GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t85 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t85 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)47ULL));
                GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t85 + 8), t83);
                void * t86 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t79, &t85, t84);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t86;
                goto gm_fret;
            }
        }
gm_lb14:;
        void * t87 = gm_l9;
        F.ret = t87;
        goto gm_fret;
        F.ret = ((void *)0);
        goto gm_fret;
    }
gm_lb13:;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
