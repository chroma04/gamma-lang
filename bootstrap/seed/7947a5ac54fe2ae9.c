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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint64_t f0; gm_b16_8 f1; uint64_t f2; uint64_t f3; uint64_t f4; } gm_t9576g2ksa02i;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; gm_b16_8 v1; } f1; } gm_tabb710d9mq2e;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; } f1; } gm_tftb1odc739t5;
typedef struct { gm_tf5srh4mp4b3i f0; uint8_t f1; uint8_t pe[7]; } gm_th3eueiipivq6;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 a[13]; } gm_to3egdmutldm9;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t9576g2ksa02i) == 48 && _Alignof(gm_t9576g2ksa02i) == 8 && offsetof(gm_t9576g2ksa02i, f0) == 0 && offsetof(gm_t9576g2ksa02i, f1) == 8 && offsetof(gm_t9576g2ksa02i, f2) == 24 && offsetof(gm_t9576g2ksa02i, f3) == 32 && offsetof(gm_t9576g2ksa02i, f4) == 40, "layout of `Hit`");
_Static_assert(sizeof(gm_tabb710d9mq2e) == 24 && _Alignof(gm_tabb710d9mq2e) == 8 && offsetof(gm_tabb710d9mq2e, f0) == 0 && offsetof(gm_tabb710d9mq2e, f1) == 8, "layout of `AllocError![]u8`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint64_t f0; gm_t9576g2ksa02i f1; } gm_tbi40uqd2g9mb;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(i: usize, x: string)`");
_Static_assert(sizeof(gm_tftb1odc739t5) == 2 && _Alignof(gm_tftb1odc739t5) == 1 && offsetof(gm_tftb1odc739t5, f0) == 0 && offsetof(gm_tftb1odc739t5, f1) == 1, "layout of `AllocError!()`");
_Static_assert(sizeof(gm_th3eueiipivq6) == 24 && _Alignof(gm_th3eueiipivq6) == 8 && offsetof(gm_th3eueiipivq6, f0) == 0 && offsetof(gm_th3eueiipivq6, f1) == 16, "layout of `(len: ?u64, is_const: bool)`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_to3egdmutldm9) == 208 && _Alignof(gm_to3egdmutldm9) == 8 && offsetof(gm_to3egdmutldm9, a) == 0, "layout of `[13]string`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tbi40uqd2g9mb) == 56 && _Alignof(gm_tbi40uqd2g9mb) == 8 && offsetof(gm_tbi40uqd2g9mb, f0) == 0 && offsetof(gm_tbi40uqd2g9mb, f1) == 8, "layout of `(i: usize, x: Hit)`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
struct gm_fr_bit_4atmqvl {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_closer_mh4dmk6 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_count_lines_02ehtfn {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_empty_slice_0lkule6_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5257boe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_7vg4st5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_h01bk8b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_v9rrumf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_word_char_v7sf8ut {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_word_query_s2sneu9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_line_end_1mq27me {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_14sicke_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_l7soq92 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lower_7goegs9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_lowered_hjd29r4 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_print_in_order_ppiu4v9 {
    gm_frame h;
    gm_t9576g2ksa02i l7; /* h */
    uint64_t ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_8cklqk5_2 {
    gm_frame h;
    gm_t9576g2ksa02i l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_e74o40m {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_4bv7c2g {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_gpvm1qb_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_search_phrase_jl80jjo {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* hits */
    uint64_t ret;
};
struct gm_fr_search_u6fe85u {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* ts */
    gm_trqfvmjtt4sij l6; /* hits */
    gm_trqfvmjtt4sij l7; /* found */
    gm_t9576g2ksa02i l32; /* h */
    gm_trqfvmjtt4sij l33; /* words */
    gm_tl7hpf5nlilqq l36; /* t */
    gm_t9576g2ksa02i l42; /* h */
    uint64_t ret;
};
struct gm_fr_sort_by_lh24ei9_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_term_at_dupk41n {
    gm_frame h;
    gm_th3eueiipivq6 ret;
};
struct gm_fr_terms_gfuh3dq {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* words */
    gm_trqfvmjtt4sij l3; /* content */
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 l12; /* w */
    gm_trqfvmjtt4sij l13; /* alts */
    uint8_t l17; /* in_group */
    gm_trqfvmjtt4sij ret;
    gm_b0_1 w0;
    gm_b0_1 w4;
    gm_b0_1 w5;
};
struct gm_fr_write_772g56u {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_ht3dl5b {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_ppc3mrq {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_qk9anl0 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint64_t gm_f_bit_4atmqvl(uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_closer_mh4dmk6(void * a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_count_lines_02ehtfn(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_0lkule6_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5257boe(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_excerpt_o9uoguk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sfrf54a(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_ojgi3et_sqnh4gi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ignore_case_bt2enjl(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7vg4st5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h01bk8b(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_v9rrumf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_innermost_a1517a6(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_introsort_se56bco_2(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_is_word_char_v7sf8ut(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_word_query_s2sneu9(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_join_sfknljb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_line_end_1mq27me(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_14sicke_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_l7soq92(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint8_t gm_f_lower_7goegs9(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_lowered_hjd29r4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_make_fill_0270bvg(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) uint64_t gm_f_print_in_order_ppiu4v9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_3ef746b(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7o6oubd(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_8cklqk5_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_e74o40m(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_t83rg2m(void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_0jmnnpk(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_3cp9o8d(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_4bv7c2g(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_gpvm1qb_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_hvk9f35(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_raw_4ag1s1i(void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint64_t gm_f_search_phrase_jl80jjo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint64_t gm_f_search_u6fe85u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_sort_by_lh24ei9_2(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_any_6nsc54n_se8fs4l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_term_at_dupk41n(void *gm_out, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_th3eueiipivq6 gm_f_term_at_dupk41n_c(gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) void gm_f_terms_gfuh3dq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_2venbiq(void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_772g56u(void * a0, const void * a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_bigf9mn(void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_ht3dl5b(void * a0, const void * a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_jog5i62(void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_ppc3mrq(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_qk9anl0(void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_vq1ifl4(void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
extern uint8_t gm_c1mv04v38s9[8] __attribute__((aligned(8)));
extern uint8_t gm_c9a87dvere7[8] __attribute__((aligned(8)));
extern uint8_t gm_ch3cqe8ijcl[208] __attribute__((aligned(8)));
extern uint8_t gm_ciauh9u3dso[416] __attribute__((aligned(8)));
extern void *const gm_hlfgdk0kqlan[];
extern void *const gm_hlkh6elnidvb[];
extern void *const gm_hlv7g8lirbs2[];
extern uint8_t gm_ktf2itiartk[40] __attribute__((aligned(8)));
extern const uint8_t gm_s03pmf867dcsr[2];
extern const uint8_t gm_s6ccueucpa122[6];
extern const uint8_t gm_s8hg242g7rb4l[3];
extern const uint8_t gm_sagh6he4teq7l[9];
extern const uint8_t gm_seccpktgmrevt[2];
extern const uint8_t gm_sfo19hqlga696[50];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sojrsac6g2l0o[3];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_src69n5c58f170g[];
extern const char gm_srcfsgd7am8l08o[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_svqvs1iu5s8su[68];
extern const gm_tmpl gm_tpl1u24a06iag0n;
extern const gm_tmpl gm_tpl45q9srugpqts;
extern const gm_tmpl gm_tpl68ptcev1olm6;
extern const gm_tmpl gm_tplcs4vcik4uqk1;
extern const gm_type gm_tyo86ks9qkvt;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b) {
    if (a[8] != b[8]) return false;
    return !a[8] || gm_eq6groq37ram(a, b);
}
inline __attribute__((aligned(4))) uint64_t gm_f_bit_4atmqvl(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bit_4atmqvl F;
    uint64_t gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 41u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint8_t t3 = ((uint8_t)(((uint8_t)t2) & (((uint8_t)1 << 6) - 1)));
    unsigned __int128 n4 = (unsigned __int128)t3;
    if (n4 >= 64) gm_trap_shift((uint64_t)n4, "u64", gm_srcfsgd7am8l08o, 224, 31);
    uint64_t r5 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n4);
    bool o6 = (uint64_t)(r5 >> (int)n4) != ((uint64_t)1ULL);
    if (o6) gm_trap("integer overflow in `<<`", gm_srcfsgd7am8l08o, 224, 31);
    uint64_t t7 = r5;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_0lkule6_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_0lkule6_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5257boe(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_5257boe F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7vg4st5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_7vg4st5 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* g */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l2;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l12));
            uint8_t t7 = (!gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                void * t8 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l13);
                gm_b16_8 t9 = gm_l1;
                gm_tftb1odc739t5 t10 = gm_f_push_3ef746b(t8, t9);
                gm_l2 = t10;
                uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
                if (!t11) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l2) + 1, gm_srcfsgd7am8l08o, 101, 37);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 100, 17);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h01bk8b(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_h01bk8b F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* g */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l12));
            uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
            if (t7) {
                GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l17), ((uint8_t)1));
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 96, 13);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_v9rrumf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_v9rrumf F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* w */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l2;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = (t5 > ((uint64_t)0ULL));
            if (t6) {
                void * t7 = (void *)((uint8_t *)&((struct gm_fr_terms_gfuh3dq *)((&F.h)->up))->l1);
                gm_b16_8 t8 = gm_l1;
                gm_b16_8 t9 = gm_f_lowered_hjd29r4((void *)NULL, cx, NULL, t8);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tftb1odc739t5 t10 = gm_f_push_3ef746b(t7, t9);
                gm_l2 = t10;
                uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
                if (!t11) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l2) + 1, gm_srcfsgd7am8l08o, 81, 24);
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 80, 5);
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
inline __attribute__((aligned(4))) uint64_t gm_f_line_end_1mq27me(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_line_end_1mq27me F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* pos */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t5 = gm_l1;
    gm_l2 = t5;
    {
        for (;;) {
            uint64_t t6 = gm_l2;
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t8 = (t6 < t7);
            if (!t8) {
                goto gm_lb1;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t11 = gm_l2;
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t9) + (uintptr_t)t11 * 1));
            uint8_t t13 = (!(t12 == ((uint8_t)10ULL)));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l2;
                uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
                if (o16) gm_trap("integer overflow in `+`", gm_src69n5c58f170g, 86, 50);
                uint64_t t17 = r15;
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_14sicke_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_14sicke_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_0lkule6_2();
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
inline __attribute__((aligned(4))) void gm_f_list_l7soq92(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_l7soq92 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5257boe();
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
inline __attribute__((aligned(4))) uint8_t gm_f_lower_7goegs9(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lower_7goegs9 F;
    uint8_t gm_l0; /* c */
    uint8_t gm_l1; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 17u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t t2 = gm_l0;
    gm_l1 = t2;
    uint8_t t3 = gm_l1;
    uint8_t t4 = (((uint8_t)65ULL) <= t3);
    if (t4) {
        uint8_t t5 = gm_l1;
        uint8_t t6 = (t5 <= ((uint8_t)90ULL));
        gm_l3 = t6;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l3;
    if (t7) {
        uint8_t t8 = gm_l0;
        uint8_t r9; bool o10 = __builtin_sub_overflow(t8, ((uint8_t)65ULL), &r9);
        if (o10) gm_trap("integer overflow in `-`", gm_srcfsgd7am8l08o, 67, 49);
        uint8_t t11 = r9;
        uint8_t r12; bool o13 = __builtin_add_overflow(t11, ((uint8_t)97ULL), &r12);
        if (o13) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 67, 49);
        uint8_t t14 = r12;
        gm_l2 = t14;
    } else {
        uint8_t t15 = gm_l0;
        gm_l2 = t15;
    }
    uint8_t t16 = gm_l2;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_3ef746b(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_3ef746b F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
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
        gm_b16_8 t9 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_0jmnnpk(t8, ((uint64_t)1ULL), t10);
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
    gm_b16_8 t18 = gm_l1;
    GM_ST(gm_b16_8, (((uint8_t *)t16) + (uintptr_t)t17 * 16), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
    GM_ST(gm_b16_8, ((uint8_t *)t19), t27);
    gm_tftb1odc739t5 t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
    ((uint8_t *)&t28)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t28 + 1), GM_ZERO(gm_b0_1));
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7o6oubd(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_hvk9f35(t8, ((uint64_t)1ULL), t10);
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
    uint64_t t18 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t16) + (uintptr_t)t17 * 8), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
    GM_ST(gm_b16_8, ((uint8_t *)t19), t27);
    gm_tftb1odc739t5 t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
    ((uint8_t *)&t28)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t28 + 1), GM_ZERO(gm_b0_1));
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_8cklqk5_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_8cklqk5_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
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
        gm_b16_8 t9 = gm_f_empty_slice_0lkule6_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_gpvm1qb_2(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 48), ((uint8_t *)a1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_e74o40m(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_e74o40m F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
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
        gm_b16_8 t9 = gm_f_empty_slice_5257boe();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_4bv7c2g(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 56), ((uint8_t *)a1), 56);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_t83rg2m(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_t83rg2m F;
    void * gm_l0; /* l */
    uint8_t gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_3cp9o8d(t8, ((uint64_t)1ULL), t10);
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
    uint8_t t18 = gm_l1;
    GM_ST(uint8_t, (((uint8_t *)t16) + (uintptr_t)t17 * 1), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
    GM_ST(gm_b16_8, ((uint8_t *)t19), t27);
    gm_tftb1odc739t5 t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
    ((uint8_t *)&t28)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t28 + 1), GM_ZERO(gm_b0_1));
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_0jmnnpk(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_0jmnnpk F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_3cp9o8d(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_3cp9o8d F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_4bv7c2g(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_4bv7c2g F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_gpvm1qb_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_gpvm1qb_2 F;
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_hvk9f35(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_hvk9f35 F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sort_by_lh24ei9_2(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_lh24ei9_2 F;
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
    gm_f_introsort_se56bco_2(t2, t3);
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_772g56u(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_772g56u F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sagh6he4teq7l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_tftb1odc739t5 t4 = gm_f_write_2venbiq(t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl68ptcev1olm6), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_ht3dl5b(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_ht3dl5b F;
    void * gm_l0; /* l */
    gm_tf1bjg81u0glv gm_l1; /* args */
    GM_STACK_CHECK(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svqvs1iu5s8su));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_tftb1odc739t5 t4 = gm_f_write_bigf9mn(t2, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a1)), ((void *)&gm_tplcs4vcik4uqk1), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_ppc3mrq(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_ppc3mrq F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s6ccueucpa122));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tpl1u24a06iag0n), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_qk9anl0(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_qk9anl0 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sfo19hqlga696));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(49));
    gm_tftb1odc739t5 t5 = gm_f_write_vq1ifl4(t2, t3, ((void *)&gm_tpl45q9srugpqts), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_bit_4atmqvl(uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_closer_mh4dmk6(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_closer_mh4dmk6 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 24));
    void * t4 = gm_l1;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
    uint8_t t6 = (!(t3 == t5));
    if (t6) {
        void * t7 = gm_l0;
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 24));
        void * t9 = gm_l1;
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
        uint8_t t11 = (t8 > t10);
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 32));
    void * t14 = gm_l1;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 32));
    uint8_t t16 = (!(t13 == t15));
    if (t16) {
        void * t17 = gm_l0;
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t17) + 32));
        void * t19 = gm_l1;
        uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 32));
        uint8_t t21 = (t18 > t20);
        F.ret = t21;
        goto gm_fret;
    }
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t22) + 8) + 8));
    void * t24 = gm_l1;
    uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 8) + 8));
    uint8_t t26 = (!(t23 == t25));
    if (t26) {
        void * t27 = gm_l0;
        uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
        void * t29 = gm_l1;
        uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t29) + 8) + 8));
        uint8_t t31 = (t28 < t30);
        F.ret = t31;
        goto gm_fret;
    }
    void * t32 = gm_l0;
    uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)t32));
    void * t34 = gm_l1;
    uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)t34));
    uint8_t t36 = (t33 < t35);
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_count_lines_02ehtfn(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_count_lines_02ehtfn F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 165u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)1ULL);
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
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
                        gm_l4 = t14;
                        uint8_t t15 = gm_l4;
                        uint8_t t16 = ((t15 == ((uint8_t)10ULL)));
                        if (t16) {
                            uint64_t t17 = gm_l1;
                            uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
                            if (o19) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 237, 24);
                            uint64_t t20 = r18;
                            gm_l1 = t20;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 236, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l3;
            uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
            uint64_t t24 = r22;
            gm_l3 = t24;
        }
    }
gm_lb1:;
    uint64_t t25 = gm_l1;
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_7vg4st5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h01bk8b(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_v9rrumf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_word_char_v7sf8ut(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_word_char_v7sf8ut F;
    uint8_t gm_l0; /* c */
    uint8_t gm_l1; /* <tmp> */
    uint8_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 39u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t t2 = gm_l0;
    gm_l1 = t2;
    uint8_t t3 = gm_l1;
    uint8_t t4 = (((uint8_t)97ULL) <= t3);
    if (t4) {
        uint8_t t5 = gm_l1;
        uint8_t t6 = (t5 <= ((uint8_t)122ULL));
        gm_l8 = t6;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l8;
    if (t7) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint8_t t8 = gm_l0;
        gm_l2 = t8;
        uint8_t t9 = gm_l2;
        uint8_t t10 = (((uint8_t)65ULL) <= t9);
        if (t10) {
            uint8_t t11 = gm_l2;
            uint8_t t12 = (t11 <= ((uint8_t)90ULL));
            gm_l9 = t12;
        } else {
            gm_l9 = ((uint8_t)0);
        }
        uint8_t t13 = gm_l9;
        gm_l7 = t13;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint8_t t15 = gm_l0;
        gm_l3 = t15;
        uint8_t t16 = gm_l3;
        uint8_t t17 = (((uint8_t)48ULL) <= t16);
        if (t17) {
            uint8_t t18 = gm_l3;
            uint8_t t19 = (t18 <= ((uint8_t)57ULL));
            gm_l10 = t19;
        } else {
            gm_l10 = ((uint8_t)0);
        }
        uint8_t t20 = gm_l10;
        gm_l6 = t20;
    }
    uint8_t t21 = gm_l6;
    if (t21) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t22 = gm_l0;
        uint8_t t23 = ((t22 == ((uint8_t)95ULL)));
        gm_l5 = t23;
    }
    uint8_t t24 = gm_l5;
    if (t24) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t25 = gm_l0;
        uint8_t t26 = (t25 >= ((uint8_t)128ULL));
        gm_l4 = t26;
    }
    uint8_t t27 = gm_l4;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_word_query_s2sneu9(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_word_query_s2sneu9 F;
    gm_b16_8 gm_l0; /* query */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_b16_8 t7 = gm_l0;
    gm_l1 = t7;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l2;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t13 = gm_l2;
                {
                    {
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
                        gm_l3 = t14;
                        uint8_t t15 = gm_l3;
                        uint8_t t16 = gm_f_is_word_char_v7sf8ut(t15);
                        if (t16) {
                            gm_l5 = ((uint8_t)1);
                        } else {
                            uint8_t t17 = gm_l3;
                            uint8_t t18 = ((t17 == ((uint8_t)32ULL)));
                            gm_l5 = t18;
                        }
                        uint8_t t19 = gm_l5;
                        if (t19) {
                            gm_l4 = ((uint8_t)1);
                        } else {
                            uint8_t t20 = gm_l3;
                            uint8_t t21 = ((t20 == ((uint8_t)45ULL)));
                            gm_l4 = t21;
                        }
                        uint8_t t22 = gm_l4;
                        uint8_t t23 = (uint8_t)!t22;
                        if (t23) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 59, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l2;
            uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
            uint64_t t27 = r25;
            gm_l2 = t27;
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
extern __attribute__((aligned(4))) uint8_t gm_f_lower_7goegs9(uint8_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lowered_hjd29r4(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lowered_hjd29r4 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l5;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t7;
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
                        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
                        gm_l4 = t15;
                        void * t16 = (void *)((uint8_t *)&F.l1);
                        uint8_t t17 = gm_l4;
                        uint8_t t18 = gm_f_lower_7goegs9(t17);
                        gm_tftb1odc739t5 t19 = gm_f_push_t83rg2m(t16, t18);
                        gm_l5 = t19;
                        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                        if (!t20) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l5) + 1, gm_srcfsgd7am8l08o, 72, 18);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 72, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l3;
            uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
            uint64_t t24 = r22;
            gm_l3 = t24;
        }
    }
gm_lb1:;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_print_in_order_ppiu4v9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_print_in_order_ppiu4v9 F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* secs */
    gm_b16_8 gm_l2; /* hits */
    gm_tf5srh4mp4b3i gm_l3; /* current */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* n */
    uint64_t gm_l8; /* i */
    GM_STACK_CHECK(&F, 675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tbi40uqd2g9mb gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tftb1odc739t5 gm_l11;
    gm_tftb1odc739t5 gm_l12;
    gm_tftb1odc739t5 gm_l13;
    gm_tf5srh4mp4b3i t9;
    memset(&t9, 0, sizeof t9);
    gm_l3 = t9;
    gm_b16_8 t10 = gm_l2;
    gm_l4 = t10;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t14 = gm_l5;
                    void * t15 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t17 = gm_l5;
                    gm_t9576g2ksa02i t18 = GM_LD(gm_t9576g2ksa02i, (((uint8_t *)t15) + (uintptr_t)t17 * 48));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l9 + 0), t14);
                    GM_ST(gm_t9576g2ksa02i, ((uint8_t *)&gm_l9 + 8), t18);
                }
                {
                    {
                        uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l6 = t19;
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l9) + 8), 48);
                        {
                            {
                                gm_b16_8 t20 = gm_l1;
                                uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                                gm_tf5srh4mp4b3i t22 = gm_f_innermost_a1517a6(t20, t21);
                                gm_l10 = t22;
                                uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                                gm_l8 = t24;
                                gm_tf5srh4mp4b3i t25 = gm_l3;
                                uint64_t t26 = gm_l8;
                                gm_tf5srh4mp4b3i t27;
                                GM_ST(uint8_t, (uint8_t *)&t27 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t27 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t27 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t27), t26);
                                ((uint8_t *)&t27)[8] = 1;
                                uint8_t t28 = (!gm_eq7mri15hk78(((uint8_t *)&t25), ((uint8_t *)&t27)));
                                if (t28) {
                                    uint64_t t29 = gm_l6;
                                    uint8_t t30 = (t29 > ((uint64_t)0ULL));
                                    if (t30) {
                                        void * t31 = gm_l0;
                                        gm_tftb1odc739t5 t32 = gm_f_push_t83rg2m(t31, ((uint8_t)10ULL));
                                        gm_l11 = t32;
                                        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                                        if (!t33) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l11) + 1, gm_srcfsgd7am8l08o, 249, 28);
                                    }
                                    void * t34 = gm_l0;
                                    void * t35 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t37 = gm_l8;
                                    if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srcfsgd7am8l08o, 250, 39);
                                    gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 56));
                                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t41 = gm_l8;
                                    if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcfsgd7am8l08o, 250, 51);
                                    gm_b16_8 t42 = GM_LD(gm_b16_8, ((((uint8_t *)t39) + (uintptr_t)t41 * 56) + 16));
                                    gm_t6j6smj7qoctu t43;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t38);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t42);
                                    gm_tftb1odc739t5 t44 = gm_f_write_772g56u(t34, &t43);
                                    gm_l12 = t44;
                                    uint8_t t45 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                                    if (!t45) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 1, gm_srcfsgd7am8l08o, 250, 17);
                                    uint64_t t46 = gm_l8;
                                    gm_tf5srh4mp4b3i t47;
                                    GM_ST(uint8_t, (uint8_t *)&t47 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t47 + 10, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&t47), t46);
                                    ((uint8_t *)&t47)[8] = 1;
                                    gm_l3 = t47;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t48 = gm_l0;
                        gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 8));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 40));
                        gm_b16_8 t51 = gm_f_excerpt_o9uoguk((void *)NULL, cx, NULL, t49, t50, ((uint64_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t52;
                        GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t51);
                        gm_tftb1odc739t5 t53 = gm_f_write_ppc3mrq(t48, t52);
                        gm_l13 = t53;
                        uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                        if (!t54) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l13) + 1, gm_srcfsgd7am8l08o, 254, 9);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 246, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t55 = gm_l5;
            uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
            uint64_t t58 = r56;
            gm_l5 = t58;
        }
    }
gm_lb1:;
    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    F.ret = t59;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_search_phrase_jl80jjo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_search_phrase_jl80jjo F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l2; /* secs */
    gm_b16_8 gm_l3; /* phrase */
    uint64_t gm_l5; /* pos */
    uint64_t gm_l6; /* eol */
    gm_b16_8 gm_l7; /* line */
    uint64_t gm_l8; /* at */
    GM_STACK_CHECK(&F, 519u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tftb1odc739t5 gm_l10;
    gm_trqfvmjtt4sij t7;
    gm_f_list_14sicke_2((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t7;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l5;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t11 = gm_l1;
                uint64_t t12 = gm_l5;
                uint64_t t13 = gm_f_line_end_1mq27me(t11, t12);
                gm_l6 = t13;
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t16 = gm_l5;
                uint64_t t17 = gm_l6;
                uint64_t t18 = (uintptr_t)t16;
                uint64_t t19 = (uintptr_t)t17;
                if (t18 > t19 || t19 > (uintptr_t)t15) gm_trap_slice(t18, t19, t15, gm_srcfsgd7am8l08o, 266, 17);
                uint64_t t20 = ((uintptr_t)t17) - (uintptr_t)t16;
                gm_b16_8 t21;
                GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t14 + (uintptr_t)t16 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
                gm_l7 = t21;
                {
                    {
                        gm_b16_8 t22 = gm_l7;
                        gm_b16_8 t23 = gm_l3;
                        gm_tf5srh4mp4b3i t24 = gm_f_find_ignore_case_bt2enjl(t22, t23);
                        gm_l9 = t24;
                        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                        if (!t25) {
                            goto gm_lb5;
                        }
                        uint64_t t26 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l8 = t26;
                        void * t27 = (void *)((uint8_t *)&F.l4);
                        uint64_t t28 = gm_l5;
                        gm_b16_8 t29 = gm_l7;
                        uint64_t t30 = gm_l8;
                        gm_t9576g2ksa02i t31;
                        GM_ST(uint64_t, ((uint8_t *)&t31 + 0), t28);
                        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 8), t29);
                        GM_ST(uint64_t, ((uint8_t *)&t31 + 24), ((uint64_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t31 + 32), ((uint64_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t31 + 40), t30);
                        gm_tftb1odc739t5 t32 = gm_f_push_8cklqk5_2(t27, &t31);
                        gm_l10 = t32;
                        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                        if (!t33) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l10) + 1, gm_srcfsgd7am8l08o, 267, 55);
                        goto gm_lb4;
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t34 = gm_l6;
                uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
                if (o36) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 268, 15);
                uint64_t t37 = r35;
                gm_l5 = t37;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t38 = gm_l0;
    gm_b16_8 t39 = gm_l2;
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
    uint64_t t42 = gm_f_print_in_order_ppiu4v9((void *)NULL, cx, NULL, t38, t39, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t42;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_search_u6fe85u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_search_u6fe85u F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    gm_b16_8 gm_l2; /* secs */
    gm_b16_8 gm_l3; /* query */
    uint64_t gm_l5; /* n */
    gm_b16_8 gm_l8; /* df */
    uint64_t gm_l9; /* pos */
    uint64_t gm_l10; /* eol */
    gm_b16_8 gm_l11; /* line */
    uint64_t gm_l12; /* bits */
    uint64_t gm_l13; /* count */
    uint64_t gm_l14; /* first */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* k */
    gm_tf5srh4mp4b3i gm_l18; /* m */
    void * gm_l19; /* <tmp> */
    uint64_t gm_l20; /* total */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* i */
    uint64_t gm_l24; /* s */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    uint64_t gm_l28; /* w */
    uint64_t gm_l29; /* complete */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l37; /* candidates */
    gm_b16_8 gm_l38; /* shown */
    gm_tf5srh4mp4b3i gm_l39; /* current */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l43; /* i */
    GM_STACK_CHECK(&F, 2909u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tabb710d9mq2e gm_l44;
    gm_th3eueiipivq6 gm_l45;
    gm_tftb1odc739t5 gm_l46;
    gm_tftb1odc739t5 gm_l47;
    uint64_t gm_l48;
    gm_tftb1odc739t5 gm_l49;
    gm_tabb710d9mq2e gm_l50;
    gm_tftb1odc739t5 gm_l51;
    gm_tf5srh4mp4b3i gm_l52;
    gm_tftb1odc739t5 gm_l53;
    gm_tftb1odc739t5 gm_l54;
    gm_tabb710d9mq2e gm_l55;
    gm_tftb1odc739t5 gm_l56;
    {
        gm_b16_8 t39 = gm_l3;
        uint8_t t40 = gm_f_is_word_query_s2sneu9(t39);
        uint8_t t41 = (uint8_t)!t40;
        if (t41) {
            void * t42 = gm_l0;
            gm_b16_8 t43 = gm_l1;
            gm_b16_8 t44 = gm_l2;
            gm_b16_8 t45 = gm_l3;
            uint64_t t46 = gm_f_search_phrase_jl80jjo((void *)NULL, cx, NULL, t42, t43, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t46;
            goto gm_fret;
        }
        gm_b16_8 t47 = gm_l3;
        gm_f_terms_gfuh3dq((void *)&F.l4, (void *)NULL, cx, NULL, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)gm_c9a87dvere7));
        uint64_t t50 = (t48 < t49 ? t48 : t49);
        gm_l5 = t50;
        uint64_t t51 = gm_l5;
        uint8_t t52 = ((t51 == ((uint64_t)0ULL)));
        if (t52) {
            F.ret = ((uint64_t)0ULL);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t53;
        gm_f_list_14sicke_2((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t53;
        gm_trqfvmjtt4sij t54;
        gm_f_list_kl0t9m0((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t54;
        uint64_t t55 = gm_l5;
        gm_f_make_fill_0270bvg((void *)&gm_l44, (void *)NULL, cx, NULL, t55, ((uint64_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktf2itiartk)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t56 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
        if (!t56) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l44) + 8, gm_srcfsgd7am8l08o, 158, 11);
        gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
        gm_l8 = t57;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t58 = gm_l9;
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t60 = (t58 < t59);
                if (!t60) {
                    goto gm_lb1;
                }
                {
                    gm_b16_8 t61 = gm_l1;
                    uint64_t t62 = gm_l9;
                    uint64_t t63 = gm_f_line_end_1mq27me(t61, t62);
                    gm_l10 = t63;
                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t66 = gm_l9;
                    uint64_t t67 = gm_l10;
                    uint64_t t68 = (uintptr_t)t66;
                    uint64_t t69 = (uintptr_t)t67;
                    if (t68 > t69 || t69 > (uintptr_t)t65) gm_trap_slice(t68, t69, t65, gm_srcfsgd7am8l08o, 162, 17);
                    uint64_t t70 = ((uintptr_t)t67) - (uintptr_t)t66;
                    gm_b16_8 t71;
                    GM_ST(void *, (uint8_t *)&t71, (void *)(((uint8_t *)t64 + (uintptr_t)t66 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(t70));
                    gm_l11 = t71;
                    gm_l12 = ((uint64_t)0ULL);
                    gm_l13 = ((uint64_t)0ULL);
                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    gm_l14 = t72;
                    gm_l16 = ((uint64_t)0ULL);
                    uint64_t t73 = gm_l5;
                    gm_l15 = t73;
                    {
                        for (;;) {
                            uint64_t t74 = gm_l16;
                            uint64_t t75 = gm_l15;
                            uint8_t t76 = (t74 < t75);
                            if (!t76) {
                                goto gm_lb4;
                            }
                            {
                                {
                                    {
                                        uint64_t t77 = gm_l16;
                                        gm_l17 = t77;
                                        {
                                            {
                                                gm_b16_8 t78 = gm_l11;
                                                void * t79 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                uint64_t t81 = gm_l17;
                                                if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_srcfsgd7am8l08o, 167, 36);
                                                void * t82 = (void *)(((uint8_t *)t79) + (uintptr_t)t81 * 56);
                                                gm_f_term_at_dupk41n((void *)&gm_l45, t78, t82);
                                                uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l45))[16] != 0);
                                                if (!t83) {
                                                    goto gm_lb10;
                                                }
                                                gm_tf5srh4mp4b3i t84 = GM_LD(gm_tf5srh4mp4b3i, ((uint8_t *)&gm_l45));
                                                gm_l18 = t84;
                                                uint64_t t85 = gm_l12;
                                                uint64_t t86 = gm_l17;
                                                uint64_t t87 = gm_f_bit_4atmqvl(t86);
                                                uint64_t t88 = (uint64_t)(t85 | t87);
                                                gm_l12 = t88;
                                                uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 8));
                                                if (t89) {
                                                    uint64_t t90 = gm_l12;
                                                    uint64_t t91 = gm_l17;
                                                    uint64_t t92 = GM_LD(uint64_t, ((uint8_t *)gm_c9a87dvere7));
                                                    uint64_t r93; bool o94 = __builtin_add_overflow(t91, t92, &r93);
                                                    if (o94) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 169, 46);
                                                    uint64_t t95 = r93;
                                                    uint64_t t96 = gm_f_bit_4atmqvl(t95);
                                                    uint64_t t97 = (uint64_t)(t90 | t96);
                                                    gm_l12 = t97;
                                                }
                                                uint64_t t98 = gm_l13;
                                                uint64_t r99; bool o100 = __builtin_add_overflow(t98, ((uint64_t)1ULL), &r99);
                                                if (o100) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 170, 17);
                                                uint64_t t101 = r99;
                                                gm_l13 = t101;
                                                void * t102 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                uint64_t t104 = gm_l17;
                                                if ((uintptr_t)t104 >= (uintptr_t)(t103)) gm_trap_index((uintptr_t)t104, t103, gm_srcfsgd7am8l08o, 171, 17);
                                                void * t105 = (void *)(((uint8_t *)t102) + (uintptr_t)t104 * 8);
                                                gm_l19 = t105;
                                                void * t106 = gm_l19;
                                                void * t107 = gm_l19;
                                                uint64_t t108 = GM_LD(uint64_t, ((uint8_t *)t107));
                                                uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)1ULL), &r109);
                                                if (o110) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 171, 17);
                                                uint64_t t111 = r109;
                                                GM_ST(uint64_t, ((uint8_t *)t106), t111);
                                                uint64_t t112 = gm_l14;
                                                uint64_t t113 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                                                uint64_t t114 = (t112 < t113 ? t112 : t113);
                                                gm_l14 = t114;
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                        }
gm_lb9:;
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 166, 9);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t115 = gm_l16;
                            uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)1ULL), &r116);
                            uint64_t t118 = r116;
                            gm_l16 = t118;
                        }
                    }
gm_lb4:;
                    uint64_t t119 = gm_l13;
                    uint8_t t120 = (t119 > ((uint64_t)0ULL));
                    if (t120) {
                        void * t121 = (void *)((uint8_t *)&F.l6);
                        uint64_t t122 = gm_l9;
                        gm_b16_8 t123 = gm_l11;
                        uint64_t t124 = gm_l13;
                        uint64_t t125 = gm_l14;
                        gm_t9576g2ksa02i t126;
                        GM_ST(uint64_t, ((uint8_t *)&t126 + 0), t122);
                        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 8), t123);
                        GM_ST(uint64_t, ((uint8_t *)&t126 + 24), t124);
                        GM_ST(uint64_t, ((uint8_t *)&t126 + 32), ((uint64_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t126 + 40), t125);
                        gm_tftb1odc739t5 t127 = gm_f_push_8cklqk5_2(t121, &t126);
                        gm_l46 = t127;
                        uint8_t t128 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                        if (!t128) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l46) + 1, gm_srcfsgd7am8l08o, 176, 13);
                        void * t129 = (void *)((uint8_t *)&F.l7);
                        uint64_t t130 = gm_l12;
                        gm_tftb1odc739t5 t131 = gm_f_push_7o6oubd(t129, t130);
                        gm_l47 = t131;
                        uint8_t t132 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                        if (!t132) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l47) + 1, gm_srcfsgd7am8l08o, 177, 13);
                    }
                    uint64_t t133 = gm_l10;
                    uint64_t r134; bool o135 = __builtin_add_overflow(t133, ((uint64_t)1ULL), &r134);
                    if (o135) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 179, 15);
                    uint64_t t136 = r134;
                    gm_l9 = t136;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
        uint8_t t138 = ((t137 == ((uint64_t)0ULL)));
        if (t138) {
            F.ret = ((uint64_t)0ULL);
            goto gm_fret;
        }
        gm_b16_8 t139 = gm_l1;
        uint64_t t140 = gm_f_count_lines_02ehtfn(t139);
        gm_l20 = t140;
        gm_l22 = ((uint64_t)0ULL);
        uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
        gm_l21 = t141;
        {
            for (;;) {
                uint64_t t142 = gm_l22;
                uint64_t t143 = gm_l21;
                uint8_t t144 = (t142 < t143);
                if (!t144) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            uint64_t t145 = gm_l22;
                            gm_l23 = t145;
                            gm_l24 = ((uint64_t)0ULL);
                            gm_l26 = ((uint64_t)0ULL);
                            uint64_t t146 = gm_l5;
                            gm_l25 = t146;
                            {
                                for (;;) {
                                    uint64_t t147 = gm_l26;
                                    uint64_t t148 = gm_l25;
                                    uint8_t t149 = (t147 < t148);
                                    if (!t149) {
                                        goto gm_lb16;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t150 = gm_l26;
                                                gm_l27 = t150;
                                                void * t151 = GM_LD(void *, ((uint8_t *)&F.l7));
                                                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                                uint64_t t153 = gm_l23;
                                                if ((uintptr_t)t153 >= (uintptr_t)(t152)) gm_trap_index((uintptr_t)t153, t152, gm_srcfsgd7am8l08o, 186, 16);
                                                uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)t151) + (uintptr_t)t153 * 8));
                                                uint64_t t155 = gm_l27;
                                                uint64_t t156 = gm_f_bit_4atmqvl(t155);
                                                uint64_t t157 = (uint64_t)(t154 & t156);
                                                uint8_t t158 = ((t157 == ((uint64_t)0ULL)));
                                                if (t158) {
                                                    goto gm_lb18;
                                                }
                                                uint64_t t159 = gm_l20;
                                                uint64_t r160; bool o161 = __builtin_mul_overflow(((uint64_t)3ULL), t159, &r160);
                                                if (o161) gm_trap("integer overflow in `*`", gm_srcfsgd7am8l08o, 187, 18);
                                                uint64_t t162 = r160;
                                                void * t163 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                uint64_t t165 = gm_l27;
                                                if ((uintptr_t)t165 >= (uintptr_t)(t164)) gm_trap_index((uintptr_t)t165, t164, gm_srcfsgd7am8l08o, 187, 31);
                                                uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t163) + (uintptr_t)t165 * 8));
                                                uint64_t r167; bool o168 = __builtin_add_overflow(t166, ((uint64_t)1ULL), &r167);
                                                if (o168) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 187, 31);
                                                uint64_t t169 = r167;
                                                if (t169 == 0) gm_trap("division by zero", gm_srcfsgd7am8l08o, 187, 18);
                                                uint64_t t170 = (uint64_t)(t162 / t169);
                                                gm_l28 = t170;
                                                uint64_t t171 = gm_l24;
                                                void * t172 = GM_LD(void *, ((uint8_t *)&F.l7));
                                                uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                                uint64_t t174 = gm_l23;
                                                if ((uintptr_t)t174 >= (uintptr_t)(t173)) gm_trap_index((uintptr_t)t174, t173, gm_srcfsgd7am8l08o, 189, 21);
                                                uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)t172) + (uintptr_t)t174 * 8));
                                                uint64_t t176 = gm_l27;
                                                uint64_t t177 = GM_LD(uint64_t, ((uint8_t *)gm_c9a87dvere7));
                                                uint64_t r178; bool o179 = __builtin_add_overflow(t176, t177, &r178);
                                                if (o179) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 189, 36);
                                                uint64_t t180 = r178;
                                                uint64_t t181 = gm_f_bit_4atmqvl(t180);
                                                uint64_t t182 = (uint64_t)(t175 & t181);
                                                uint8_t t183 = (!(t182 == ((uint64_t)0ULL)));
                                                if (t183) {
                                                    uint64_t t184 = gm_l28;
                                                    gm_l48 = t184;
                                                } else {
                                                    uint64_t t185 = gm_l28;
                                                    uint64_t r186; bool o187 = __builtin_mul_overflow(t185, ((uint64_t)2ULL), &r186);
                                                    if (o187) gm_trap("integer overflow in `*`", gm_srcfsgd7am8l08o, 189, 73);
                                                    uint64_t t188 = r186;
                                                    if (((uint64_t)3ULL) == 0) gm_trap("division by zero", gm_srcfsgd7am8l08o, 189, 73);
                                                    uint64_t t189 = (uint64_t)(t188 / ((uint64_t)3ULL));
                                                    gm_l48 = t189;
                                                }
                                                uint64_t t190 = gm_l48;
                                                uint64_t r191; bool o192 = __builtin_add_overflow(t171, t190, &r191);
                                                if (o192) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 189, 13);
                                                uint64_t t193 = r191;
                                                gm_l24 = t193;
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 185, 9);
                                        }
gm_lb19:;
                                    }
gm_lb18:;
                                    uint64_t t194 = gm_l26;
                                    uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                                    uint64_t t197 = r195;
                                    gm_l26 = t197;
                                }
                            }
gm_lb16:;
                            void * t198 = GM_LD(void *, ((uint8_t *)&F.l6));
                            uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                            uint64_t t200 = gm_l23;
                            if ((uintptr_t)t200 >= (uintptr_t)(t199)) gm_trap_index((uintptr_t)t200, t199, gm_srcfsgd7am8l08o, 191, 12);
                            gm_b16_8 t201 = GM_LD(gm_b16_8, ((((uint8_t *)t198) + (uintptr_t)t200 * 48) + 8));
                            gm_b16_8 t202;
                            GM_ST(void *, (uint8_t *)&t202, (void *)(gm_seccpktgmrevt));
                            GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(1));
                            uint8_t t203 = gm_f_starts_with_6vvt01e(t201, t202);
                            if (t203) {
                                uint64_t t204 = gm_l24;
                                uint64_t r205; bool o206 = __builtin_mul_overflow(t204, ((uint64_t)3ULL), &r205);
                                if (o206) gm_trap("integer overflow in `*`", gm_srcfsgd7am8l08o, 191, 44);
                                uint64_t t207 = r205;
                                gm_l24 = t207;
                            }
                            void * t208 = GM_LD(void *, ((uint8_t *)&F.l6));
                            uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                            uint64_t t210 = gm_l23;
                            if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcfsgd7am8l08o, 192, 9);
                            uint64_t t211 = gm_l24;
                            GM_ST(uint64_t, ((((uint8_t *)t208) + (uintptr_t)t210 * 48) + 32), t211);
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 183, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t212 = gm_l22;
                uint64_t r213; bool o214 = __builtin_add_overflow(t212, ((uint64_t)1ULL), &r213);
                uint64_t t215 = r213;
                gm_l22 = t215;
            }
        }
gm_lb11:;
    }
    {
        gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_closure t217 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_closer_mh4dmk6)), NULL, cx});
        gm_f_sort_by_lh24ei9_2(t216, t217);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l29 = ((uint64_t)0ULL);
        gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_l30 = t218;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t219 = gm_l31;
                uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                uint8_t t221 = (t219 < t220);
                if (!t221) {
                    goto gm_lb21;
                }
                {
                    void * t222 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint64_t t224 = gm_l31;
                    {
                        {
                            memmove(((uint8_t *)&F.l32), (((uint8_t *)t222) + (uintptr_t)t224 * 48), 48);
                            uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 24));
                            uint64_t t226 = gm_l5;
                            uint8_t t227 = ((t225 == t226));
                            if (t227) {
                                uint64_t t228 = gm_l29;
                                uint64_t r229; bool o230 = __builtin_add_overflow(t228, ((uint64_t)1ULL), &r229);
                                if (o230) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 197, 27);
                                uint64_t t231 = r229;
                                gm_l29 = t231;
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 196, 5);
                    }
gm_lb24:;
                }
gm_lb23:;
                uint64_t t232 = gm_l31;
                uint64_t r233; bool o234 = __builtin_add_overflow(t232, ((uint64_t)1ULL), &r233);
                uint64_t t235 = r233;
                gm_l31 = t235;
            }
        }
gm_lb21:;
        gm_trqfvmjtt4sij t236;
        gm_f_list_epvducg((void *)&t236, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l33 = t236;
        void * t237 = GM_LD(void *, ((uint8_t *)&F.l4));
        uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        uint64_t t239 = gm_l5;
        uint64_t t240 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t241 = (uintptr_t)t239;
        if (t240 > t241 || t241 > (uintptr_t)t238) gm_trap_slice(t240, t241, t238, gm_srcfsgd7am8l08o, 200, 14);
        uint64_t t242 = ((uintptr_t)t239) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t243;
        GM_ST(void *, (uint8_t *)&t243, (void *)(((uint8_t *)t237 + (uintptr_t)((uint64_t)0ULL) * 56)));
        GM_ST(uintptr_t, (uint8_t *)&t243 + 8, (uintptr_t)(t242));
        gm_l34 = t243;
        gm_l35 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t244 = gm_l35;
                uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                uint8_t t246 = (t244 < t245);
                if (!t246) {
                    goto gm_lb26;
                }
                {
                    void * t247 = GM_LD(void *, ((uint8_t *)&gm_l34));
                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t249 = gm_l35;
                    {
                        {
                            memmove(((uint8_t *)&F.l36), (((uint8_t *)t247) + (uintptr_t)t249 * 56), 56);
                            void * t250 = (void *)((uint8_t *)&F.l33);
                            gm_b16_8 t251 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                            gm_tftb1odc739t5 t252 = gm_f_push_3ef746b(t250, t251);
                            gm_l49 = t252;
                            uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l49))[0] != 0);
                            if (!t253) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l49) + 1, gm_srcfsgd7am8l08o, 200, 25);
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 200, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t254 = gm_l35;
                uint64_t r255; bool o256 = __builtin_add_overflow(t254, ((uint64_t)1ULL), &r255);
                uint64_t t257 = r255;
                gm_l35 = t257;
            }
        }
gm_lb26:;
    }
    {
        uint64_t t258 = gm_l29;
        uint8_t t259 = ((t258 == ((uint64_t)0ULL)));
        if (t259) {
            void * t260 = gm_l0;
            gm_b16_8 t261 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
            gm_b16_8 t262 = GM_LD(gm_b16_8, ((uint8_t *)&t261));
            gm_b16_8 t263;
            GM_ST(void *, (uint8_t *)&t263, (void *)(gm_sg5gdnrith2i6));
            GM_ST(uintptr_t, (uint8_t *)&t263 + 8, (uintptr_t)(2));
            gm_f_join_sfknljb((void *)&gm_l50, (void *)NULL, cx, NULL, t262, t263);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t264 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
            if (!t264) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l50) + 8, gm_srcfsgd7am8l08o, 201, 89);
            gm_b16_8 t265 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l50) + 8));
            gm_tnpifv20irnph t266;
            GM_ST(gm_b16_8, ((uint8_t *)&t266 + 0), t265);
            gm_tftb1odc739t5 t267 = gm_f_write_qk9anl0(t260, t266);
            gm_l51 = t267;
            uint8_t t268 = (uint8_t)!((((uint8_t *)&gm_l51))[0] != 0);
            if (!t268) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l51) + 1, gm_srcfsgd7am8l08o, 201, 24);
        }
        uint64_t t269 = gm_l29;
        uint8_t t270 = (t269 > ((uint64_t)0ULL));
        if (t270) {
            uint64_t t271 = gm_l29;
            gm_l37 = t271;
        } else {
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
            gm_l37 = t272;
        }
        void * t273 = GM_LD(void *, ((uint8_t *)&F.l6));
        uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
        uint64_t t275 = gm_l37;
        uint64_t t276 = GM_LD(uint64_t, ((uint8_t *)gm_c1mv04v38s9));
        uint64_t t277 = (t275 < t276 ? t275 : t276);
        uint64_t t278 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t279 = (uintptr_t)t277;
        if (t278 > t279 || t279 > (uintptr_t)t274) gm_trap_slice(t278, t279, t274, gm_srcfsgd7am8l08o, 204, 14);
        uint64_t t280 = ((uintptr_t)t277) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t281;
        GM_ST(void *, (uint8_t *)&t281, (void *)(((uint8_t *)t273 + (uintptr_t)((uint64_t)0ULL) * 48)));
        GM_ST(uintptr_t, (uint8_t *)&t281 + 8, (uintptr_t)(t280));
        gm_l38 = t281;
        gm_tf5srh4mp4b3i t282;
        memset(&t282, 0, sizeof t282);
        gm_l39 = t282;
        gm_b16_8 t283 = gm_l38;
        gm_l40 = t283;
        gm_l41 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t284 = gm_l41;
                uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                uint8_t t286 = (t284 < t285);
                if (!t286) {
                    goto gm_lb31;
                }
                {
                    void * t287 = GM_LD(void *, ((uint8_t *)&gm_l40));
                    uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                    uint64_t t289 = gm_l41;
                    {
                        {
                            memmove(((uint8_t *)&F.l42), (((uint8_t *)t287) + (uintptr_t)t289 * 48), 48);
                            {
                                {
                                    gm_b16_8 t290 = gm_l2;
                                    uint64_t t291 = GM_LD(uint64_t, ((uint8_t *)&F.l42));
                                    gm_tf5srh4mp4b3i t292 = gm_f_innermost_a1517a6(t290, t291);
                                    gm_l52 = t292;
                                    uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l52))[8] != 0);
                                    if (!t293) {
                                        goto gm_lb37;
                                    }
                                    uint64_t t294 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                    gm_l43 = t294;
                                    gm_tf5srh4mp4b3i t295 = gm_l39;
                                    uint64_t t296 = gm_l43;
                                    gm_tf5srh4mp4b3i t297;
                                    GM_ST(uint8_t, (uint8_t *)&t297 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t297 + 10, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t297 + 12, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&t297), t296);
                                    ((uint8_t *)&t297)[8] = 1;
                                    uint8_t t298 = (!gm_eq7mri15hk78(((uint8_t *)&t295), ((uint8_t *)&t297)));
                                    if (t298) {
                                        void * t299 = gm_l0;
                                        void * t300 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint64_t t302 = gm_l43;
                                        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srcfsgd7am8l08o, 209, 39);
                                        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t300) + (uintptr_t)t302 * 56));
                                        void * t304 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint64_t t306 = gm_l43;
                                        if ((uintptr_t)t306 >= (uintptr_t)(t305)) gm_trap_index((uintptr_t)t306, t305, gm_srcfsgd7am8l08o, 209, 51);
                                        gm_b16_8 t307 = GM_LD(gm_b16_8, ((((uint8_t *)t304) + (uintptr_t)t306 * 56) + 16));
                                        gm_t6j6smj7qoctu t308;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t308 + 0), t303);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t308 + 16), t307);
                                        gm_tftb1odc739t5 t309 = gm_f_write_772g56u(t299, &t308);
                                        gm_l53 = t309;
                                        uint8_t t310 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                                        if (!t310) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l53) + 1, gm_srcfsgd7am8l08o, 209, 17);
                                        uint64_t t311 = gm_l43;
                                        gm_tf5srh4mp4b3i t312;
                                        GM_ST(uint8_t, (uint8_t *)&t312 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t312 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t312 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t312), t311);
                                        ((uint8_t *)&t312)[8] = 1;
                                        gm_l39 = t312;
                                    }
                                    goto gm_lb36;
                                }
gm_lb37:;
                            }
gm_lb36:;
                            void * t313 = gm_l0;
                            gm_b16_8 t314 = GM_LD(gm_b16_8, (((uint8_t *)&F.l42) + 8));
                            uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&F.l42) + 40));
                            gm_b16_8 t316 = gm_f_excerpt_o9uoguk((void *)NULL, cx, NULL, t314, t315, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t317;
                            GM_ST(gm_b16_8, ((uint8_t *)&t317 + 0), t316);
                            gm_tftb1odc739t5 t318 = gm_f_write_ppc3mrq(t313, t317);
                            gm_l54 = t318;
                            uint8_t t319 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                            if (!t319) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l54) + 1, gm_srcfsgd7am8l08o, 213, 9);
                            goto gm_lb34;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 206, 5);
                    }
gm_lb34:;
                }
gm_lb33:;
                uint64_t t320 = gm_l41;
                uint64_t r321; bool o322 = __builtin_add_overflow(t320, ((uint64_t)1ULL), &r321);
                uint64_t t323 = r321;
                gm_l41 = t323;
            }
        }
gm_lb31:;
    }
    {
        uint64_t t324 = gm_l29;
        uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
        uint8_t t326 = (t324 > t325);
        if (t326) {
            {
                void * t327 = gm_l0;
                uint64_t t328 = gm_l29;
                uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                uint64_t r330; bool o331 = __builtin_sub_overflow(t328, t329, &r330);
                if (o331) gm_trap("integer overflow in `-`", gm_srcfsgd7am8l08o, 216, 92);
                uint64_t t332 = r330;
                gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
                gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&t333));
                gm_b16_8 t335;
                GM_ST(void *, (uint8_t *)&t335, (void *)(gm_sg5gdnrith2i6));
                GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(2));
                gm_f_join_sfknljb((void *)&gm_l55, (void *)NULL, cx, NULL, t334, t335);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t336 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                if (!t336) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l55) + 8, gm_srcfsgd7am8l08o, 216, 114);
                gm_b16_8 t337 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                gm_tf1bjg81u0glv t338;
                GM_ST(uint64_t, ((uint8_t *)&t338 + 0), t332);
                GM_ST(gm_b16_8, ((uint8_t *)&t338 + 8), t337);
                gm_tftb1odc739t5 t339 = gm_f_write_ht3dl5b(t327, &t338);
                gm_l56 = t339;
            }
            uint8_t t340 = (uint8_t)!((((uint8_t *)&gm_l56))[0] != 0);
            if (!t340) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l56) + 1, gm_srcfsgd7am8l08o, 216, 9);
        }
        uint64_t t341 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
        F.ret = t341;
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
__attribute__((aligned(4))) void gm_f_term_at_dupk41n(void *gm_out, gm_b16_8 a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_term_at_dupk41n F;
    gm_b16_8 gm_l0; /* line */
    void * gm_l1; /* t */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* start */
    gm_b16_8 gm_l4; /* word */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* n */
    gm_b16_8 gm_l8; /* a */
    uint8_t gm_l9; /* same */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 679u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf1bjg81u0glv gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l2;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t23 = gm_l2;
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                uint8_t t25 = gm_f_is_word_char_v7sf8ut(t24);
                uint8_t t26 = (uint8_t)!t25;
                if (t26) {
                    uint64_t t27 = gm_l2;
                    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                    if (o29) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 116, 13);
                    uint64_t t30 = r28;
                    gm_l2 = t30;
                    goto gm_lb3;
                }
                uint64_t t31 = gm_l2;
                gm_l3 = t31;
                {
                    for (;;) {
                        uint64_t t32 = gm_l2;
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t34 = (t32 < t33);
                        if (!t34) {
                            goto gm_lb4;
                        }
                        void * t35 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t37 = gm_l2;
                        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)t37 * 1));
                        uint8_t t39 = gm_f_is_word_char_v7sf8ut(t38);
                        if (!t39) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t40 = gm_l2;
                            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                            if (o42) gm_trap("integer overflow in `+`", gm_srcfsgd7am8l08o, 120, 56);
                            uint64_t t43 = r41;
                            gm_l2 = t43;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t46 = gm_l3;
                uint64_t t47 = gm_l2;
                uint64_t t48 = (uintptr_t)t46;
                uint64_t t49 = (uintptr_t)t47;
                if (t48 > t49 || t49 > (uintptr_t)t45) gm_trap_slice(t48, t49, t45, gm_srcfsgd7am8l08o, 121, 17);
                uint64_t t50 = ((uintptr_t)t47) - (uintptr_t)t46;
                gm_b16_8 t51;
                GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
                gm_l4 = t51;
                void * t52 = gm_l1;
                gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)t52) + 16));
                gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
                gm_l5 = t54;
                gm_l6 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t55 = gm_l6;
                        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t57 = (t55 < t56);
                        if (!t57) {
                            goto gm_lb7;
                        }
                        {
                            uint64_t t58 = gm_l6;
                            void * t59 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t61 = gm_l6;
                            gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)t59) + (uintptr_t)t61 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l13 + 0), t58);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t62);
                            {
                                {
                                    uint64_t t63 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                                    gm_l7 = t63;
                                    gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                                    gm_l8 = t64;
                                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint8_t t67 = (t65 < t66);
                                    if (t67) {
                                        gm_l14 = ((uint8_t)1);
                                    } else {
                                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint8_t t69 = (t68 <= ((uint64_t)2ULL));
                                        if (t69) {
                                            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint8_t t72 = (!(t70 == t71));
                                            gm_l15 = t72;
                                        } else {
                                            gm_l15 = ((uint8_t)0);
                                        }
                                        uint8_t t73 = gm_l15;
                                        gm_l14 = t73;
                                    }
                                    uint8_t t74 = gm_l14;
                                    if (t74) {
                                        goto gm_lb9;
                                    }
                                    gm_l9 = ((uint8_t)1);
                                    gm_l11 = ((uint64_t)0ULL);
                                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    gm_l10 = t75;
                                    {
                                        for (;;) {
                                            uint64_t t76 = gm_l11;
                                            uint64_t t77 = gm_l10;
                                            uint8_t t78 = (t76 < t77);
                                            if (!t78) {
                                                goto gm_lb12;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t79 = gm_l11;
                                                        gm_l12 = t79;
                                                        void * t80 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        uint64_t t82 = gm_l12;
                                                        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcfsgd7am8l08o, 126, 26);
                                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)t80) + (uintptr_t)t82 * 1));
                                                        uint8_t t84 = gm_f_lower_7goegs9(t83);
                                                        void * t85 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                        uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                        uint64_t t87 = gm_l12;
                                                        uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)t85) + (uintptr_t)t87 * 1));
                                                        uint8_t t89 = (!(t84 == t88));
                                                        if (t89) {
                                                            gm_l9 = ((uint8_t)0);
                                                            goto gm_lb12;
                                                        }
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 125, 13);
                                                }
gm_lb15:;
                                            }
gm_lb14:;
                                            uint64_t t90 = gm_l11;
                                            uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
                                            uint64_t t93 = r91;
                                            gm_l11 = t93;
                                        }
                                    }
gm_lb12:;
                                    uint8_t t94 = gm_l9;
                                    if (t94) {
                                        uint64_t t95 = gm_l3;
                                        uint64_t t96 = gm_l7;
                                        uint8_t t97 = ((t96 == ((uint64_t)0ULL)));
                                        gm_tf5srh4mp4b3i t98;
                                        GM_ST(uint8_t, (uint8_t *)&t98 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t98 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t98 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t98 + 0), t95);
                                        GM_ST(uint8_t, ((uint8_t *)&t98 + 8), t97);
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 20, 0);
                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out)), t98);
                                        ((uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out))[16] = 1;
                                        goto gm_fdone;
                                    }
                                    goto gm_lb10;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 122, 9);
                            }
gm_lb10:;
                        }
gm_lb9:;
                        uint64_t t99 = gm_l6;
                        uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                        uint64_t t102 = r100;
                        gm_l6 = t102;
                    }
                }
gm_lb7:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_th3eueiipivq6 *)gm_out), 0, sizeof (*(gm_th3eueiipivq6 *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th3eueiipivq6 gm_f_term_at_dupk41n_c(gm_b16_8 a0, void * a1) { gm_th3eueiipivq6 gm_r; gm_f_term_at_dupk41n(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_terms_gfuh3dq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_terms_gfuh3dq F;
    gm_b16_8 gm_l0; /* query */
    gm_b16_8 gm_l2; /* <tmp> */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* w */
    gm_b16_8 gm_l7; /* chosen */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* w0 */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l16; /* group */
    gm_b16_8 gm_l18; /* <tmp> */
    gm_b16_8 gm_l19; /* <tmp> */
    GM_STACK_CHECK(&F, 1370u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l20;
    gm_tftb1odc739t5 gm_l21;
    gm_tftb1odc739t5 gm_l22;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_epvducg((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    gm_b16_8 t23 = gm_l0;
    gm_l2 = t23;
    {
        gm_node wn24 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlfgdk0kqlan, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t27 = gm_l2;
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s8hg242g7rb4l));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
        gm_b0_1 t29 = gm_f_split_any_6nsc54n_se8fs4l((void *)NULL, (&wn24), NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_ll26;
        }
    }
    goto gm_ls30;
gm_ll26:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) { gm_unw.kind = GM_NONE; goto we25; }
    goto gm_lad;
gm_ls30:;
gm_lb1:;
we25:;
    {
        gm_trqfvmjtt4sij t31;
        gm_f_list_epvducg((void *)&t31, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t31;
    }
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_l4 = t32;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t34 = gm_l5;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t36 = (t34 < t35);
            if (!t36) {
                goto gm_lb2;
            }
            {
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t39 = gm_l5;
                {
                    {
                        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t37) + (uintptr_t)t39 * 16));
                        gm_l6 = t40;
                        gm_b16_8 t41 = gm_l6;
                        gm_to3egdmutldm9 t42 = GM_LD(gm_to3egdmutldm9, ((uint8_t *)gm_ch3cqe8ijcl));
                        uint8_t t43 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(13); i++) if (gm_eq0iqiubfm7e(((uint8_t *)&t42) + i * 16, ((uint8_t *)&t41))) { t43 = 1; break; }
                        uint8_t t44 = (uint8_t)(!t43);
                        if (t44) {
                            void * t45 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t46 = gm_l6;
                            gm_tftb1odc739t5 t47 = gm_f_push_3ef746b(t45, t46);
                            gm_l20 = t47;
                            uint8_t t48 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                            if (!t48) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 1, gm_srcfsgd7am8l08o, 85, 33);
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 84, 5);
                }
gm_lb5:;
            }
gm_lb4:;
            uint64_t t49 = gm_l5;
            uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
            uint64_t t52 = r50;
            gm_l5 = t52;
        }
    }
gm_lb2:;
    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint8_t t54 = (t53 > ((uint64_t)0ULL));
    if (t54) {
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l7 = t55;
    } else {
        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_l7 = t56;
    }
    {
        gm_trqfvmjtt4sij t57;
        gm_f_list_l7soq92((void *)&t57, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t57;
    }
    gm_b16_8 t58 = gm_l7;
    gm_l9 = t58;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t60 = gm_l10;
            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t62 = (t60 < t61);
            if (!t62) {
                goto gm_lb7;
            }
            {
                void * t63 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t65 = gm_l10;
                {
                    {
                        gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)t63) + (uintptr_t)t65 * 16));
                        gm_l11 = t66;
                        gm_b16_8 t67 = gm_l11;
                        F.l12 = t67;
                        {
                            {
                                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                uint8_t t69 = (t68 > ((uint64_t)3ULL));
                                if (!t69) {
                                    goto gm_lb13;
                                }
                                gm_b16_8 t70 = F.l12;
                                gm_b16_8 t71;
                                GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s03pmf867dcsr));
                                GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(1));
                                uint8_t t72 = gm_f_ends_with_biriu5l(t70, t71);
                                if (!t72) {
                                    goto gm_lb13;
                                }
                                gm_b16_8 t73 = F.l12;
                                gm_b16_8 t74;
                                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sojrsac6g2l0o));
                                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(2));
                                uint8_t t75 = gm_f_ends_with_biriu5l(t73, t74);
                                uint8_t t76 = (uint8_t)!t75;
                                if (!t76) {
                                    goto gm_lb13;
                                }
                                void * t77 = GM_LD(void *, ((uint8_t *)&F.l12));
                                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                uint64_t r80; bool o81 = __builtin_sub_overflow(t79, ((uint64_t)1ULL), &r80);
                                if (o81) gm_trap("integer overflow in `-`", gm_srcfsgd7am8l08o, 91, 80);
                                uint64_t t82 = r80;
                                uint64_t t83 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t84 = (uintptr_t)t82;
                                if (t83 > t84 || t84 > (uintptr_t)t78) gm_trap_slice(t83, t84, t78, gm_srcfsgd7am8l08o, 91, 75);
                                uint64_t t85 = ((uintptr_t)t82) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t86;
                                GM_ST(void *, (uint8_t *)&t86, (void *)(((uint8_t *)t77 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(t85));
                                F.l12 = t86;
                                goto gm_lb12;
                            }
gm_lb13:;
                        }
gm_lb12:;
                        {
                            gm_trqfvmjtt4sij t87;
                            gm_f_list_epvducg((void *)&t87, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll59;
                            }
                            F.l13 = t87;
                        }
                        void * t88 = (void *)((uint8_t *)&F.l13);
                        gm_b16_8 t89 = F.l12;
                        gm_tftb1odc739t5 t90 = gm_f_push_3ef746b(t88, t89);
                        gm_l21 = t90;
                        uint8_t t91 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (!t91) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 1, gm_srcfsgd7am8l08o, 93, 9);
                        void * t92 = (void *)((uint8_t *)gm_ciauh9u3dso);
                        uint64_t t93 = ((uintptr_t)((uint64_t)26ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t94;
                        GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t92 + (uintptr_t)((uint64_t)0ULL) * 16)));
                        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                        gm_l14 = t94;
                        gm_l15 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t96 = gm_l15;
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint8_t t98 = (t96 < t97);
                                if (!t98) {
                                    goto gm_lb14;
                                }
                                {
                                    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint64_t t101 = gm_l15;
                                    {
                                        {
                                            gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)t99) + (uintptr_t)t101 * 16));
                                            gm_l16 = t102;
                                            F.l17 = ((uint8_t)0);
                                            gm_b16_8 t103 = gm_l16;
                                            gm_l18 = t103;
                                            {
                                                gm_node wn104 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlv7g8lirbs2, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 4, .result = (void *)&F.w4, .fw = NULL, .next = cx};
                                                gm_b16_8 t107 = gm_l18;
                                                gm_b0_1 t108 = gm_f_fields_ojgi3et_sqnh4gi((void *)NULL, (&wn104), NULL, t107);
                                                if (gm_unw.kind) {
                                                    goto gm_ll106;
                                                }
                                            }
                                            goto gm_ls109;
gm_ll106:;
                                            if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 4) { gm_unw.kind = GM_NONE; goto we105; }
                                            goto gm_ll95;
gm_ls109:;
gm_lb19:;
we105:;
                                            uint8_t t110 = F.l17;
                                            if (t110) {
                                                gm_b16_8 t111 = gm_l16;
                                                gm_l19 = t111;
                                                {
                                                    gm_node wn112 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlkh6elnidvb, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 5, .result = (void *)&F.w5, .fw = NULL, .next = cx};
                                                    gm_b16_8 t115 = gm_l19;
                                                    gm_b0_1 t116 = gm_f_fields_ojgi3et_sfrf54a((void *)NULL, (&wn112), NULL, t115);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll114;
                                                    }
                                                }
                                                goto gm_ls117;
gm_ll114:;
                                                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 5) { gm_unw.kind = GM_NONE; goto we113; }
                                                goto gm_ll95;
gm_ls117:;
gm_lb20:;
we113:;
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 94, 9);
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                uint64_t t118 = gm_l15;
                                uint64_t r119; bool o120 = __builtin_add_overflow(t118, ((uint64_t)1ULL), &r119);
                                uint64_t t121 = r119;
                                gm_l15 = t121;
                            }
                        }
                        goto gm_ls122;
gm_ll95:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb14; }
                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb16; }
                        }
                        goto gm_ll59;
gm_ls122:;
gm_lb14:;
                        {
                            void * t123 = (void *)((uint8_t *)&F.l8);
                            gm_b16_8 t124 = F.l12;
                            gm_trqfvmjtt4sij t125 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l13));
                            gm_tl7hpf5nlilqq t126;
                            GM_ST(gm_b16_8, ((uint8_t *)&t126 + 0), t124);
                            GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t126 + 16), t125);
                            gm_tftb1odc739t5 t127 = gm_f_push_e74o40m(t123, &t126);
                            gm_l22 = t127;
                        }
                        uint8_t t128 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                        if (!t128) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srcfsgd7am8l08o, 105, 9);
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfsgd7am8l08o, 89, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t129 = gm_l10;
            uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)1ULL), &r130);
            uint64_t t132 = r130;
            gm_l10 = t132;
        }
    }
    goto gm_ls133;
gm_ll59:;
    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb7; }
        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb9; }
    }
    goto gm_lad;
gm_ls133:;
gm_lb7:;
    {
        memmove(gm_out, ((uint8_t *)&F.l8), 40);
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
