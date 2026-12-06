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
typedef struct { int32_t f0; } gm_t19enj90vg8bd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; int32_t f1; uint8_t pe[4]; } gm_t43v1gep754th;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint8_t a[40]; } gm_t6kvj62qe5fp2;
typedef struct { uint8_t a[32]; } gm_t7mlrlibdq1ja;
typedef struct { int64_t a[3]; } gm_t7vno1ieejig6;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { float f0; } gm_tdqbns26udv5e;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t a[131]; } gm_tfbi275tn5ccf;
typedef struct { double f0; } gm_tidu2er0d7h95;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { int64_t f0; int32_t f1; uint8_t pe[4]; } gm_tnur0m5k1ttis;
typedef struct { __int128 f0; } gm_tpl3q6e8s9qo1;
typedef struct { unsigned __int128 f0; } gm_tsn2omssg6cpf;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
_Static_assert(sizeof(gm_t19enj90vg8bd) == 4 && _Alignof(gm_t19enj90vg8bd) == 4 && offsetof(gm_t19enj90vg8bd, f0) == 0, "layout of `(i32,)`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t43v1gep754th) == 16 && _Alignof(gm_t43v1gep754th) == 8 && offsetof(gm_t43v1gep754th, f0) == 0 && offsetof(gm_t43v1gep754th, f1) == 8, "layout of `(n: usize, exp: i32)`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(types: usize, values: usize, fns: usize, consts: usize)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t6kvj62qe5fp2) == 40 && _Alignof(gm_t6kvj62qe5fp2) == 1 && offsetof(gm_t6kvj62qe5fp2, a) == 0, "layout of `[40]u8`");
_Static_assert(sizeof(gm_t7mlrlibdq1ja) == 32 && _Alignof(gm_t7mlrlibdq1ja) == 1 && offsetof(gm_t7mlrlibdq1ja, a) == 0, "layout of `[32]u8`");
_Static_assert(sizeof(gm_t7vno1ieejig6) == 24 && _Alignof(gm_t7vno1ieejig6) == 8 && offsetof(gm_t7vno1ieejig6, a) == 0, "layout of `[3]i64`");
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tdqbns26udv5e) == 4 && _Alignof(gm_tdqbns26udv5e) == 4 && offsetof(gm_tdqbns26udv5e, f0) == 0, "layout of `(f32,)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tfbi275tn5ccf) == 131 && _Alignof(gm_tfbi275tn5ccf) == 1 && offsetof(gm_tfbi275tn5ccf, a) == 0, "layout of `[131]u8`");
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tidu2er0d7h95) == 8 && _Alignof(gm_tidu2er0d7h95) == 8 && offsetof(gm_tidu2er0d7h95, f0) == 0, "layout of `(f64,)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tnur0m5k1ttis) == 16 && _Alignof(gm_tnur0m5k1ttis) == 8 && offsetof(gm_tnur0m5k1ttis, f0) == 0 && offsetof(gm_tnur0m5k1ttis, f1) == 8, "layout of `(i64, i32)`");
_Static_assert(sizeof(gm_tpl3q6e8s9qo1) == 16 && _Alignof(gm_tpl3q6e8s9qo1) == 16 && offsetof(gm_tpl3q6e8s9qo1, f0) == 0, "layout of `(i128,)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsn2omssg6cpf) == 16 && _Alignof(gm_tsn2omssg6cpf) == 16 && offsetof(gm_tsn2omssg6cpf, f0) == 0, "layout of `(u128,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t4ce0jd3tdro4 v0; } f1; } gm_ttiiv5vhiuvvr;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(i: usize, x: Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttiiv5vhiuvvr v0; double v1; } f1; } gm_tspt3vn9ljcnd;
_Static_assert(sizeof(gm_ttiiv5vhiuvvr) == 16 && _Alignof(gm_ttiiv5vhiuvvr) == 8 && offsetof(gm_ttiiv5vhiuvvr, f0) == 0 && offsetof(gm_ttiiv5vhiuvvr, f1) == 8, "layout of `ParseError`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(i: usize, x: FieldDef)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; gm_b16_8 v1; } f1; } gm_t934k1j7u70ct;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tspt3vn9ljcnd) == 24 && _Alignof(gm_tspt3vn9ljcnd) == 8 && offsetof(gm_tspt3vn9ljcnd, f0) == 0 && offsetof(gm_tspt3vn9ljcnd, f1) == 8, "layout of `ParseError!f64`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t934k1j7u70ct) == 48 && _Alignof(gm_t934k1j7u70ct) == 8 && offsetof(gm_t934k1j7u70ct, f0) == 0 && offsetof(gm_t934k1j7u70ct, f1) == 8, "layout of `MemError![]u8`");
struct gm_fr_aligned_q6sor4h {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_dec_395otau {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_deinit_r70pji5 {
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
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fixed_buf_len_gor7a4d {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fmt_adt_p6448k2 {
    gm_frame h;
    gm_tpautr4br7h3l l5; /* def */
    gm_t0mglksrkfa5e l10; /* f */
    gm_tl572d7579hns ret;
};
struct gm_fr_fmt_float_1ivmudg {
    gm_frame h;
    gm_t6kvj62qe5fp2 l3; /* dig */
    gm_b0_1 ret;
};
struct gm_fr_fmt_float_bits_9d6f5r5 {
    gm_frame h;
    double ret;
};
struct gm_fr_fmt_float_spec_glt99ob {
    gm_frame h;
    gm_t6kvj62qe5fp2 l9; /* dig */
    gm_b0_1 ret;
};
struct gm_fr_fmt_int_svhqra7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fmt_pad_ev4lnnu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fmt_pow2_1p38akk {
    gm_frame h;
    double ret;
};
struct gm_fr_fmt_quote_f7sotri {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fmt_seq_c3i8abi {
    gm_frame h;
    gm_tl572d7579hns ret;
};
struct gm_fr_fmt_shortest16_cln2heq {
    gm_frame h;
    gm_t43v1gep754th ret;
};
struct gm_fr_fmt_shortest_2l54as9 {
    gm_frame h;
    gm_t43v1gep754th ret;
};
struct gm_fr_fmt_split_exp_0kapfov {
    gm_frame h;
    gm_t43v1gep754th ret;
};
struct gm_fr_fmt_valid_utf8_9mug7al {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_13oum9l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eucvbnh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h8e7ps1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_odb8fco {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_spec_7aph60t {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* body */
    gm_tfbi275tn5ccf l12; /* buf */
    gm_trqfvmjtt4sij l17; /* head */
    gm_tl572d7579hns ret;
};
struct gm_fr_format_value_vmle7qr {
    gm_frame h;
    gm_tpekhfs32op0f l11; /* e */
    gm_tl572d7579hns ret;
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
struct gm_fr_layout_of_e6hfj1r {
    gm_frame h;
    gm_tbccvikg6b96e ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_offsets_qpt7c30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_payload_offset_la0c8ft {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_read_u6r4vns {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sci_buf_len_tedn1r4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_write_1599ben {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_cnos3th {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_fsqql49 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_jkg06fo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_jvie1fn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_kvqtui9 {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq929lennfd3(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_eqo3v9599nus(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_adt_of_8k5vqud(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_22ue20s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dec_395otau(int64_t a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fault_u31b92l(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_field_bytes_bhivr4s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fixed_buf_len_gor7a4d(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fixed_rppim5r(double a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_fmt_adt_p6448k2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_1ivmudg(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2);
__attribute__((aligned(4))) double gm_f_fmt_float_bits_9d6f5r5(void * a0, uint16_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_spec_glt99ob(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_int_svhqra7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_pad_ev4lnnu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint32_t a3, uint8_t a4, gm_t9qkh0rsooc8d a5, uint8_t a6, uint8_t a7);
inline __attribute__((aligned(4))) double gm_f_fmt_pow2_1p38akk(int32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_quote_f7sotri(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fmt_seq_c3i8abi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, gm_b16_8 a4, uint64_t a5);
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest16_cln2heq(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest_2l54as9(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_split_exp_0kapfov(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_fmt_valid_utf8_9mug7al(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_13oum9l(void *env, gm_node *cx, gm_node *inst, gm_tnur0m5k1ttis a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_3fbeiu9(void *env, gm_node *cx, gm_node *inst, gm_tnur0m5k1ttis a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_4mujj14(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6dvr333(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eucvbnh(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_odb8fco(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_spec_7aph60t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, void * a4);
__attribute__((aligned(4))) void gm_f_format_value_vmle7qr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_rkuh2rm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_invalid_tag_text_f3l5hi7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_jpvm0kc(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_mem_message_e0go901(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_opt_payload_1pbnobb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_opt_present_lb4i2ip(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_parse_float_17hgksa(void *gm_out, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_radix_with_e6f5j99(int64_t a0, uint32_t a1, uint8_t a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_radix_with_qaamfpk(unsigned __int128 a0, uint32_t a1, uint8_t a2, uint8_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_read_field_ua0742c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) uint8_t gm_f_res_is_err_8jbgndp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_payload_pb2hcmh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_sci_buf_len_tedn1r4(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_sci_oikoiqs(double a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_slice_parts_1se5hu4(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_variant_index_s2p6fs4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1599ben(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tsn2omssg6cpf a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cnos3th(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tpl3q6e8s9qo1 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_dnr2f82(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tpl3q6e8s9qo1 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fsqql49(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jkg06fo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t19enj90vg8bd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jvie1fn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_k2pnevr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t19enj90vg8bd a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kvqtui9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_mmjltmi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tsn2omssg6cpf a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
extern uint8_t gm_k30q9glr4ue[40] __attribute__((aligned(8)));
extern uint8_t gm_k3pvi109nh9[40] __attribute__((aligned(8)));
extern uint8_t gm_ka73u23j5nf[40] __attribute__((aligned(8)));
extern uint8_t gm_kbfuu8gel4m[40] __attribute__((aligned(8)));
extern uint8_t gm_kkpcsaqkj4k[40] __attribute__((aligned(8)));
extern uint8_t gm_km7a24is5mf[40] __attribute__((aligned(8)));
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s2v5amvfkfoll[3];
extern const uint8_t gm_s3erfe82rop7u[5];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s70bck1t85qpv[9];
extern const uint8_t gm_s7cvig9qav6l5[3];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9lclteeapkg2[3];
extern const uint8_t gm_sc6st5mdtp49u[16];
extern const uint8_t gm_scf7jg05jni41[5];
extern const uint8_t gm_schmp66oj2del[6];
extern const uint8_t gm_scs3asa1395s7[6];
extern const uint8_t gm_sdc2n4tsqs8nn[4];
extern const uint8_t gm_sdk5n6a42f7nl[3];
extern const uint8_t gm_segch6a5dme9u[5];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_seng063nd6hio[4];
extern const uint8_t gm_sfa86erpod86s[4];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sjq55q61p743j[3];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_sns75reqq32d2[4];
extern const uint8_t gm_so4mj8r7k5aek[3];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_sqp26euqk4rkd[16];
extern const uint8_t gm_squedv51820an[5];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcfde9lsgge1ld[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcq7ohh8h77bn7[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcrsgf2gf2b1dq[];
extern const gm_tmpl gm_tpl1gtefnja08ps;
extern const gm_tmpl gm_tpl2dia2gbnfh9l;
extern const gm_tmpl gm_tplfoosl93e8k5t;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplk83cf3bpuiqb;
extern const gm_tmpl gm_tplmrpf5m9qkka0;
extern const gm_tmpl gm_tplodl7i2apj0bs;
extern const gm_tmpl gm_tplvl1jqbb33ag2;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_aligned_q6sor4h F;
    uint64_t gm_l0; /* addr */
    uint64_t gm_l1; /* align */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 <= ((uint64_t)1ULL));
    if (t3) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    uint64_t t4 = gm_l1;
    uint64_t t5 = gm_l1;
    uint64_t r6; bool o7 = __builtin_sub_overflow(t5, ((uint64_t)1ULL), &r6);
    if (o7) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 17);
    uint64_t t8 = r6;
    uint64_t t9 = (uint64_t)(t4 & t8);
    uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
    if (t10) {
        uint64_t t11 = gm_l0;
        uint64_t t12 = gm_l1;
        uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
        if (o14) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 50);
        uint64_t t15 = r13;
        uint64_t t16 = (uint64_t)(t11 & t15);
        uint8_t t17 = ((t16 == ((uint64_t)0ULL)));
        F.ret = t17;
        goto gm_fret;
    }
    uint64_t t18 = gm_l0;
    uint64_t t19 = gm_l1;
    if (t19 == 0) gm_trap("division by zero", gm_srcq7ohh8h77bn7, 201, 5);
    uint64_t t20 = (uint64_t)(t18 % t19);
    uint8_t t21 = ((t20 == ((uint64_t)0ULL)));
    F.ret = t21;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_dec_395otau(int64_t a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dec_395otau F;
    int64_t gm_l0; /* x */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_radix_with_e6f5j99(t2, ((uint32_t)10ULL), ((uint8_t)0), ((uint8_t)0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_r70pji5 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)1ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t18))(t9, t12, t17, ((uint64_t)1ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_ijtp9lo();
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 96, 8);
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
        if (o22) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 100, 36);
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
    if (o33) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 30);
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
inline __attribute__((aligned(4))) uint64_t gm_f_fixed_buf_len_gor7a4d(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fixed_buf_len_gor7a4d F;
    uint32_t gm_l0; /* decimals */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_add_overflow(t3, ((uint64_t)312ULL), &r4);
    if (o5) gm_trap("integer overflow in `+`", gm_srcrsgf2gf2b1dq, 447, 52);
    uint64_t t6 = r4;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_fmt_pow2_1p38akk(int32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_pow2_1p38akk F;
    int32_t gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int32_t t2 = gm_l0;
    int32_t r3; bool o4 = __builtin_add_overflow(t2, ((int32_t)1023LL), &r3);
    if (o4) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 194, 36);
    int32_t t5 = r3;
    uint64_t t6 = (uint64_t)t5;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)52ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srcfde9lsgge1ld, 194, 35);
    uint64_t r8 = (uint64_t)((uint64_t)t6 << (int)n7);
    bool o9 = (uint64_t)(r8 >> (int)n7) != t6;
    if (o9) gm_trap("integer overflow in `<<`", gm_srcfde9lsgge1ld, 194, 35);
    uint64_t t10 = r8;
    double t11;
    memset(&t11, 0, sizeof t11); memcpy(&t11, ((uint8_t *)&t10), sizeof t11 < 8 ? sizeof t11 : 8);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_13oum9l(void *env, gm_node *cx, gm_node *inst, gm_tnur0m5k1ttis a0) {
    struct gm_fr_format_13oum9l F;
    gm_tnur0m5k1ttis gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnur0m5k1ttis t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scs3asa1395s7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_3fbeiu9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmrpf5m9qkka0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eucvbnh(void *env, gm_node *cx, gm_node *inst, gm_tidu2er0d7h95 a0) {
    struct gm_fr_format_eucvbnh F;
    gm_tidu2er0d7h95 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tidu2er0d7h95 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scf7jg05jni41));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_6dvr333((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2dia2gbnfh9l), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h8e7ps1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h8e7ps1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc6st5mdtp49u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvl1jqbb33ag2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_odb8fco(void *env, gm_node *cx, gm_node *inst, gm_tdqbns26udv5e a0) {
    struct gm_fr_format_odb8fco F;
    gm_tdqbns26udv5e gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdqbns26udv5e t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scf7jg05jni41));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_4mujj14((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2dia2gbnfh9l), t3);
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
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_layout_of_e6hfj1r F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&(*(gm_tbccvikg6b96e *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_qpt7c30 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 16);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_of_e6hfj1r((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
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
inline __attribute__((aligned(4))) uint64_t gm_f_payload_offset_la0c8ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_payload_offset_la0c8ft F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* offs */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t6 = (t5 > ((uint64_t)1ULL));
    if (t6) {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + (uintptr_t)((uint64_t)1ULL) * 8));
        F.ret = t9;
        goto gm_fret;
    } else {
        F.ret = ((uint64_t)0ULL);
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_of_b77b4c9 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 176));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 104, 68);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_f_get_u64_tgpb2vh(t2, t11);
    F.ret = t12;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_read_u6r4vns F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)0));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint64_t gm_f_sci_buf_len_tedn1r4(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sci_buf_len_tedn1r4 F;
    uint32_t gm_l0; /* digits */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_add_overflow(t3, ((uint64_t)8ULL), &r4);
    if (o5) gm_trap("integer overflow in `+`", gm_srcrsgf2gf2b1dq, 451, 48);
    uint64_t t6 = r4;
    F.ret = t6;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1599ben(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tsn2omssg6cpf a1) {
    struct gm_fr_write_1599ben F;
    void * gm_l0; /* l */
    gm_tsn2omssg6cpf gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tsn2omssg6cpf t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_mmjltmi((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cnos3th(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tpl3q6e8s9qo1 a1) {
    struct gm_fr_write_cnos3th F;
    void * gm_l0; /* l */
    gm_tpl3q6e8s9qo1 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tpl3q6e8s9qo1 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_dnr2f82((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fsqql49(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_fsqql49 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s70bck1t85qpv));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl1gtefnja08ps), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jkg06fo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t19enj90vg8bd a1) {
    struct gm_fr_write_jkg06fo F;
    void * gm_l0; /* l */
    gm_t19enj90vg8bd gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t19enj90vg8bd t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_seng063nd6hio));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_k2pnevr((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk83cf3bpuiqb), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_jvie1fn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_jvie1fn F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s3erfe82rop7u));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplodl7i2apj0bs), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kvqtui9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_kvqtui9 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_schmp66oj2del));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplfoosl93e8k5t), t4);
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
__attribute__((aligned(4))) void gm_f_fmt_adt_p6448k2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_fmt_adt_p6448k2 F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    void * gm_l4; /* a */
    uint8_t gm_l6; /* first */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_t2lqu8jsj511d gm_l11; /* mk */
    gm_b16_8 gm_l12; /* fb */
    gm_tl572d7579hns gm_l13; /* r */
    gm_t88rcucg1b7uk gm_l14; /* tag */
    gm_b16_8 gm_l15; /* variants */
    uint32_t gm_l16; /* v */
    gm_t88rcucg1b7uk gm_l17; /* pt */
    uint64_t gm_l18; /* off */
    gm_b16_8 gm_l19; /* pb */
    gm_b16_8 gm_l20; /* elems */
    gm_b16_8 gm_l21; /* names */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_t88rcucg1b7uk gm_l25; /* et */
    GM_STACK_CHECK(&F, 2037u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l26;
    gm_t8ta482bl6be0 gm_l27;
    uint8_t gm_l28;
    gm_tkn42u7na3t81 gm_l29;
    gm_t9805qtonbsag gm_l30;
    gm_t53at80pfdus3 gm_l31;
    gm_tlcm4lvu3g1a8 gm_l32;
    gm_tl572d7579hns gm_l33;
    gm_tl572d7579hns gm_l34;
    {
        void * t23 = gm_l0;
        gm_t88rcucg1b7uk t24 = gm_l2;
        void * t25 = gm_f_adt_of_8k5vqud(t23, GM_CONV(gm_csguankko4lmhd, t24));
        gm_l26 = t25;
        uint8_t t26 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l26)) != 0);
        if (t26) {
            void * t27 = GM_LD(void *, ((uint8_t *)&gm_l26));
            gm_l4 = t27;
        } else {
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, (((uint8_t *)t28) + 8));
            gm_t88rcucg1b7uk t30 = gm_l2;
            gm_b16_8 t31 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t32;
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t31);
            gm_b16_8 t33 = gm_f_format_h8e7ps1((void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t34);
            goto gm_fdone;
        }
        void * t35 = gm_l4;
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t35) + 24) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                    if (!t37) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&F.l5), ((((uint8_t *)t35) + 24) + 8), 48);
                    }
                    void * t38 = gm_l1;
                    void * t39 = gm_l4;
                    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)t39));
                    gm_b0_1 t41 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t38, t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t42 = gm_l1;
                    gm_b0_1 t43 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t42, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = ((uint8_t)1);
                    gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                    gm_l7 = t45;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t46 = gm_l8;
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t48 = (t46 < t47);
                            if (!t48) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    uint64_t t49 = gm_l8;
                                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t52 = gm_l8;
                                    gm_t0mglksrkfa5e t53 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t50) + (uintptr_t)t52 * 40));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l27 + 0), t49);
                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l27 + 8), t53);
                                }
                                {
                                    {
                                        uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                        gm_l9 = t54;
                                        {
                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l27) + 8), 40);
                                        }
                                        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t56;
                                        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_sfdbfrv46lihd));
                                        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(1));
                                        uint8_t t57 = (gm_eq0iqiubfm7e(((uint8_t *)&t55), ((uint8_t *)&t56)));
                                        if (t57) {
                                            goto gm_lb5;
                                        }
                                        uint8_t t58 = gm_l6;
                                        uint8_t t59 = (uint8_t)!t58;
                                        if (t59) {
                                            void * t60 = gm_l1;
                                            gm_b16_8 t61;
                                            GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(2));
                                            gm_b0_1 t62 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t60, t61);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        gm_l6 = ((uint8_t)0);
                                        void * t63 = gm_l1;
                                        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b0_1 t65 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t63, t64);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t66 = gm_l1;
                                        gm_b16_8 t67;
                                        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_slgmqgkioa4u6));
                                        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(2));
                                        gm_b0_1 t68 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t66, t67);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t69 = gm_l0;
                                        gm_t2lqu8jsj511d t70 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t69));
                                        gm_l11 = t70;
                                        gm_b16_8 t71 = gm_f_empty_slice_ijtp9lo();
                                        gm_l12 = t71;
                                        void * t72 = gm_l0;
                                        gm_t88rcucg1b7uk t73 = gm_l2;
                                        gm_tkn42u7na3t81 t74 = gm_f_bits_struct_ty_22ue20s(t72, GM_CONV(gm_csguankko4lmhd, t73));
                                        gm_l29 = t74;
                                        {
                                            {
                                                uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l29))[4] != 0);
                                                if (t75) {
                                                    goto gm_lb9;
                                                }
                                                gm_l28 = ((uint8_t)0);
                                                goto gm_lb8;
                                            }
gm_lb9:;
                                            {
                                                gm_l28 = ((uint8_t)1);
                                                goto gm_lb8;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 77, 20);
                                        }
gm_lb8:;
                                        uint8_t t76 = gm_l28;
                                        if (t76) {
                                            void * t77 = gm_l0;
                                            void * t78 = gm_l0;
                                            gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                            uint64_t t80 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t78, t79);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t81 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t77, t80);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l12 = t81;
                                            void * t82 = gm_l0;
                                            gm_t88rcucg1b7uk t83 = gm_l2;
                                            gm_b16_8 t84 = gm_l3;
                                            uint64_t t85 = gm_l9;
                                            if (!((uint64_t)(t85) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 79, 40);
                                            uint32_t t86 = (uint32_t)t85;
                                            gm_b16_8 t87 = gm_l12;
                                            gm_b0_1 t88 = gm_f_read_field_ua0742c((void *)NULL, cx, NULL, t82, t83, t84, t86, t87);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t89 = gm_l0;
                                            gm_t88rcucg1b7uk t90 = gm_l2;
                                            gm_b16_8 t91 = gm_l3;
                                            uint64_t t92 = gm_l9;
                                            if (!((uint64_t)(t92) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 81, 46);
                                            uint32_t t93 = (uint32_t)t92;
                                            gm_b16_8 t94 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t89, t90, t91, t93);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l12 = t94;
                                        }
                                        {
                                            void * t95 = gm_l0;
                                            void * t96 = gm_l1;
                                            gm_t88rcucg1b7uk t97 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                            gm_b16_8 t98 = gm_l12;
                                            gm_f_format_value_vmle7qr((void *)&gm_l13, (void *)NULL, cx, NULL, t95, t96, t97, t98, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t99 = gm_l0;
                                        gm_t2lqu8jsj511d t100 = gm_l11;
                                        gm_f_release_jn5kqdi(t99, GM_CONV(gm_csc7lc6jlkqkuq, t100));
                                        uint8_t t101 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                                        if (t101) {
                                        } else {
                                            gm_b16_8 t102 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t102);
                                            goto gm_fdone;
                                        }
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 69, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t103 = gm_l8;
                            uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                            uint64_t t106 = r104;
                            gm_l8 = t106;
                        }
                    }
gm_lb3:;
                    void * t107 = gm_l1;
                    gm_b0_1 t108 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t107, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t35) + 24) + 0));
                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)1ULL));
                    if (!t110) {
                        goto gm_lb11;
                    }
                    gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t35) + 24) + 8));
                    gm_l14 = t111;
                    gm_b16_8 t112 = GM_LD(gm_b16_8, (((((uint8_t *)t35) + 24) + 8) + 8));
                    gm_l15 = t112;
                    void * t113 = gm_l0;
                    gm_t88rcucg1b7uk t114 = gm_l2;
                    gm_b16_8 t115 = gm_l3;
                    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                    gm_t9805qtonbsag t117 = gm_f_variant_index_s2p6fs4((void *)NULL, cx, NULL, t113, t114, t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t117;
                    uint8_t t118 = (uint8_t)((((uint8_t *)&gm_l30))[4] != 0);
                    if (t118) {
                        uint32_t t119 = GM_LD(uint32_t, ((uint8_t *)&gm_l30));
                        gm_l16 = t119;
                    } else {
                        void * t120 = gm_l0;
                        gm_t88rcucg1b7uk t121 = gm_l2;
                        gm_t88rcucg1b7uk t122 = gm_l14;
                        gm_b16_8 t123 = gm_l3;
                        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                        gm_b16_8 t125 = gm_f_invalid_tag_text_f3l5hi7((void *)NULL, cx, NULL, t120, t121, t122, t124);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t125);
                        goto gm_fdone;
                    }
                    void * t126 = gm_l1;
                    gm_b0_1 t127 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t126, ((uint8_t)46ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t128 = gm_l1;
                    void * t129 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint32_t t131 = gm_l16;
                    uint64_t t132 = (uint64_t)t131;
                    uint64_t t133 = gm_f_us_cuv01fp(t132);
                    if ((uintptr_t)t133 >= (uintptr_t)(t130)) gm_trap_index((uintptr_t)t133, t130, gm_srcfde9lsgge1ld, 92, 24);
                    gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)t129) + (uintptr_t)t133 * 72));
                    gm_b0_1 t135 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t128, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t136 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint32_t t138 = gm_l16;
                            uint64_t t139 = (uint64_t)t138;
                            uint64_t t140 = gm_f_us_cuv01fp(t139);
                            if ((uintptr_t)t140 >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)t140, t137, gm_srcfde9lsgge1ld, 93, 22);
                            uint8_t t141 = (uint8_t)((((((uint8_t *)t136) + (uintptr_t)t140 * 72) + 16))[4] != 0);
                            if (!t141) {
                                goto gm_lb13;
                            }
                            gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t136) + (uintptr_t)t140 * 72) + 16));
                            gm_l17 = t142;
                            void * t143 = gm_l0;
                            gm_t88rcucg1b7uk t144 = gm_l2;
                            uint64_t t145 = gm_f_payload_offset_la0c8ft((void *)NULL, cx, NULL, t143, t144);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t146 = gm_f_us_cuv01fp(t145);
                            gm_l18 = t146;
                            void * t147 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t149 = gm_l18;
                            uint64_t t150 = gm_l18;
                            void * t151 = gm_l0;
                            gm_t88rcucg1b7uk t152 = gm_l17;
                            uint64_t t153 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t151, t152);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t154 = gm_f_us_cuv01fp(t153);
                            uint64_t r155; bool o156 = __builtin_add_overflow(t150, t154, &r155);
                            if (o156) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 95, 30);
                            uint64_t t157 = r155;
                            uint64_t t158 = (uintptr_t)t149;
                            uint64_t t159 = (uintptr_t)t157;
                            if (t158 > t159 || t159 > (uintptr_t)t148) gm_trap_slice(t158, t159, t148, gm_srcfde9lsgge1ld, 95, 23);
                            uint64_t t160 = ((uintptr_t)t157) - (uintptr_t)t149;
                            gm_b16_8 t161;
                            GM_ST(void *, (uint8_t *)&t161, (void *)(((uint8_t *)t147 + (uintptr_t)t149 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(t160));
                            gm_l19 = t161;
                            void * t162 = gm_l1;
                            gm_b0_1 t163 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t162, ((uint8_t)40ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    void * t164 = gm_l0;
                                    gm_t88rcucg1b7uk t165 = gm_l17;
                                    gm_f_kind_htv6093((void *)&gm_l31, t164, GM_CONV(gm_csguankko4lmhd, t165));
                                    uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)12ULL));
                                    if (!t167) {
                                        goto gm_lb15;
                                    }
                                    gm_b16_8 t168 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l31) + 8));
                                    gm_l20 = t168;
                                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l31) + 8) + 16));
                                    gm_l21 = t169;
                                    gm_b16_8 t170 = gm_l20;
                                    gm_l22 = t170;
                                    gm_l23 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t171 = gm_l23;
                                            uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                            uint8_t t173 = (t171 < t172);
                                            if (!t173) {
                                                goto gm_lb16;
                                            }
                                            {
                                                uint64_t t174 = gm_l23;
                                                void * t175 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                uint64_t t177 = gm_l23;
                                                gm_t88rcucg1b7uk t178 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t175) + (uintptr_t)t177 * 4));
                                                gm_tlcm4lvu3g1a8 t179;
                                                GM_ST(uint32_t, (uint8_t *)&t179 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t179 + 0), t174);
                                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t179 + 8), t178);
                                                gm_l32 = t179;
                                                {
                                                    {
                                                        uint64_t t180 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                                        gm_l24 = t180;
                                                        gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l32) + 8));
                                                        gm_l25 = t181;
                                                        uint64_t t182 = gm_l24;
                                                        uint8_t t183 = (t182 > ((uint64_t)0ULL));
                                                        if (t183) {
                                                            void * t184 = gm_l1;
                                                            gm_b16_8 t185;
                                                            GM_ST(void *, (uint8_t *)&t185, (void *)(gm_sg5gdnrith2i6));
                                                            GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(2));
                                                            gm_b0_1 t186 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t184, t185);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                        uint8_t t188 = (t187 > ((uint64_t)0ULL));
                                                        if (t188) {
                                                            void * t189 = gm_l1;
                                                            void * t190 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                                            uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                                            uint64_t t192 = gm_l24;
                                                            if ((uintptr_t)t192 >= (uintptr_t)(t191)) gm_trap_index((uintptr_t)t192, t191, gm_srcfde9lsgge1ld, 101, 40);
                                                            gm_b16_8 t193 = GM_LD(gm_b16_8, (((uint8_t *)t190) + (uintptr_t)t192 * 16));
                                                            gm_b0_1 t194 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t189, t193);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            void * t195 = gm_l1;
                                                            gm_b16_8 t196;
                                                            GM_ST(void *, (uint8_t *)&t196, (void *)(gm_slgmqgkioa4u6));
                                                            GM_ST(uintptr_t, (uint8_t *)&t196 + 8, (uintptr_t)(2));
                                                            gm_b0_1 t197 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t195, t196);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t198 = gm_l0;
                                                        void * t199 = gm_l1;
                                                        gm_t88rcucg1b7uk t200 = gm_l25;
                                                        void * t201 = gm_l0;
                                                        gm_t88rcucg1b7uk t202 = gm_l17;
                                                        gm_b16_8 t203 = gm_l19;
                                                        uint64_t t204 = gm_l24;
                                                        if (!((uint64_t)(t204) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 104, 76);
                                                        uint32_t t205 = (uint32_t)t204;
                                                        gm_b16_8 t206 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t201, t202, t203, t205);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_f_format_value_vmle7qr((void *)&gm_l33, (void *)NULL, cx, NULL, t198, t199, t200, t206, ((uint8_t)0));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t207 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                                                        if (t207) {
                                                        } else {
                                                            gm_b16_8 t208 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t208);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb19;
                                                    }
gm_lb20:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 98, 21);
                                                }
gm_lb19:;
                                            }
gm_lb18:;
                                            uint64_t t209 = gm_l23;
                                            uint64_t r210; bool o211 = __builtin_add_overflow(t209, ((uint64_t)1ULL), &r210);
                                            uint64_t t212 = r210;
                                            gm_l23 = t212;
                                        }
                                    }
gm_lb16:;
                                    goto gm_lb14;
                                }
gm_lb15:;
                                void * t213 = gm_l0;
                                void * t214 = gm_l1;
                                gm_t88rcucg1b7uk t215 = gm_l17;
                                gm_b16_8 t216 = gm_l19;
                                gm_f_format_value_vmle7qr((void *)&gm_l34, (void *)NULL, cx, NULL, t213, t214, t215, t216, ((uint8_t)0));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t217 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                                if (t217) {
                                } else {
                                    gm_b16_8 t218 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t218);
                                    goto gm_fdone;
                                }
                            }
gm_lb14:;
                            void * t219 = gm_l1;
                            gm_b0_1 t220 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t219, ((uint8_t)41ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                    }
gm_lb12:;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb11:;
            }
            {
                {
                    uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t35) + 24) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)2ULL));
                    if (!t222) {
                        goto gm_lb21;
                    }
                    void * t223 = gm_l1;
                    void * t224 = gm_l4;
                    gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)t224));
                    gm_tnpifv20irnph t226;
                    GM_ST(gm_b16_8, ((uint8_t *)&t226 + 0), t225);
                    gm_b0_1 t227 = gm_f_write_jvie1fn((void *)NULL, cx, NULL, t223, t226);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb21:;
                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 64, 5);
            }
        }
gm_lb1:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_1ivmudg(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2) {
    struct gm_fr_fmt_float_1ivmudg F;
    void * gm_l0; /* out */
    double gm_l1; /* x */
    uint16_t gm_l2; /* bits */
    gm_t43v1gep754th gm_l4; /* sh */
    uint64_t gm_l5; /* n */
    int32_t gm_l6; /* exp */
    uint64_t gm_l7; /* int_len */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 1094u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 gm_l12;
    gm_b16_8 gm_l13;
    double t14 = gm_l1;
    uint8_t t15 = (uint8_t)__builtin_isnan(t14);
    if (t15) {
        void * t16 = gm_l0;
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sfa86erpod86s));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(3));
        gm_b0_1 t18 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    double t19 = gm_l1;
    uint8_t t20 = (uint8_t)__builtin_isinf(t19);
    if (t20) {
        void * t21 = gm_l0;
        double t22 = gm_l1;
        uint8_t t23 = (t22 < ((double)0e0));
        if (t23) {
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_segch6a5dme9u));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
            gm_l12 = t24;
        } else {
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sns75reqq32d2));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(3));
            gm_l12 = t25;
        }
        gm_b16_8 t26 = gm_l12;
        gm_b0_1 t27 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t21, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    double t28 = gm_l1;
    uint8_t t29 = ((t28 == ((double)0e0)));
    if (t29) {
        void * t30 = gm_l0;
        double t31 = gm_l1;
        uint8_t t32 = (uint8_t)(__builtin_signbit(t31) != 0);
        if (t32) {
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s9lclteeapkg2));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(2));
            gm_l13 = t33;
        } else {
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sicgmpca63jln));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(1));
            gm_l13 = t34;
        }
        gm_b16_8 t35 = gm_l13;
        gm_b0_1 t36 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t30, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    double t37 = gm_l1;
    uint8_t t38 = (t37 < ((double)0e0));
    if (t38) {
        void * t39 = gm_l0;
        gm_b0_1 t40 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t39, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t6kvj62qe5fp2 t41;
    for (size_t i42 = 0; i42 < 40; i42++) GM_ST(uint8_t, (uint8_t *)&t41 + i42 * 1, ((uint8_t)0ULL));
    F.l3 = t41;
    double t43 = gm_l1;
    double t44 = (t43 < 0 || ((t43) == 0 && __builtin_signbit(t43))) ? -t43 : t43;
    uint16_t t45 = gm_l2;
    void * t46 = (void *)((uint8_t *)&F.l3);
    uint64_t t47 = ((uintptr_t)((uint64_t)40ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t46 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
    gm_t43v1gep754th t49 = gm_f_fmt_shortest_2l54as9((void *)NULL, cx, NULL, t44, t45, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t49;
    uint64_t t50 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    gm_l5 = t50;
    int32_t t51 = GM_LD(int32_t, (((uint8_t *)&gm_l4) + 8));
    gm_l6 = t51;
    {
        {
            int32_t t52 = gm_l6;
            uint8_t t53 = (t52 >= ((int32_t)-6LL));
            if (!t53) {
                goto gm_lb2;
            }
            int32_t t54 = gm_l6;
            uint8_t t55 = (t54 <= ((int32_t)20LL));
            if (!t55) {
                goto gm_lb2;
            }
            int32_t t56 = gm_l6;
            uint8_t t57 = (t56 >= ((int32_t)0LL));
            if (t57) {
                int32_t t58 = gm_l6;
                if (!((int64_t)(t58) >= 0)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 310, 24);
                uint64_t t59 = (uint64_t)t58;
                uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                if (o61) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 310, 24);
                uint64_t t62 = r60;
                gm_l7 = t62;
                uint64_t t63 = gm_l5;
                uint64_t t64 = gm_l7;
                uint8_t t65 = (t63 <= t64);
                if (t65) {
                    void * t66 = gm_l0;
                    void * t67 = (void *)((uint8_t *)&F.l3);
                    uint64_t t68 = gm_l5;
                    uint64_t t69 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t70 = (uintptr_t)t68;
                    if (t69 > t70 || t70 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t69, t70, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 312, 28);
                    uint64_t t71 = ((uintptr_t)t68) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t72;
                    GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t67 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                    gm_b0_1 t74 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t66, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t75 = gm_l7;
                    uint64_t t76 = gm_l5;
                    uint64_t r77; bool o78 = __builtin_sub_overflow(t75, t76, &r77);
                    if (o78) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 313, 29);
                    uint64_t t79 = r77;
                    gm_l8 = t79;
                    {
                        for (;;) {
                            uint64_t t80 = gm_l9;
                            uint64_t t81 = gm_l8;
                            uint8_t t82 = (t80 < t81);
                            if (!t82) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        void * t83 = gm_l0;
                                        gm_b0_1 t84 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t83, ((uint8_t)48ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 313, 17);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t85 = gm_l9;
                            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                            uint64_t t88 = r86;
                            gm_l9 = t88;
                        }
                    }
gm_lb3:;
                } else {
                    void * t89 = gm_l0;
                    void * t90 = (void *)((uint8_t *)&F.l3);
                    uint64_t t91 = gm_l7;
                    uint64_t t92 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t93 = (uintptr_t)t91;
                    if (t92 > t93 || t93 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t92, t93, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 315, 28);
                    uint64_t t94 = ((uintptr_t)t91) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t95;
                    GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t90 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
                    gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
                    gm_b0_1 t97 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t89, t96);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t98 = gm_l0;
                    gm_b0_1 t99 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t98, ((uint8_t)46ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t100 = gm_l0;
                    void * t101 = (void *)((uint8_t *)&F.l3);
                    uint64_t t102 = gm_l7;
                    uint64_t t103 = gm_l5;
                    uint64_t t104 = (uintptr_t)t102;
                    uint64_t t105 = (uintptr_t)t103;
                    if (t104 > t105 || t105 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t104, t105, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 317, 28);
                    uint64_t t106 = ((uintptr_t)t103) - (uintptr_t)t102;
                    gm_b16_8 t107;
                    GM_ST(void *, (uint8_t *)&t107, (void *)(((uint8_t *)t101 + (uintptr_t)t102 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(t106));
                    gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
                    gm_b0_1 t109 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t100, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            } else {
                void * t110 = gm_l0;
                gm_b16_8 t111;
                GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sjq55q61p743j));
                GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(2));
                gm_b0_1 t112 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t110, t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = ((uint64_t)0ULL);
                int32_t t113 = gm_l6;
                int32_t r114; bool o115 = __builtin_sub_overflow(((int32_t)0LL), t113, &r114);
                if (o115) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 321, 26);
                int32_t t116 = r114;
                int32_t r117; bool o118 = __builtin_sub_overflow(t116, ((int32_t)1LL), &r117);
                if (o118) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 321, 26);
                int32_t t119 = r117;
                if (!((int64_t)(t119) >= 0)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 321, 25);
                uint64_t t120 = (uint64_t)t119;
                gm_l10 = t120;
                {
                    for (;;) {
                        uint64_t t121 = gm_l11;
                        uint64_t t122 = gm_l10;
                        uint8_t t123 = (t121 < t122);
                        if (!t123) {
                            goto gm_lb8;
                        }
                        {
                            {
                                {
                                    void * t124 = gm_l0;
                                    gm_b0_1 t125 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t124, ((uint8_t)48ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 321, 13);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t126 = gm_l11;
                        uint64_t r127; bool o128 = __builtin_add_overflow(t126, ((uint64_t)1ULL), &r127);
                        uint64_t t129 = r127;
                        gm_l11 = t129;
                    }
                }
gm_lb8:;
                void * t130 = gm_l0;
                void * t131 = (void *)((uint8_t *)&F.l3);
                uint64_t t132 = gm_l5;
                uint64_t t133 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t134 = (uintptr_t)t132;
                if (t133 > t134 || t134 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t133, t134, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 322, 24);
                uint64_t t135 = ((uintptr_t)t132) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t136;
                GM_ST(void *, (uint8_t *)&t136, (void *)(((uint8_t *)t131 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(t135));
                gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&t136));
                gm_b0_1 t138 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t130, t137);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t139 = gm_l0;
        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + (uintptr_t)((uint64_t)0ULL) * 1));
        gm_b0_1 t141 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t142 = gm_l5;
        uint8_t t143 = (t142 > ((uint64_t)1ULL));
        if (t143) {
            void * t144 = gm_l0;
            gm_b0_1 t145 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t144, ((uint8_t)46ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t146 = gm_l0;
            void * t147 = (void *)((uint8_t *)&F.l3);
            uint64_t t148 = gm_l5;
            uint64_t t149 = (uintptr_t)((uint64_t)1ULL);
            uint64_t t150 = (uintptr_t)t148;
            if (t149 > t150 || t150 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t149, t150, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 328, 24);
            uint64_t t151 = ((uintptr_t)t148) - (uintptr_t)((uint64_t)1ULL);
            gm_b16_8 t152;
            GM_ST(void *, (uint8_t *)&t152, (void *)(((uint8_t *)t147 + (uintptr_t)((uint64_t)1ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(t151));
            gm_b16_8 t153 = GM_LD(gm_b16_8, ((uint8_t *)&t152));
            gm_b0_1 t154 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t146, t153);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t155 = gm_l0;
        int32_t t156 = gm_l6;
        gm_t19enj90vg8bd t157;
        GM_ST(int32_t, ((uint8_t *)&t157 + 0), t156);
        gm_b0_1 t158 = gm_f_write_jkg06fo((void *)NULL, cx, NULL, t155, t157);
        if (gm_unw.kind) {
            goto gm_lad;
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
__attribute__((aligned(4))) double gm_f_fmt_float_bits_9d6f5r5(void * a0, uint16_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_float_bits_9d6f5r5 F;
    void * gm_l0; /* m */
    uint16_t gm_l1; /* bits */
    gm_b16_8 gm_l2; /* b */
    unsigned __int128 gm_l3; /* raw */
    uint16_t gm_l4; /* h */
    uint8_t gm_l5; /* neg */
    int32_t gm_l6; /* e */
    uint16_t gm_l7; /* man */
    double gm_l8; /* mag */
    GM_STACK_CHECK_SHALLOW(&F, 430u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l9;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l2;
    unsigned __int128 t4 = gm_f_get_uint_bq8c4b7(t2, t3);
    gm_l3 = t4;
    uint16_t t5 = gm_l1;
    uint8_t t6 = ((t5 == ((uint16_t)64ULL)));
    if (t6) {
        unsigned __int128 t7 = gm_l3;
        uint64_t t8 = (uint64_t)t7;
        double t9;
        memset(&t9, 0, sizeof t9); memcpy(&t9, ((uint8_t *)&t8), sizeof t9 < 8 ? sizeof t9 : 8);
        F.ret = t9;
        goto gm_fret;
    }
    uint16_t t10 = gm_l1;
    uint8_t t11 = ((t10 == ((uint16_t)32ULL)));
    if (t11) {
        unsigned __int128 t12 = gm_l3;
        uint32_t t13 = (uint32_t)t12;
        float t14;
        memset(&t14, 0, sizeof t14); memcpy(&t14, ((uint8_t *)&t13), sizeof t14 < 4 ? sizeof t14 : 4);
        double t15 = (double)((double)t14);
        F.ret = t15;
        goto gm_fret;
    }
    unsigned __int128 t16 = gm_l3;
    uint16_t t17 = (uint16_t)t16;
    gm_l4 = t17;
    uint16_t t18 = gm_l4;
    uint16_t t19 = (uint16_t)(t18 & ((uint16_t)32768ULL));
    uint8_t t20 = (!(t19 == ((uint16_t)0ULL)));
    gm_l5 = t20;
    uint16_t t21 = gm_l4;
    unsigned __int128 n22 = (unsigned __int128)((uint64_t)10ULL);
    if (n22 >= 16) gm_trap_shift((uint64_t)n22, "u16", gm_srcfde9lsgge1ld, 203, 15);
    uint16_t t23 = (uint16_t)(t21 >> (int)n22);
    uint16_t t24 = (uint16_t)(t23 & ((uint16_t)31ULL));
    int32_t t25 = (int32_t)t24;
    gm_l6 = t25;
    uint16_t t26 = gm_l4;
    uint16_t t27 = (uint16_t)(t26 & ((uint16_t)1023ULL));
    gm_l7 = t27;
    int32_t t28 = gm_l6;
    uint8_t t29 = ((t28 == ((int32_t)31LL)));
    if (t29) {
        uint16_t t30 = gm_l4;
        uint64_t t31 = (uint64_t)t30;
        uint64_t t32 = (uint64_t)(t31 & ((uint64_t)32768ULL));
        unsigned __int128 n33 = (unsigned __int128)((uint64_t)48ULL);
        if (n33 >= 64) gm_trap_shift((uint64_t)n33, "u64", gm_srcfde9lsgge1ld, 207, 18);
        uint64_t r34 = (uint64_t)((uint64_t)t32 << (int)n33);
        bool o35 = (uint64_t)(r34 >> (int)n33) != t32;
        if (o35) gm_trap("integer overflow in `<<`", gm_srcfde9lsgge1ld, 207, 18);
        uint64_t t36 = r34;
        uint64_t t37 = (uint64_t)(t36 | ((uint64_t)9218868437227405312ULL));
        uint16_t t38 = gm_l7;
        uint8_t t39 = ((t38 == ((uint16_t)0ULL)));
        if (t39) {
            gm_l9 = ((uint64_t)0ULL);
        } else {
            uint16_t t40 = gm_l7;
            uint64_t t41 = (uint64_t)t40;
            unsigned __int128 n42 = (unsigned __int128)((uint64_t)42ULL);
            if (n42 >= 64) gm_trap_shift((uint64_t)n42, "u64", gm_srcfde9lsgge1ld, 207, 125);
            uint64_t r43 = (uint64_t)((uint64_t)t41 << (int)n42);
            bool o44 = (uint64_t)(r43 >> (int)n42) != t41;
            if (o44) gm_trap("integer overflow in `<<`", gm_srcfde9lsgge1ld, 207, 125);
            uint64_t t45 = r43;
            uint64_t t46 = (uint64_t)(((uint64_t)2251799813685248ULL) | t45);
            gm_l9 = t46;
        }
        uint64_t t47 = gm_l9;
        uint64_t t48 = (uint64_t)(t37 | t47);
        double t49;
        memset(&t49, 0, sizeof t49); memcpy(&t49, ((uint8_t *)&t48), sizeof t49 < 8 ? sizeof t49 : 8);
        F.ret = t49;
        goto gm_fret;
    }
    int32_t t50 = gm_l6;
    uint8_t t51 = ((t50 == ((int32_t)0LL)));
    if (t51) {
        uint16_t t52 = gm_l7;
        double t53 = (double)(t52);
        double t54 = gm_f_fmt_pow2_1p38akk(((int32_t)-24LL));
        double t55 = (t53 * t54);
        gm_l8 = t55;
    } else {
        uint16_t t56 = gm_l7;
        uint16_t r57; bool o58 = __builtin_add_overflow(((uint16_t)1024ULL), t56, &r57);
        if (o58) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 209, 66);
        uint16_t t59 = r57;
        double t60 = (double)(t59);
        int32_t t61 = gm_l6;
        int32_t r62; bool o63 = __builtin_sub_overflow(t61, ((int32_t)25LL), &r62);
        if (o63) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 209, 89);
        int32_t t64 = r62;
        double t65 = gm_f_fmt_pow2_1p38akk(t64);
        double t66 = (t60 * t65);
        gm_l8 = t66;
    }
    uint8_t t67 = gm_l5;
    if (t67) {
        double t68 = gm_l8;
        uint64_t t69;
        memset(&t69, 0, sizeof t69); memcpy(&t69, ((uint8_t *)&t68), sizeof t69 < 8 ? sizeof t69 : 8);
        uint64_t t70 = (uint64_t)(t69 | ((uint64_t)9223372036854775808ULL));
        double t71;
        memset(&t71, 0, sizeof t71); memcpy(&t71, ((uint8_t *)&t70), sizeof t71 < 8 ? sizeof t71 : 8);
        F.ret = t71;
        goto gm_fret;
    } else {
        double t72 = gm_l8;
        F.ret = t72;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_float_spec_glt99ob(void *env, gm_node *cx, gm_node *inst, void * a0, double a1, uint16_t a2, void * a3) {
    struct gm_fr_fmt_float_spec_glt99ob F;
    void * gm_l0; /* body */
    double gm_l1; /* a */
    uint16_t gm_l2; /* bits */
    void * gm_l3; /* spec */
    uint32_t gm_l4; /* p */
    gm_b16_8 gm_l5; /* buf */
    gm_b16_8 gm_l6; /* text */
    uint64_t gm_l7; /* e */
    int32_t gm_l8; /* ex */
    gm_t43v1gep754th gm_l10; /* sh */
    uint32_t gm_l11; /* p */
    gm_b16_8 gm_l12; /* buf */
    GM_STACK_CHECK(&F, 905u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t43v1gep754th gm_l13;
    void * t9 = gm_l3;
    gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t9) + 20));
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&t10) + 0));
    uint8_t t12 = (uint8_t)((t11 == ((uint8_t)5ULL)));
    gm_t9qkh0rsooc8d t13;
    GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)5ULL));
    if (t12) {
        {
            {
                void * t14 = gm_l3;
                uint8_t t15 = (uint8_t)(((((uint8_t *)t14) + 12))[4] != 0);
                if (!t15) {
                    goto gm_lb2;
                }
                uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t14) + 12));
                gm_l4 = t16;
                {
                    uint32_t t17 = gm_l4;
                    uint64_t t18 = gm_f_sci_buf_len_tedn1r4(t17);
                    gm_b16_8 t19 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t18, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3pvi109nh9)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t19;
                }
                double t20 = gm_l1;
                uint32_t t21 = gm_l4;
                gm_b16_8 t22 = gm_l5;
                gm_b16_8 t23 = gm_f_sci_oikoiqs(t20, t21, t22);
                gm_l6 = t23;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t26 = gm_l7;
                        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcfde9lsgge1ld, 411, 19);
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)t26 * 1));
                        uint8_t t28 = (!(t27 == ((uint8_t)101ULL)));
                        if (!t28) {
                            goto gm_lb3;
                        }
                        {
                            uint64_t t29 = gm_l7;
                            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                            if (o31) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 411, 40);
                            uint64_t t32 = r30;
                            gm_l7 = t32;
                        }
gm_lb5:;
                    }
                }
gm_lb3:;
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                uint64_t t36 = (uintptr_t)t35;
                uint64_t t37 = (uintptr_t)t34;
                if (t36 > t37 || t37 > (uintptr_t)t34) gm_trap_slice(t36, t37, t34, gm_srcfde9lsgge1ld, 412, 33);
                uint64_t t38 = ((uintptr_t)t34) - (uintptr_t)t35;
                gm_b16_8 t39;
                GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t33 + (uintptr_t)t35 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t42 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t40 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
                gm_t43v1gep754th t44 = gm_f_fmt_split_exp_0kapfov(t39, t43);
                gm_l13 = t44;
                int32_t t45 = GM_LD(int32_t, (((uint8_t *)&gm_l13) + 8));
                gm_l8 = t45;
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t49 = gm_l7;
                uint64_t t50 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t51 = (uintptr_t)t49;
                if (t50 > t51 || t51 > (uintptr_t)t48) gm_trap_slice(t50, t51, t48, gm_srcfde9lsgge1ld, 413, 25);
                uint64_t t52 = ((uintptr_t)t49) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t47 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
                gm_b0_1 t54 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t46, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t55 = gm_l0;
                int32_t t56 = gm_l8;
                gm_t19enj90vg8bd t57;
                GM_ST(int32_t, ((uint8_t *)&t57 + 0), t56);
                gm_b0_1 t58 = gm_f_write_jkg06fo((void *)NULL, cx, NULL, t55, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    gm_b16_8 t59 = gm_l5;
                    gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
                    gm_b0_1 t61 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t60, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k30q9glr4ue)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
            double t62 = gm_l1;
            uint8_t t63 = ((t62 == ((double)0e0)));
            if (t63) {
                void * t64 = gm_l0;
                gm_b16_8 t65;
                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_sdc2n4tsqs8nn));
                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(3));
                gm_b0_1 t66 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t64, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                gm_t6kvj62qe5fp2 t67;
                for (size_t i68 = 0; i68 < 40; i68++) GM_ST(uint8_t, (uint8_t *)&t67 + i68 * 1, ((uint8_t)0ULL));
                F.l9 = t67;
                double t69 = gm_l1;
                uint16_t t70 = gm_l2;
                void * t71 = (void *)((uint8_t *)&F.l9);
                uint64_t t72 = ((uintptr_t)((uint64_t)40ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t73;
                GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t71 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
                gm_t43v1gep754th t74 = gm_f_fmt_shortest_2l54as9((void *)NULL, cx, NULL, t69, t70, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t74;
                void * t75 = gm_l0;
                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + (uintptr_t)((uint64_t)0ULL) * 1));
                gm_b0_1 t77 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t75, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t78 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                uint8_t t79 = (t78 > ((uint64_t)1ULL));
                if (t79) {
                    void * t80 = gm_l0;
                    gm_b0_1 t81 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t80, ((uint8_t)46ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t82 = gm_l0;
                    void * t83 = (void *)((uint8_t *)&F.l9);
                    uint64_t t84 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                    uint64_t t85 = (uintptr_t)((uint64_t)1ULL);
                    uint64_t t86 = (uintptr_t)t84;
                    if (t85 > t86 || t86 > (uintptr_t)((uint64_t)40ULL)) gm_trap_slice(t85, t86, ((uint64_t)40ULL), gm_srcfde9lsgge1ld, 424, 29);
                    uint64_t t87 = ((uintptr_t)t84) - (uintptr_t)((uint64_t)1ULL);
                    gm_b16_8 t88;
                    GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t83 + (uintptr_t)((uint64_t)1ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
                    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                    gm_b0_1 t90 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t82, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t91 = gm_l0;
                int32_t t92 = GM_LD(int32_t, (((uint8_t *)&gm_l10) + 8));
                gm_t19enj90vg8bd t93;
                GM_ST(int32_t, ((uint8_t *)&t93 + 0), t92);
                gm_b0_1 t94 = gm_f_write_jkg06fo((void *)NULL, cx, NULL, t91, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
gm_lb1:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t95 = gm_l3;
            uint8_t t96 = (uint8_t)(((((uint8_t *)t95) + 12))[4] != 0);
            if (!t96) {
                goto gm_lb7;
            }
            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)t95) + 12));
            gm_l11 = t97;
            {
                uint32_t t98 = gm_l11;
                uint64_t t99 = gm_f_fixed_buf_len_gor7a4d(t98);
                gm_b16_8 t100 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t99, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kbfuu8gel4m)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t100;
            }
            void * t101 = gm_l0;
            double t102 = gm_l1;
            uint32_t t103 = gm_l11;
            gm_b16_8 t104 = gm_l12;
            gm_b16_8 t105 = gm_f_fixed_rppim5r(t102, t103, t104);
            gm_b0_1 t106 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t101, t105);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_b16_8 t107 = gm_l12;
                gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
                gm_b0_1 t109 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t108, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kkpcsaqkj4k)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb7:;
    }
gm_lb6:;
    void * t110 = gm_l0;
    double t111 = gm_l1;
    uint16_t t112 = gm_l2;
    gm_b0_1 t113 = gm_f_fmt_float_1ivmudg((void *)NULL, cx, NULL, t110, t111, t112);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fmt_int_svhqra7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_fmt_int_svhqra7 F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    unsigned __int128 gm_l4; /* v */
    gm_ttovhfee8mf28 gm_l5; /* info */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tg5lql6itufk7 gm_l6;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_b16_8 t4 = gm_l3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    unsigned __int128 t6 = gm_f_get_int_pg7p4gc(t2, GM_CONV(gm_csguankko4lmhd, t3), t5);
    gm_l4 = t6;
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l2;
    gm_tg5lql6itufk7 t9 = gm_f_int_info_ulcevdv(t7, GM_CONV(gm_csguankko4lmhd, t8));
    gm_l6 = t9;
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t10) {
        gm_ttovhfee8mf28 t11 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l6));
        gm_l5 = t11;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
    if (t12) {
        void * t13 = gm_l1;
        unsigned __int128 t14 = gm_l4;
        __int128 t15;
        memset(&t15, 0, sizeof t15); memcpy(&t15, ((uint8_t *)&t14), sizeof t15 < 16 ? sizeof t15 : 16);
        gm_tpl3q6e8s9qo1 t16;
        GM_ST(__int128, ((uint8_t *)&t16 + 0), t15);
        gm_b0_1 t17 = gm_f_write_cnos3th((void *)NULL, cx, NULL, t13, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t18 = gm_l1;
        unsigned __int128 t19 = gm_l4;
        gm_tsn2omssg6cpf t20;
        GM_ST(unsigned __int128, ((uint8_t *)&t20 + 0), t19);
        gm_b0_1 t21 = gm_f_write_1599ben((void *)NULL, cx, NULL, t18, t20);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_pad_ev4lnnu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint32_t a3, uint8_t a4, gm_t9qkh0rsooc8d a5, uint8_t a6, uint8_t a7) {
    struct gm_fr_fmt_pad_ev4lnnu F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* head */
    gm_b16_8 gm_l2; /* body */
    uint32_t gm_l3; /* width */
    uint8_t gm_l4; /* fill */
    gm_t9qkh0rsooc8d gm_l5; /* align */
    uint8_t gm_l6; /* zero */
    uint8_t gm_l7; /* number */
    uint64_t gm_l8; /* len */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* c */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l14; /* c */
    uint64_t gm_l15; /* gap */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* before */
    uint64_t gm_l19; /* after */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    GM_STACK_CHECK(&F, 748u);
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
    gm_l8 = ((uint64_t)0ULL);
    gm_b16_8 t32 = gm_l1;
    gm_l9 = t32;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t33 = gm_l10;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t35 = (t33 < t34);
            if (!t35) {
                goto gm_lb1;
            }
            {
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t38 = gm_l10;
                {
                    {
                        uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t36) + (uintptr_t)t38 * 1));
                        gm_l11 = t39;
                        uint8_t t40 = gm_l11;
                        uint8_t t41 = (uint8_t)(t40 & ((uint8_t)192ULL));
                        uint8_t t42 = (!(t41 == ((uint8_t)128ULL)));
                        if (t42) {
                            uint64_t t43 = gm_l8;
                            uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                            if (o45) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 443, 47);
                            uint64_t t46 = r44;
                            gm_l8 = t46;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 443, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t47 = gm_l10;
            uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)1ULL), &r48);
            uint64_t t50 = r48;
            gm_l10 = t50;
        }
    }
gm_lb1:;
    gm_b16_8 t51 = gm_l2;
    gm_l12 = t51;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t52 = gm_l13;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t54 = (t52 < t53);
            if (!t54) {
                goto gm_lb6;
            }
            {
                void * t55 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t57 = gm_l13;
                {
                    {
                        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t55) + (uintptr_t)t57 * 1));
                        gm_l14 = t58;
                        uint8_t t59 = gm_l14;
                        uint8_t t60 = (uint8_t)(t59 & ((uint8_t)192ULL));
                        uint8_t t61 = (!(t60 == ((uint8_t)128ULL)));
                        if (t61) {
                            uint64_t t62 = gm_l8;
                            uint64_t r63; bool o64 = __builtin_add_overflow(t62, ((uint64_t)1ULL), &r63);
                            if (o64) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 444, 47);
                            uint64_t t65 = r63;
                            gm_l8 = t65;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 444, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t66 = gm_l13;
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            uint64_t t69 = r67;
            gm_l13 = t69;
        }
    }
gm_lb6:;
    uint32_t t70 = gm_l3;
    uint64_t t71 = (uint64_t)t70;
    uint64_t t72 = gm_l8;
    uint8_t t73 = (t71 > t72);
    if (t73) {
        uint32_t t74 = gm_l3;
        uint64_t t75 = (uint64_t)t74;
        uint64_t t76 = gm_l8;
        uint64_t r77; bool o78 = __builtin_sub_overflow(t75, t76, &r77);
        if (o78) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 445, 36);
        uint64_t t79 = r77;
        gm_l15 = t79;
    } else {
        gm_l15 = ((uint64_t)0ULL);
    }
    uint8_t t80 = gm_l6;
    if (t80) {
        void * t81 = gm_l0;
        gm_b16_8 t82 = gm_l1;
        gm_b0_1 t83 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t81, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = ((uint64_t)0ULL);
        uint64_t t84 = gm_l15;
        gm_l16 = t84;
        {
            for (;;) {
                uint64_t t85 = gm_l17;
                uint64_t t86 = gm_l16;
                uint8_t t87 = (t85 < t86);
                if (!t87) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            void * t88 = gm_l0;
                            gm_b0_1 t89 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t88, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 448, 9);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t90 = gm_l17;
                uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
                uint64_t t93 = r91;
                gm_l17 = t93;
            }
        }
gm_lb11:;
        void * t94 = gm_l0;
        gm_b16_8 t95 = gm_l2;
        gm_b0_1 t96 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t94, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_l18 = ((uint64_t)0ULL);
    gm_l19 = ((uint64_t)0ULL);
    {
        {
            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)1ULL));
            if (!t98) {
                goto gm_lb17;
            }
            uint64_t t99 = gm_l15;
            gm_l19 = t99;
            goto gm_lb16;
        }
gm_lb17:;
        {
            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)2ULL));
            if (!t101) {
                goto gm_lb18;
            }
            uint64_t t102 = gm_l15;
            gm_l18 = t102;
            goto gm_lb16;
        }
gm_lb18:;
        {
            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)3ULL));
            if (!t104) {
                goto gm_lb19;
            }
            uint64_t t105 = gm_l15;
            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcfde9lsgge1ld, 458, 22);
            uint64_t t106 = (uint64_t)(t105 / ((uint64_t)2ULL));
            gm_l18 = t106;
            uint64_t t107 = gm_l15;
            uint64_t t108 = gm_l15;
            if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcfde9lsgge1ld, 459, 27);
            uint64_t t109 = (uint64_t)(t108 / ((uint64_t)2ULL));
            uint64_t r110; bool o111 = __builtin_sub_overflow(t107, t109, &r110);
            if (o111) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 459, 21);
            uint64_t t112 = r110;
            gm_l19 = t112;
            goto gm_lb16;
        }
gm_lb19:;
        {
            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)0ULL));
            if (!t114) {
                goto gm_lb20;
            }
            uint8_t t115 = gm_l7;
            if (t115) {
                uint64_t t116 = gm_l15;
                gm_l18 = t116;
            } else {
                uint64_t t117 = gm_l15;
                gm_l19 = t117;
            }
            goto gm_lb16;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 454, 5);
    }
gm_lb16:;
    gm_l21 = ((uint64_t)0ULL);
    uint64_t t118 = gm_l18;
    gm_l20 = t118;
    {
        for (;;) {
            uint64_t t119 = gm_l21;
            uint64_t t120 = gm_l20;
            uint8_t t121 = (t119 < t120);
            if (!t121) {
                goto gm_lb21;
            }
            {
                {
                    {
                        void * t122 = gm_l0;
                        uint8_t t123 = gm_l4;
                        gm_b0_1 t124 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t122, t123);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb24;
                    }
gm_lb25:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 465, 5);
                }
gm_lb24:;
            }
gm_lb23:;
            uint64_t t125 = gm_l21;
            uint64_t r126; bool o127 = __builtin_add_overflow(t125, ((uint64_t)1ULL), &r126);
            uint64_t t128 = r126;
            gm_l21 = t128;
        }
    }
gm_lb21:;
    void * t129 = gm_l0;
    gm_b16_8 t130 = gm_l1;
    gm_b0_1 t131 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t129, t130);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t132 = gm_l0;
    gm_b16_8 t133 = gm_l2;
    gm_b0_1 t134 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t132, t133);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l23 = ((uint64_t)0ULL);
    uint64_t t135 = gm_l19;
    gm_l22 = t135;
    {
        for (;;) {
            uint64_t t136 = gm_l23;
            uint64_t t137 = gm_l22;
            uint8_t t138 = (t136 < t137);
            if (!t138) {
                goto gm_lb26;
            }
            {
                {
                    {
                        void * t139 = gm_l0;
                        uint8_t t140 = gm_l4;
                        gm_b0_1 t141 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t139, t140);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb29;
                    }
gm_lb30:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 468, 5);
                }
gm_lb29:;
            }
gm_lb28:;
            uint64_t t142 = gm_l23;
            uint64_t r143; bool o144 = __builtin_add_overflow(t142, ((uint64_t)1ULL), &r143);
            uint64_t t145 = r143;
            gm_l23 = t145;
        }
    }
gm_lb26:;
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
extern __attribute__((aligned(4))) double gm_f_fmt_pow2_1p38akk(int32_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fmt_quote_f7sotri(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_fmt_quote_f7sotri F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* bytes */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* c */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 637u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l5;
    uint64_t gm_l6;
    void * t15 = gm_l0;
    gm_b0_1 t16 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t15, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l2;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t22 = gm_l2;
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                gm_l3 = t23;
                uint64_t t24 = gm_l2;
                uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                if (o26) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 132, 9);
                uint64_t t27 = r25;
                gm_l2 = t27;
                uint8_t t28 = gm_l3;
                uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                if (t29) {
                    void * t30 = gm_l0;
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_smee1janbl2t9));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
                    gm_b0_1 t32 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t30, t31);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    uint8_t t33 = gm_l3;
                    uint8_t t34 = ((t33 == ((uint8_t)92ULL)));
                    if (t34) {
                        void * t35 = gm_l0;
                        gm_b16_8 t36;
                        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s3p8gug7bvl1p));
                        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
                        gm_b0_1 t37 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t35, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        uint8_t t38 = gm_l3;
                        uint8_t t39 = ((t38 == ((uint8_t)10ULL)));
                        if (t39) {
                            void * t40 = gm_l0;
                            gm_b16_8 t41;
                            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s6gt8b7hsisgu));
                            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(2));
                            gm_b0_1 t42 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t40, t41);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            uint8_t t43 = gm_l3;
                            uint8_t t44 = ((t43 == ((uint8_t)13ULL)));
                            if (t44) {
                                void * t45 = gm_l0;
                                gm_b16_8 t46;
                                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(2));
                                gm_b0_1 t47 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                uint8_t t48 = gm_l3;
                                uint8_t t49 = ((t48 == ((uint8_t)9ULL)));
                                if (t49) {
                                    void * t50 = gm_l0;
                                    gm_b16_8 t51;
                                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s22g482qk7a40));
                                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(2));
                                    gm_b0_1 t52 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t50, t51);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    uint8_t t53 = gm_l3;
                                    uint8_t t54 = ((t53 == ((uint8_t)0ULL)));
                                    if (t54) {
                                        void * t55 = gm_l0;
                                        gm_b16_8 t56;
                                        GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s2v5amvfkfoll));
                                        GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(2));
                                        gm_b0_1 t57 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t55, t56);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        {
                                            {
                                                uint8_t t58 = gm_l3;
                                                uint8_t t59 = (t58 >= ((uint8_t)32ULL));
                                                if (!t59) {
                                                    goto gm_lb5;
                                                }
                                                uint8_t t60 = gm_l3;
                                                uint8_t t61 = (t60 <= ((uint8_t)126ULL));
                                                if (!t61) {
                                                    goto gm_lb5;
                                                }
                                                void * t62 = gm_l0;
                                                uint8_t t63 = gm_l3;
                                                gm_b0_1 t64 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t62, t63);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb4;
                                            }
gm_lb5:;
                                            {
                                                {
                                                    uint8_t t65 = gm_l3;
                                                    uint8_t t66 = (t65 >= ((uint8_t)194ULL));
                                                    if (!t66) {
                                                        goto gm_lb7;
                                                    }
                                                    uint8_t t67 = gm_l3;
                                                    uint8_t t68 = (t67 <= ((uint8_t)223ULL));
                                                    if (!t68) {
                                                        goto gm_lb7;
                                                    }
                                                    gm_l4 = ((uint64_t)2ULL);
                                                    goto gm_lb6;
                                                }
gm_lb7:;
                                                {
                                                    {
                                                        uint8_t t69 = gm_l3;
                                                        uint8_t t70 = (t69 >= ((uint8_t)224ULL));
                                                        if (!t70) {
                                                            goto gm_lb9;
                                                        }
                                                        uint8_t t71 = gm_l3;
                                                        uint8_t t72 = (t71 <= ((uint8_t)239ULL));
                                                        if (!t72) {
                                                            goto gm_lb9;
                                                        }
                                                        gm_l5 = ((uint64_t)3ULL);
                                                        goto gm_lb8;
                                                    }
gm_lb9:;
                                                    {
                                                        {
                                                            uint8_t t73 = gm_l3;
                                                            uint8_t t74 = (t73 >= ((uint8_t)240ULL));
                                                            if (!t74) {
                                                                goto gm_lb11;
                                                            }
                                                            uint8_t t75 = gm_l3;
                                                            uint8_t t76 = (t75 <= ((uint8_t)244ULL));
                                                            if (!t76) {
                                                                goto gm_lb11;
                                                            }
                                                            gm_l6 = ((uint64_t)4ULL);
                                                            goto gm_lb10;
                                                        }
gm_lb11:;
                                                        gm_l6 = ((uint64_t)0ULL);
                                                    }
gm_lb10:;
                                                    uint64_t t77 = gm_l6;
                                                    gm_l5 = t77;
                                                }
gm_lb8:;
                                                uint64_t t78 = gm_l5;
                                                gm_l4 = t78;
                                            }
gm_lb6:;
                                            {
                                                {
                                                    uint64_t t79 = gm_l4;
                                                    uint8_t t80 = (t79 > ((uint64_t)0ULL));
                                                    if (!t80) {
                                                        goto gm_lb13;
                                                    }
                                                    uint64_t t81 = gm_l2;
                                                    uint64_t r82; bool o83 = __builtin_sub_overflow(t81, ((uint64_t)1ULL), &r82);
                                                    if (o83) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 149, 26);
                                                    uint64_t t84 = r82;
                                                    uint64_t t85 = gm_l4;
                                                    uint64_t r86; bool o87 = __builtin_add_overflow(t84, t85, &r86);
                                                    if (o87) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 149, 26);
                                                    uint64_t t88 = r86;
                                                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint8_t t90 = (t88 <= t89);
                                                    if (!t90) {
                                                        goto gm_lb13;
                                                    }
                                                    void * t91 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t93 = gm_l2;
                                                    uint64_t r94; bool o95 = __builtin_sub_overflow(t93, ((uint64_t)1ULL), &r94);
                                                    if (o95) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 149, 74);
                                                    uint64_t t96 = r94;
                                                    uint64_t t97 = gm_l2;
                                                    uint64_t r98; bool o99 = __builtin_sub_overflow(t97, ((uint64_t)1ULL), &r98);
                                                    if (o99) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 149, 81);
                                                    uint64_t t100 = r98;
                                                    uint64_t t101 = gm_l4;
                                                    uint64_t r102; bool o103 = __builtin_add_overflow(t100, t101, &r102);
                                                    if (o103) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 149, 81);
                                                    uint64_t t104 = r102;
                                                    uint64_t t105 = (uintptr_t)t96;
                                                    uint64_t t106 = (uintptr_t)t104;
                                                    if (t105 > t106 || t106 > (uintptr_t)t92) gm_trap_slice(t105, t106, t92, gm_srcfde9lsgge1ld, 149, 68);
                                                    uint64_t t107 = ((uintptr_t)t104) - (uintptr_t)t96;
                                                    gm_b16_8 t108;
                                                    GM_ST(void *, (uint8_t *)&t108, (void *)(((uint8_t *)t91 + (uintptr_t)t96 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(t107));
                                                    uint8_t t109 = gm_f_fmt_valid_utf8_9mug7al(t108);
                                                    if (!t109) {
                                                        goto gm_lb13;
                                                    }
                                                    void * t110 = gm_l0;
                                                    void * t111 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                    uint64_t t113 = gm_l2;
                                                    uint64_t r114; bool o115 = __builtin_sub_overflow(t113, ((uint64_t)1ULL), &r114);
                                                    if (o115) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 150, 34);
                                                    uint64_t t116 = r114;
                                                    uint64_t t117 = gm_l2;
                                                    uint64_t r118; bool o119 = __builtin_sub_overflow(t117, ((uint64_t)1ULL), &r118);
                                                    if (o119) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 150, 41);
                                                    uint64_t t120 = r118;
                                                    uint64_t t121 = gm_l4;
                                                    uint64_t r122; bool o123 = __builtin_add_overflow(t120, t121, &r122);
                                                    if (o123) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 150, 41);
                                                    uint64_t t124 = r122;
                                                    uint64_t t125 = (uintptr_t)t116;
                                                    uint64_t t126 = (uintptr_t)t124;
                                                    if (t125 > t126 || t126 > (uintptr_t)t112) gm_trap_slice(t125, t126, t112, gm_srcfde9lsgge1ld, 150, 28);
                                                    uint64_t t127 = ((uintptr_t)t124) - (uintptr_t)t116;
                                                    gm_b16_8 t128;
                                                    GM_ST(void *, (uint8_t *)&t128, (void *)(((uint8_t *)t111 + (uintptr_t)t116 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(t127));
                                                    gm_b0_1 t129 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t110, t128);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint64_t t130 = gm_l2;
                                                    uint64_t t131 = gm_l4;
                                                    uint64_t r132; bool o133 = __builtin_sub_overflow(t131, ((uint64_t)1ULL), &r132);
                                                    if (o133) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 151, 22);
                                                    uint64_t t134 = r132;
                                                    uint64_t r135; bool o136 = __builtin_add_overflow(t130, t134, &r135);
                                                    if (o136) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 151, 17);
                                                    uint64_t t137 = r135;
                                                    gm_l2 = t137;
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                void * t138 = gm_l0;
                                                uint8_t t139 = gm_l3;
                                                gm_t9qkh0rsooc8d t140;
                                                GM_ST(uint8_t, ((uint8_t *)&t140 + 0), t139);
                                                gm_b0_1 t141 = gm_f_write_fsqql49((void *)NULL, cx, NULL, t138, t140);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb12:;
                                        }
gm_lb4:;
                                    }
                                }
                            }
                        }
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t142 = gm_l0;
    gm_b0_1 t143 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t142, ((uint8_t)34ULL));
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
inline __attribute__((aligned(4))) void gm_f_fmt_seq_c3i8abi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3, gm_b16_8 a4, uint64_t a5) {
    struct gm_fr_fmt_seq_c3i8abi F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint64_t gm_l3; /* esz */
    gm_b16_8 gm_l4; /* data */
    uint64_t gm_l5; /* n */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    GM_STACK_CHECK(&F, 347u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tl572d7579hns gm_l9;
    void * t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t7, ((uint8_t)91ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t9 = gm_l5;
    gm_l6 = t9;
    {
        for (;;) {
            uint64_t t10 = gm_l7;
            uint64_t t11 = gm_l6;
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l7;
                        gm_l8 = t13;
                        uint64_t t14 = gm_l8;
                        uint8_t t15 = (t14 > ((uint64_t)0ULL));
                        if (t15) {
                            void * t16 = gm_l1;
                            gm_b16_8 t17;
                            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(2));
                            gm_b0_1 t18 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t16, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t19 = gm_l0;
                        void * t20 = gm_l1;
                        gm_t88rcucg1b7uk t21 = gm_l2;
                        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t24 = gm_l8;
                        uint64_t t25 = gm_l3;
                        uint64_t r26; bool o27 = __builtin_mul_overflow(t24, t25, &r26);
                        if (o27) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 121, 45);
                        uint64_t t28 = r26;
                        uint64_t t29 = gm_l8;
                        uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
                        if (o31) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 121, 55);
                        uint64_t t32 = r30;
                        uint64_t t33 = gm_l3;
                        uint64_t r34; bool o35 = __builtin_mul_overflow(t32, t33, &r34);
                        if (o35) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 121, 54);
                        uint64_t t36 = r34;
                        uint64_t t37 = (uintptr_t)t28;
                        uint64_t t38 = (uintptr_t)t36;
                        if (t37 > t38 || t38 > (uintptr_t)t23) gm_trap_slice(t37, t38, t23, gm_srcfde9lsgge1ld, 121, 40);
                        uint64_t t39 = ((uintptr_t)t36) - (uintptr_t)t28;
                        gm_b16_8 t40;
                        GM_ST(void *, (uint8_t *)&t40, (void *)(((uint8_t *)t22 + (uintptr_t)t28 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(t39));
                        gm_f_format_value_vmle7qr((void *)&gm_l9, (void *)NULL, cx, NULL, t19, t20, t21, t40, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                        if (t41) {
                        } else {
                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t42);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 119, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l7;
            uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
            uint64_t t46 = r44;
            gm_l7 = t46;
        }
    }
gm_lb1:;
    void * t47 = gm_l1;
    gm_b0_1 t48 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t47, ((uint8_t)93ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest16_cln2heq(void *env, gm_node *cx, gm_node *inst, double a0, gm_b16_8 a1) {
    struct gm_fr_fmt_shortest16_cln2heq F;
    double gm_l0; /* x */
    gm_b16_8 gm_l1; /* dig */
    uint64_t gm_l2; /* h */
    int32_t gm_l3; /* be */
    uint8_t gm_l4; /* low */
    int32_t gm_l5; /* q */
    double gm_l6; /* c */
    uint32_t gm_l7; /* cu */
    double gm_l8; /* ulp */
    double gm_l9; /* hi */
    double gm_l10; /* lo */
    uint8_t gm_l11; /* incl */
    gm_t7mlrlibdq1ja gm_l12; /* buf */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint8_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* digits */
    gm_b16_8 gm_l17; /* text */
    gm_t43v1gep754th gm_l18; /* sp */
    int64_t gm_l19; /* d */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* k */
    int32_t gm_l23; /* e10 */
    gm_t7vno1ieejig6 gm_l24; /* <tmp> */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    int64_t gm_l27; /* delta */
    int64_t gm_l28; /* cand */
    gm_b16_8 gm_l29; /* s */
    gm_ttiiv5vhiuvvr gm_l30; /* e */
    double gm_l31; /* v */
    uint8_t gm_l32; /* ok */
    gm_b16_8 gm_l33; /* nb */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* k */
    GM_STACK_CHECK(&F, 1586u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tspt3vn9ljcnd gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    {
        double t24 = gm_l0;
        uint64_t t25;
        memset(&t25, 0, sizeof t25); memcpy(&t25, ((uint8_t *)&t24), sizeof t25 < 8 ? sizeof t25 : 8);
        gm_l2 = t25;
        uint64_t t26 = gm_l2;
        unsigned __int128 n27 = (unsigned __int128)((uint64_t)52ULL);
        if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_srcfde9lsgge1ld, 253, 13);
        uint64_t t28 = (uint64_t)(t26 >> (int)n27);
        uint64_t t29 = (uint64_t)(t28 & ((uint64_t)2047ULL));
        int32_t t30 = (int32_t)t29;
        int32_t r31; bool o32 = __builtin_sub_overflow(t30, ((int32_t)1023LL), &r31);
        if (o32) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 253, 11);
        int32_t t33 = r31;
        gm_l3 = t33;
        int32_t t34 = gm_l3;
        uint8_t t35 = (t34 < ((int32_t)-14LL));
        gm_l4 = t35;
        uint8_t t36 = gm_l4;
        if (t36) {
            gm_l5 = ((int32_t)-24LL);
        } else {
            int32_t t37 = gm_l3;
            int32_t r38; bool o39 = __builtin_sub_overflow(t37, ((int32_t)10LL), &r38);
            if (o39) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 255, 36);
            int32_t t40 = r38;
            gm_l5 = t40;
        }
        double t41 = gm_l0;
        int32_t t42 = gm_l5;
        double t43 = gm_f_fmt_pow2_1p38akk(t42);
        double t44 = (t41 / t43);
        gm_l6 = t44;
        double t45 = gm_l6;
        double t46 = (double)t45;
        double t47 = __builtin_trunc(t46);
        if (!(__builtin_isfinite(t47) && t47 >= 0e0 && t47 < 4.294967296e9)) gm_trap("float to integer conversion out of range", gm_srcfde9lsgge1ld, 257, 11);
        uint32_t t48 = (uint32_t)t47;
        gm_l7 = t48;
        int32_t t49 = gm_l5;
        double t50 = gm_f_fmt_pow2_1p38akk(t49);
        gm_l8 = t50;
        double t51 = gm_l0;
        double t52 = gm_l8;
        double t53 = (t52 / ((double)2e0));
        double t54 = (t51 + t53);
        gm_l9 = t54;
        {
            {
                uint32_t t55 = gm_l7;
                uint8_t t56 = ((t55 == ((uint32_t)1024ULL)));
                if (!t56) {
                    goto gm_lb2;
                }
                int32_t t57 = gm_l5;
                uint8_t t58 = (t57 > ((int32_t)-24LL));
                if (!t58) {
                    goto gm_lb2;
                }
                double t59 = gm_l0;
                double t60 = gm_l8;
                double t61 = (t60 / ((double)4e0));
                double t62 = (t59 - t61);
                gm_l10 = t62;
                goto gm_lb1;
            }
gm_lb2:;
            double t63 = gm_l0;
            double t64 = gm_l8;
            double t65 = (t64 / ((double)2e0));
            double t66 = (t63 - t65);
            gm_l10 = t66;
        }
gm_lb1:;
        uint32_t t67 = gm_l7;
        uint32_t t68 = (uint32_t)(t67 & ((uint32_t)1ULL));
        uint8_t t69 = ((t68 == ((uint32_t)0ULL)));
        gm_l11 = t69;
        gm_t7mlrlibdq1ja t70;
        for (size_t i71 = 0; i71 < 32; i71++) GM_ST(uint8_t, (uint8_t *)&t70 + i71 * 1, ((uint8_t)0ULL));
        gm_l12 = t70;
        gm_l14 = ((uint64_t)1ULL);
        gm_l13 = ((uint64_t)17ULL);
        uint64_t t72 = gm_l14;
        uint64_t t73 = gm_l13;
        uint8_t t74 = (t72 <= t73);
        gm_l15 = t74;
    }
    {
        {
            for (;;) {
                uint8_t t75 = gm_l15;
                if (!t75) {
                    goto gm_lb3;
                }
                {
                    {
                        {
                            uint64_t t76 = gm_l14;
                            gm_l16 = t76;
                            double t77 = gm_l0;
                            uint64_t t78 = gm_l16;
                            uint64_t r79; bool o80 = __builtin_sub_overflow(t78, ((uint64_t)1ULL), &r79);
                            if (o80) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 264, 32);
                            uint64_t t81 = r79;
                            if (!((uint64_t)(t81) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 264, 31);
                            uint32_t t82 = (uint32_t)t81;
                            void * t83 = (void *)((uint8_t *)&gm_l12);
                            uint64_t t84 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t85;
                            GM_ST(void *, (uint8_t *)&t85, (void *)(((uint8_t *)t83 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(t84));
                            gm_b16_8 t86 = gm_f_sci_oikoiqs(t77, t82, t85);
                            gm_l17 = t86;
                            gm_b16_8 t87 = gm_l17;
                            gm_b16_8 t88 = gm_l1;
                            gm_t43v1gep754th t89 = gm_f_fmt_split_exp_0kapfov(t87, t88);
                            gm_l18 = t89;
                            gm_l19 = ((int64_t)0LL);
                            gm_l21 = ((uint64_t)0ULL);
                            uint64_t t90 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                            gm_l20 = t90;
                            {
                                for (;;) {
                                    uint64_t t91 = gm_l21;
                                    uint64_t t92 = gm_l20;
                                    uint8_t t93 = (t91 < t92);
                                    if (!t93) {
                                        goto gm_lb8;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t94 = gm_l21;
                                                gm_l22 = t94;
                                                int64_t t95 = gm_l19;
                                                int64_t r96; bool o97 = __builtin_mul_overflow(t95, ((int64_t)10LL), &r96);
                                                if (o97) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 267, 32);
                                                int64_t t98 = r96;
                                                void * t99 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                uint64_t t101 = gm_l22;
                                                if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srcfde9lsgge1ld, 267, 45);
                                                uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)t99) + (uintptr_t)t101 * 1));
                                                uint8_t r103; bool o104 = __builtin_sub_overflow(t102, ((uint8_t)48ULL), &r103);
                                                if (o104) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 267, 45);
                                                uint8_t t105 = r103;
                                                int64_t t106 = (int64_t)t105;
                                                int64_t r107; bool o108 = __builtin_add_overflow(t98, t106, &r107);
                                                if (o108) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 267, 32);
                                                int64_t t109 = r107;
                                                gm_l19 = t109;
                                                goto gm_lb11;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 267, 9);
                                        }
gm_lb11:;
                                    }
gm_lb10:;
                                    uint64_t t110 = gm_l21;
                                    uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)1ULL), &r111);
                                    uint64_t t113 = r111;
                                    gm_l21 = t113;
                                }
                            }
gm_lb8:;
                            int32_t t114 = GM_LD(int32_t, (((uint8_t *)&gm_l18) + 8));
                            uint64_t t115 = gm_l16;
                            uint64_t r116; bool o117 = __builtin_sub_overflow(t115, ((uint64_t)1ULL), &r116);
                            if (o117) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 268, 26);
                            uint64_t t118 = r116;
                            if (!((uint64_t)(t118) <= 2147483647ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 268, 25);
                            int32_t t119 = (int32_t)t118;
                            int32_t r120; bool o121 = __builtin_sub_overflow(t114, t119, &r120);
                            if (o121) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 268, 16);
                            int32_t t122 = r120;
                            gm_l23 = t122;
                            gm_t7vno1ieejig6 t123;
                            GM_ST(int64_t, ((uint8_t *)&t123 + 0), ((int64_t)0LL));
                            GM_ST(int64_t, ((uint8_t *)&t123 + 8), ((int64_t)-1LL));
                            GM_ST(int64_t, ((uint8_t *)&t123 + 16), ((int64_t)1LL));
                            gm_l24 = t123;
                            void * t124 = (void *)((uint8_t *)&gm_l24);
                            uint64_t t125 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t126;
                            GM_ST(void *, (uint8_t *)&t126, (void *)(((uint8_t *)t124 + (uintptr_t)((uint64_t)0ULL) * 8)));
                            GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(t125));
                            gm_l25 = t126;
                            gm_l26 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t127 = gm_l26;
                                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                    uint8_t t129 = (t127 < t128);
                                    if (!t129) {
                                        goto gm_lb13;
                                    }
                                    {
                                        void * t130 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                        uint64_t t132 = gm_l26;
                                        {
                                            {
                                                int64_t t133 = GM_LD(int64_t, (((uint8_t *)t130) + (uintptr_t)t132 * 8));
                                                gm_l27 = t133;
                                                int64_t t134 = gm_l19;
                                                int64_t t135 = gm_l27;
                                                int64_t r136; bool o137 = __builtin_add_overflow(t134, t135, &r136);
                                                if (o137) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 272, 21);
                                                int64_t t138 = r136;
                                                gm_l28 = t138;
                                                int64_t t139 = gm_l28;
                                                uint8_t t140 = (t139 <= ((int64_t)0LL));
                                                if (t140) {
                                                    goto gm_lb15;
                                                }
                                                int64_t t141 = gm_l28;
                                                int32_t t142 = gm_l23;
                                                gm_tnur0m5k1ttis t143;
                                                GM_ST(uint32_t, (uint8_t *)&t143 + 12, 0);
                                                GM_ST(int64_t, ((uint8_t *)&t143 + 0), t141);
                                                GM_ST(int32_t, ((uint8_t *)&t143 + 8), t142);
                                                gm_b16_8 t144 = gm_f_format_13oum9l((void *)NULL, cx, NULL, t143);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l29 = t144;
                                                {
                                                    gm_b16_8 t145 = gm_l29;
                                                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                                                    gm_f_parse_float_17hgksa((void *)&gm_l37, t146);
                                                }
                                                uint8_t t147 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                                                if (t147) {
                                                    double t148 = GM_LD(double, (((uint8_t *)&gm_l37) + 8));
                                                    gm_l31 = t148;
                                                } else {
                                                    gm_ttiiv5vhiuvvr t149 = GM_LD(gm_ttiiv5vhiuvvr, (((uint8_t *)&gm_l37) + 8));
                                                    gm_l30 = t149;
                                                    double t150 = gm_l0;
                                                    gm_l31 = t150;
                                                }
                                                {
                                                    gm_b16_8 t151 = gm_l29;
                                                    gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
                                                    gm_b0_1 t153 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t152, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka73u23j5nf)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t154 = gm_l11;
                                                if (t154) {
                                                    double t155 = gm_l31;
                                                    double t156 = gm_l10;
                                                    uint8_t t157 = (t155 >= t156);
                                                    if (t157) {
                                                        double t158 = gm_l31;
                                                        double t159 = gm_l9;
                                                        uint8_t t160 = (t158 <= t159);
                                                        gm_l38 = t160;
                                                    } else {
                                                        gm_l38 = ((uint8_t)0);
                                                    }
                                                    uint8_t t161 = gm_l38;
                                                    gm_l32 = t161;
                                                } else {
                                                    double t162 = gm_l31;
                                                    double t163 = gm_l10;
                                                    uint8_t t164 = (t162 > t163);
                                                    if (t164) {
                                                        double t165 = gm_l31;
                                                        double t166 = gm_l9;
                                                        uint8_t t167 = (t165 < t166);
                                                        gm_l39 = t167;
                                                    } else {
                                                        gm_l39 = ((uint8_t)0);
                                                    }
                                                    uint8_t t168 = gm_l39;
                                                    gm_l32 = t168;
                                                }
                                                uint8_t t169 = gm_l32;
                                                if (t169) {
                                                    int64_t t170 = gm_l28;
                                                    void * t171 = (void *)((uint8_t *)&gm_l12);
                                                    uint64_t t172 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t173;
                                                    GM_ST(void *, (uint8_t *)&t173, (void *)(((uint8_t *)t171 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(t172));
                                                    gm_b16_8 t174 = gm_f_dec_395otau(t170, t173);
                                                    gm_l33 = t174;
                                                    gm_l35 = ((uint64_t)0ULL);
                                                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    gm_l34 = t175;
                                                    {
                                                        for (;;) {
                                                            uint64_t t176 = gm_l35;
                                                            uint64_t t177 = gm_l34;
                                                            uint8_t t178 = (t176 < t177);
                                                            if (!t178) {
                                                                goto gm_lb18;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint64_t t179 = gm_l35;
                                                                        gm_l36 = t179;
                                                                        void * t180 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                                                        uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                                                        uint64_t t182 = gm_l36;
                                                                        if ((uintptr_t)t182 >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)t182, t181, gm_srcfde9lsgge1ld, 280, 38);
                                                                        void * t183 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                        uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                        uint64_t t185 = gm_l36;
                                                                        uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)t183) + (uintptr_t)t185 * 1));
                                                                        GM_ST(uint8_t, (((uint8_t *)t180) + (uintptr_t)t182 * 1), t186);
                                                                        goto gm_lb21;
                                                                    }
gm_lb22:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 280, 17);
                                                                }
gm_lb21:;
                                                            }
gm_lb20:;
                                                            uint64_t t187 = gm_l35;
                                                            uint64_t r188; bool o189 = __builtin_add_overflow(t187, ((uint64_t)1ULL), &r188);
                                                            uint64_t t190 = r188;
                                                            gm_l35 = t190;
                                                        }
                                                    }
gm_lb18:;
                                                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    int32_t t192 = gm_l23;
                                                    uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                    if (!((uint64_t)(t193) <= 2147483647ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 281, 47);
                                                    int32_t t194 = (int32_t)t193;
                                                    int32_t r195; bool o196 = __builtin_add_overflow(t192, t194, &r195);
                                                    if (o196) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 281, 41);
                                                    int32_t t197 = r195;
                                                    int32_t r198; bool o199 = __builtin_sub_overflow(t197, ((int32_t)1LL), &r198);
                                                    if (o199) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 281, 41);
                                                    int32_t t200 = r198;
                                                    gm_t43v1gep754th t201;
                                                    GM_ST(uint32_t, (uint8_t *)&t201 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t201 + 0), t191);
                                                    GM_ST(int32_t, ((uint8_t *)&t201 + 8), t200);
                                                    F.ret = t201;
                                                    goto gm_fret;
                                                }
                                                goto gm_lb16;
                                            }
gm_lb17:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 271, 9);
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint64_t t202 = gm_l26;
                                    uint64_t r203; bool o204 = __builtin_add_overflow(t202, ((uint64_t)1ULL), &r203);
                                    uint64_t t205 = r203;
                                    gm_l26 = t205;
                                }
                            }
gm_lb13:;
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 263, 5);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t206 = gm_l14;
                uint64_t t207 = gm_l13;
                uint8_t t208 = ((t206 == t207));
                if (t208) {
                    gm_l15 = ((uint8_t)0);
                } else {
                    uint64_t t209 = gm_l14;
                    uint64_t r210; bool o211 = __builtin_add_overflow(t209, ((uint64_t)1ULL), &r210);
                    uint64_t t212 = r210;
                    gm_l14 = t212;
                }
            }
        }
gm_lb3:;
    }
    {
        gm_t43v1gep754th t213;
        GM_ST(uint32_t, (uint8_t *)&t213 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t213 + 0), ((uint64_t)0ULL));
        GM_ST(int32_t, ((uint8_t *)&t213 + 8), ((int32_t)0LL));
        F.ret = t213;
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
inline __attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_shortest_2l54as9(void *env, gm_node *cx, gm_node *inst, double a0, uint16_t a1, gm_b16_8 a2) {
    struct gm_fr_fmt_shortest_2l54as9 F;
    double gm_l0; /* x */
    uint16_t gm_l1; /* bits */
    gm_b16_8 gm_l2; /* dig */
    gm_b16_8 gm_l3; /* text */
    gm_t43v1gep754th gm_l4; /* r */
    GM_STACK_CHECK(&F, 312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        double t4 = gm_l0;
        gm_b16_8 t5 = gm_l2;
        gm_t43v1gep754th t6 = gm_f_fmt_shortest16_cln2heq((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t6;
        goto gm_fret;
    }
    uint16_t t7 = gm_l1;
    uint8_t t8 = ((t7 == ((uint16_t)32ULL)));
    if (t8) {
        double t9 = gm_l0;
        float t10 = (float)((double)t9);
        gm_tdqbns26udv5e t11;
        GM_ST(float, ((uint8_t *)&t11 + 0), t10);
        gm_b16_8 t12 = gm_f_format_odb8fco((void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t12;
    } else {
        double t13 = gm_l0;
        gm_tidu2er0d7h95 t14;
        GM_ST(double, ((uint8_t *)&t14 + 0), t13);
        gm_b16_8 t15 = gm_f_format_eucvbnh((void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t15;
    }
    gm_b16_8 t16 = gm_l3;
    gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
    gm_b16_8 t18 = gm_l2;
    gm_t43v1gep754th t19 = gm_f_fmt_split_exp_0kapfov(t17, t18);
    gm_l4 = t19;
    gm_b16_8 t20 = gm_l3;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_b0_1 t22 = gm_f_free_rkuh2rm((void *)NULL, cx, NULL, t21, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km7a24is5mf)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t43v1gep754th t23 = gm_l4;
    F.ret = t23;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t43v1gep754th gm_f_fmt_split_exp_0kapfov(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_split_exp_0kapfov F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* dig */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* neg */
    int32_t gm_l5; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    uint8_t gm_l7;
    int32_t gm_l8;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            void * t13 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t15 = gm_l3;
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t15 * 1));
            uint8_t t17 = (!(t16 == ((uint8_t)101ULL)));
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l3;
                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                uint8_t t22 = (!(t21 == ((uint8_t)46ULL)));
                if (t22) {
                    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t25 = gm_l2;
                    if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srcfde9lsgge1ld, 221, 13);
                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t28 = gm_l3;
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1));
                    GM_ST(uint8_t, (((uint8_t *)t23) + (uintptr_t)t25 * 1), t29);
                    uint64_t t30 = gm_l2;
                    uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                    if (o32) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 222, 13);
                    uint64_t t33 = r31;
                    gm_l2 = t33;
                }
                uint64_t t34 = gm_l3;
                uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
                if (o36) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 224, 9);
                uint64_t t37 = r35;
                gm_l3 = t37;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t38 = gm_l3;
    uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
    if (o40) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 226, 5);
    uint64_t t41 = r39;
    gm_l3 = t41;
    uint64_t t42 = gm_l3;
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t44 = (t42 < t43);
    if (t44) {
        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t47 = gm_l3;
        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)t47 * 1));
        uint8_t t49 = ((t48 == ((uint8_t)45ULL)));
        gm_l6 = t49;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t50 = gm_l6;
    gm_l4 = t50;
    {
        {
            uint64_t t51 = gm_l3;
            uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t53 = (t51 < t52);
            if (!t53) {
                goto gm_lb5;
            }
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t56 = gm_l3;
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)t56 * 1));
            uint8_t t58 = ((t57 == ((uint8_t)45ULL)));
            if (t58) {
                gm_l7 = ((uint8_t)1);
            } else {
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t61 = gm_l3;
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)t59) + (uintptr_t)t61 * 1));
                uint8_t t63 = ((t62 == ((uint8_t)43ULL)));
                gm_l7 = t63;
            }
            uint8_t t64 = gm_l7;
            if (!t64) {
                goto gm_lb5;
            }
            uint64_t t65 = gm_l3;
            uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
            if (o67) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 228, 62);
            uint64_t t68 = r66;
            gm_l3 = t68;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    gm_l5 = ((int32_t)0LL);
    {
        for (;;) {
            uint64_t t69 = gm_l3;
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t71 = (t69 < t70);
            if (!t71) {
                goto gm_lb6;
            }
            {
                int32_t t72 = gm_l5;
                int32_t r73; bool o74 = __builtin_mul_overflow(t72, ((int32_t)10LL), &r73);
                if (o74) gm_trap("integer overflow in `*`", gm_srcfde9lsgge1ld, 231, 13);
                int32_t t75 = r73;
                void * t76 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t78 = gm_l3;
                uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)t76) + (uintptr_t)t78 * 1));
                uint8_t r80; bool o81 = __builtin_sub_overflow(t79, ((uint8_t)48ULL), &r80);
                if (o81) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 231, 26);
                uint8_t t82 = r80;
                int32_t t83 = (int32_t)t82;
                int32_t r84; bool o85 = __builtin_add_overflow(t75, t83, &r84);
                if (o85) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 231, 13);
                int32_t t86 = r84;
                gm_l5 = t86;
                uint64_t t87 = gm_l3;
                uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                if (o89) gm_trap("integer overflow in `+`", gm_srcfde9lsgge1ld, 232, 9);
                uint64_t t90 = r88;
                gm_l3 = t90;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    uint64_t t91 = gm_l2;
    uint8_t t92 = gm_l4;
    if (t92) {
        int32_t t93 = gm_l5;
        int32_t r94; bool o95 = __builtin_sub_overflow(((int32_t)0LL), t93, &r94);
        if (o95) gm_trap("integer overflow in `-`", gm_srcfde9lsgge1ld, 234, 26);
        int32_t t96 = r94;
        gm_l8 = t96;
    } else {
        int32_t t97 = gm_l5;
        gm_l8 = t97;
    }
    int32_t t98 = gm_l8;
    gm_t43v1gep754th t99;
    GM_ST(uint32_t, (uint8_t *)&t99 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t99 + 0), t91);
    GM_ST(int32_t, ((uint8_t *)&t99 + 8), t98);
    F.ret = t99;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fmt_valid_utf8_9mug7al(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fmt_valid_utf8_9mug7al F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* k */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = ((uint64_t)1ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l1 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l2;
            uint64_t t9 = gm_l1;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l2;
                        gm_l3 = t11;
                        void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t14 = gm_l3;
                        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
                        uint8_t t16 = (uint8_t)(t15 & ((uint8_t)192ULL));
                        uint8_t t17 = (!(t16 == ((uint8_t)128ULL)));
                        if (t17) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 163, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l2;
            uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
            uint64_t t21 = r19;
            gm_l2 = t21;
        }
    }
gm_lb1:;
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t23, gm_srcfde9lsgge1ld, 166, 10);
    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_l4 = t24;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t26 = ((t25 == ((uint64_t)3ULL)));
    if (t26) {
        uint8_t t27 = gm_l4;
        uint8_t t28 = ((t27 == ((uint8_t)224ULL)));
        if (t28) {
            void * t29 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t30, gm_srcfde9lsgge1ld, 168, 31);
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t32 = (t31 >= ((uint8_t)160ULL));
            F.ret = t32;
            goto gm_fret;
        }
        uint8_t t33 = gm_l4;
        uint8_t t34 = ((t33 == ((uint8_t)237ULL)));
        if (t34) {
            void * t35 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t36, gm_srcfde9lsgge1ld, 169, 31);
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t38 = (t37 < ((uint8_t)160ULL));
            F.ret = t38;
            goto gm_fret;
        }
    }
    uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t40 = ((t39 == ((uint64_t)4ULL)));
    if (t40) {
        uint8_t t41 = gm_l4;
        uint8_t t42 = ((t41 == ((uint8_t)240ULL)));
        if (t42) {
            void * t43 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t44, gm_srcfde9lsgge1ld, 172, 31);
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t43) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t46 = (t45 >= ((uint8_t)144ULL));
            F.ret = t46;
            goto gm_fret;
        }
        uint8_t t47 = gm_l4;
        uint8_t t48 = ((t47 == ((uint8_t)244ULL)));
        if (t48) {
            void * t49 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t50, gm_srcfde9lsgge1ld, 173, 31);
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t49) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint8_t t52 = (t51 < ((uint8_t)144ULL));
            F.ret = t52;
            goto gm_fret;
        }
    }
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_format_spec_7aph60t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, void * a4) {
    struct gm_fr_format_spec_7aph60t F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    void * gm_l4; /* spec */
    uint8_t gm_l6; /* neg */
    uint8_t gm_l7; /* finite */
    uint8_t gm_l8; /* number */
    unsigned __int128 gm_l9; /* v */
    gm_ttovhfee8mf28 gm_l10; /* info */
    unsigned __int128 gm_l11; /* mag */
    gm_b16_8 gm_l13; /* s */
    uint16_t gm_l14; /* bits */
    double gm_l15; /* x */
    double gm_l16; /* a */
    GM_STACK_CHECK(&F, 1762u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t53at80pfdus3 gm_l18;
    gm_tg5lql6itufk7 gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_tl572d7579hns gm_l22;
    gm_b16_8 gm_l23;
    {
        {
            gm_trqfvmjtt4sij t29;
            gm_f_list_uvfu1k1((void *)&t29, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l5 = t29;
            gm_l6 = ((uint8_t)0);
            gm_l7 = ((uint8_t)1);
            gm_l8 = ((uint8_t)1);
            void * t30 = gm_l0;
            gm_t88rcucg1b7uk t31 = gm_l2;
            gm_f_kind_htv6093((void *)&gm_l18, t30, GM_CONV(gm_csguankko4lmhd, t31));
            {
                {
                    {
                        {
                            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                            if (!t33) {
                                goto gm_lb5;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)1ULL));
                            if (!t35) {
                                goto gm_lb6;
                            }
                            goto gm_lb4;
                        }
gm_lb6:;
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
                            if (!t37) {
                                goto gm_lb7;
                            }
                            goto gm_lb4;
                        }
gm_lb7:;
                        goto gm_lb3;
                    }
gm_lb4:;
                    void * t38 = gm_l0;
                    gm_t88rcucg1b7uk t39 = gm_l2;
                    gm_b16_8 t40 = gm_l3;
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
                    unsigned __int128 t42 = gm_f_get_int_pg7p4gc(t38, GM_CONV(gm_csguankko4lmhd, t39), t41);
                    gm_l9 = t42;
                    void * t43 = gm_l0;
                    gm_t88rcucg1b7uk t44 = gm_l2;
                    gm_tg5lql6itufk7 t45 = gm_f_int_info_ulcevdv(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    gm_l19 = t45;
                    uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                    if (t46) {
                        gm_ttovhfee8mf28 t47 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l19));
                        gm_l10 = t47;
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                        ((uint8_t *)&F.ret)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld28_1;
                    }
                    uint8_t t48 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                    if (t48) {
                        unsigned __int128 t49 = gm_l9;
                        __int128 t50;
                        memset(&t50, 0, sizeof t50); memcpy(&t50, ((uint8_t *)&t49), sizeof t50 < 16 ? sizeof t50 : 16);
                        uint8_t t51 = (t50 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                        gm_l20 = t51;
                    } else {
                        gm_l20 = ((uint8_t)0);
                    }
                    uint8_t t52 = gm_l20;
                    gm_l6 = t52;
                    uint8_t t53 = gm_l6;
                    if (t53) {
                        unsigned __int128 t54 = gm_l9;
                        unsigned __int128 r55; bool o56 = __builtin_sub_overflow(((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)), t54, &r55);
                        unsigned __int128 t57 = r55;
                        gm_l11 = t57;
                    } else {
                        unsigned __int128 t58 = gm_l9;
                        gm_l11 = t58;
                    }
                    gm_tfbi275tn5ccf t59;
                    for (size_t i60 = 0; i60 < 131; i60++) GM_ST(uint8_t, (uint8_t *)&t59 + i60 * 1, ((uint8_t)0ULL));
                    F.l12 = t59;
                    void * t61 = gm_l4;
                    {
                        {
                            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t61) + 20) + 0));
                            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)1ULL));
                            if (!t63) {
                                goto gm_lb9;
                            }
                            unsigned __int128 t64 = gm_l11;
                            void * t65 = (void *)((uint8_t *)&F.l12);
                            uint64_t t66 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t67;
                            GM_ST(void *, (uint8_t *)&t67, (void *)(((uint8_t *)t65 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(t66));
                            gm_b16_8 t68 = gm_f_radix_with_qaamfpk(t64, ((uint32_t)16ULL), ((uint8_t)0), ((uint8_t)0), t67);
                            gm_l13 = t68;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t61) + 20) + 0));
                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)2ULL));
                            if (!t70) {
                                goto gm_lb10;
                            }
                            unsigned __int128 t71 = gm_l11;
                            void * t72 = (void *)((uint8_t *)&F.l12);
                            uint64_t t73 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t74;
                            GM_ST(void *, (uint8_t *)&t74, (void *)(((uint8_t *)t72 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(t73));
                            gm_b16_8 t75 = gm_f_radix_with_qaamfpk(t71, ((uint32_t)16ULL), ((uint8_t)1), ((uint8_t)0), t74);
                            gm_l13 = t75;
                            goto gm_lb8;
                        }
gm_lb10:;
                        {
                            uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t61) + 20) + 0));
                            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)3ULL));
                            if (!t77) {
                                goto gm_lb11;
                            }
                            unsigned __int128 t78 = gm_l11;
                            void * t79 = (void *)((uint8_t *)&F.l12);
                            uint64_t t80 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t81;
                            GM_ST(void *, (uint8_t *)&t81, (void *)(((uint8_t *)t79 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(t80));
                            gm_b16_8 t82 = gm_f_radix_with_qaamfpk(t78, ((uint32_t)8ULL), ((uint8_t)0), ((uint8_t)0), t81);
                            gm_l13 = t82;
                            goto gm_lb8;
                        }
gm_lb11:;
                        {
                            uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)t61) + 20) + 0));
                            uint8_t t84 = (uint8_t)(t83 == ((uint8_t)4ULL));
                            if (!t84) {
                                goto gm_lb12;
                            }
                            unsigned __int128 t85 = gm_l11;
                            void * t86 = (void *)((uint8_t *)&F.l12);
                            uint64_t t87 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t88;
                            GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t86 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
                            gm_b16_8 t89 = gm_f_radix_with_qaamfpk(t85, ((uint32_t)2ULL), ((uint8_t)0), ((uint8_t)0), t88);
                            gm_l13 = t89;
                            goto gm_lb8;
                        }
gm_lb12:;
                        {
                            unsigned __int128 t90 = gm_l11;
                            void * t91 = (void *)((uint8_t *)&F.l12);
                            uint64_t t92 = ((uintptr_t)((uint64_t)131ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t93;
                            GM_ST(void *, (uint8_t *)&t93, (void *)(((uint8_t *)t91 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(t92));
                            gm_b16_8 t94 = gm_f_radix_with_qaamfpk(t90, ((uint32_t)10ULL), ((uint8_t)0), ((uint8_t)0), t93);
                            gm_l13 = t94;
                            goto gm_lb8;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 353, 18);
                    }
gm_lb8:;
                    void * t95 = (void *)((uint8_t *)&F.l5);
                    gm_b16_8 t96 = gm_l13;
                    gm_b0_1 t97 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t95, t96);
                    if (gm_unw.kind) {
                        goto gm_ld28_1;
                    }
                    goto gm_lb2;
                }
gm_lb3:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)3ULL));
                    if (!t99) {
                        goto gm_lb14;
                    }
                    uint16_t t100 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    gm_l14 = t100;
                    void * t101 = gm_l0;
                    uint16_t t102 = gm_l14;
                    gm_b16_8 t103 = gm_l3;
                    gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
                    double t105 = gm_f_fmt_float_bits_9d6f5r5(t101, t102, t104);
                    gm_l15 = t105;
                    double t106 = gm_l15;
                    uint8_t t107 = (uint8_t)__builtin_isfinite(t106);
                    gm_l7 = t107;
                    double t108 = gm_l15;
                    uint8_t t109 = (uint8_t)(__builtin_signbit(t108) != 0);
                    if (t109) {
                        double t110 = gm_l15;
                        uint8_t t111 = (uint8_t)__builtin_isnan(t110);
                        uint8_t t112 = (uint8_t)!t111;
                        gm_l21 = t112;
                    } else {
                        gm_l21 = ((uint8_t)0);
                    }
                    uint8_t t113 = gm_l21;
                    gm_l6 = t113;
                    double t114 = gm_l15;
                    double t115 = (t114 < 0 || ((t114) == 0 && __builtin_signbit(t114))) ? -t114 : t114;
                    gm_l16 = t115;
                    double t116 = gm_l15;
                    uint8_t t117 = (uint8_t)__builtin_isnan(t116);
                    if (t117) {
                        void * t118 = (void *)((uint8_t *)&F.l5);
                        gm_b16_8 t119;
                        GM_ST(void *, (uint8_t *)&t119, (void *)(gm_sfa86erpod86s));
                        GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(3));
                        gm_b0_1 t120 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_ld28_1;
                        }
                    } else {
                        uint8_t t121 = gm_l7;
                        uint8_t t122 = (uint8_t)!t121;
                        if (t122) {
                            void * t123 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t124;
                            GM_ST(void *, (uint8_t *)&t124, (void *)(gm_sns75reqq32d2));
                            GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(3));
                            gm_b0_1 t125 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t123, t124);
                            if (gm_unw.kind) {
                                goto gm_ld28_1;
                            }
                        } else {
                            void * t126 = (void *)((uint8_t *)&F.l5);
                            double t127 = gm_l16;
                            uint16_t t128 = gm_l14;
                            void * t129 = gm_l4;
                            gm_b0_1 t130 = gm_f_fmt_float_spec_glt99ob((void *)NULL, cx, NULL, t126, t127, t128, t129);
                            if (gm_unw.kind) {
                                goto gm_ld28_1;
                            }
                        }
                    }
                    goto gm_lb2;
                }
gm_lb14:;
                {
                    gm_l8 = ((uint8_t)0);
                    {
                        void * t131 = gm_l0;
                        void * t132 = (void *)((uint8_t *)&F.l5);
                        gm_t88rcucg1b7uk t133 = gm_l2;
                        gm_b16_8 t134 = gm_l3;
                        void * t135 = gm_l4;
                        gm_t9qkh0rsooc8d t136 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t135) + 20));
                        uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)&t136) + 0));
                        uint8_t t138 = (uint8_t)(!(t137 == ((uint8_t)6ULL)));
                        gm_t9qkh0rsooc8d t139;
                        GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)6ULL));
                        gm_f_format_value_vmle7qr((void *)&gm_l22, (void *)NULL, cx, NULL, t131, t132, t133, t134, t138);
                        if (gm_unw.kind) {
                            goto gm_ld28_1;
                        }
                    }
                    uint8_t t140 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                    if (t140) {
                    } else {
                        gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t141);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld28_1;
                    }
                    void * t142 = gm_l1;
                    gm_b16_8 t143;
                    GM_ST(void *, (uint8_t *)&t143, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(0));
                    gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                    gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
                    void * t146 = gm_l4;
                    uint32_t t147 = GM_LD(uint32_t, (((uint8_t *)t146) + 8));
                    void * t148 = gm_l4;
                    uint8_t t149 = GM_LD(uint8_t, ((uint8_t *)t148));
                    void * t150 = gm_l4;
                    gm_t9qkh0rsooc8d t151 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t150) + 1));
                    void * t152 = gm_l4;
                    uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)t152) + 4));
                    gm_b0_1 t154 = gm_f_fmt_pad_ev4lnnu((void *)NULL, cx, NULL, t142, t143, t145, t147, t149, t151, t153, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_ld28_1;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                        ((uint8_t *)&F.ret)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld28_1;
                    }
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 346, 5);
            }
gm_lb2:;
        }
        {
            gm_trqfvmjtt4sij t155;
            gm_f_list_uvfu1k1((void *)&t155, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld28_1;
            }
            F.l17 = t155;
            uint8_t t156 = gm_l6;
            if (t156) {
                void * t157 = (void *)((uint8_t *)&F.l17);
                gm_b0_1 t158 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t157, ((uint8_t)45ULL));
                if (gm_unw.kind) {
                    goto gm_ld28_2;
                }
            } else {
                {
                    {
                        void * t159 = gm_l4;
                        uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)t159) + 2));
                        if (!t160) {
                            goto gm_lb17;
                        }
                        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
                        gm_b16_8 t163;
                        GM_ST(void *, (uint8_t *)&t163, (void *)(gm_sfa86erpod86s));
                        GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(3));
                        uint8_t t164 = (gm_eq0iqiubfm7e(((uint8_t *)&t162), ((uint8_t *)&t163)));
                        uint8_t t165 = (uint8_t)!t164;
                        if (!t165) {
                            goto gm_lb17;
                        }
                        void * t166 = (void *)((uint8_t *)&F.l17);
                        gm_b0_1 t167 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t166, ((uint8_t)43ULL));
                        if (gm_unw.kind) {
                            goto gm_ld28_2;
                        }
                        goto gm_lb16;
                    }
gm_lb17:;
                }
gm_lb16:;
            }
            void * t168 = gm_l4;
            uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)t168) + 3));
            if (t169) {
                void * t170 = (void *)((uint8_t *)&F.l17);
                void * t171 = gm_l4;
                {
                    {
                        {
                            {
                                uint8_t t172 = GM_LD(uint8_t, ((((uint8_t *)t171) + 20) + 0));
                                uint8_t t173 = (uint8_t)(t172 == ((uint8_t)1ULL));
                                if (!t173) {
                                    goto gm_lb21;
                                }
                                goto gm_lb20;
                            }
gm_lb21:;
                            {
                                uint8_t t174 = GM_LD(uint8_t, ((((uint8_t *)t171) + 20) + 0));
                                uint8_t t175 = (uint8_t)(t174 == ((uint8_t)2ULL));
                                if (!t175) {
                                    goto gm_lb22;
                                }
                                goto gm_lb20;
                            }
gm_lb22:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_b16_8 t176;
                        GM_ST(void *, (uint8_t *)&t176, (void *)(gm_sdk5n6a42f7nl));
                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(2));
                        gm_l23 = t176;
                        goto gm_lb18;
                    }
gm_lb19:;
                    {
                        uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t171) + 20) + 0));
                        uint8_t t178 = (uint8_t)(t177 == ((uint8_t)3ULL));
                        if (!t178) {
                            goto gm_lb23;
                        }
                        gm_b16_8 t179;
                        GM_ST(void *, (uint8_t *)&t179, (void *)(gm_so4mj8r7k5aek));
                        GM_ST(uintptr_t, (uint8_t *)&t179 + 8, (uintptr_t)(2));
                        gm_l23 = t179;
                        goto gm_lb18;
                    }
gm_lb23:;
                    {
                        gm_b16_8 t180;
                        GM_ST(void *, (uint8_t *)&t180, (void *)(gm_s7cvig9qav6l5));
                        GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(2));
                        gm_l23 = t180;
                        goto gm_lb18;
                    }
gm_lb24:;
                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 390, 21);
                }
gm_lb18:;
                gm_b16_8 t181 = gm_l23;
                gm_b0_1 t182 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t170, t181);
                if (gm_unw.kind) {
                    goto gm_ld28_2;
                }
            }
            {
                {
                    void * t183 = gm_l4;
                    uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t183) + 4));
                    if (!t184) {
                        goto gm_lb26;
                    }
                    uint8_t t185 = gm_l7;
                    uint8_t t186 = (uint8_t)!t185;
                    if (!t186) {
                        goto gm_lb26;
                    }
                    void * t187 = gm_l1;
                    gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                    gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
                    gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                    gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                    void * t192 = gm_l4;
                    uint32_t t193 = GM_LD(uint32_t, (((uint8_t *)t192) + 8));
                    void * t194 = gm_l4;
                    uint8_t t195 = GM_LD(uint8_t, ((uint8_t *)t194));
                    uint8_t t196 = gm_l8;
                    gm_t9qkh0rsooc8d t197;
                    GM_ST(uint8_t, ((uint8_t *)&t197 + 0), ((uint8_t)2ULL));
                    gm_b0_1 t198 = gm_f_fmt_pad_ev4lnnu((void *)NULL, cx, NULL, t187, t189, t191, t193, t195, t197, ((uint8_t)0), t196);
                    if (gm_unw.kind) {
                        goto gm_ld28_2;
                    }
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld28_2;
                }
gm_lb26:;
                void * t199 = gm_l1;
                gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&t202));
                void * t204 = gm_l4;
                uint32_t t205 = GM_LD(uint32_t, (((uint8_t *)t204) + 8));
                void * t206 = gm_l4;
                uint8_t t207 = GM_LD(uint8_t, ((uint8_t *)t206));
                void * t208 = gm_l4;
                gm_t9qkh0rsooc8d t209 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t208) + 1));
                void * t210 = gm_l4;
                uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)t210) + 4));
                uint8_t t212 = gm_l8;
                gm_b0_1 t213 = gm_f_fmt_pad_ev4lnnu((void *)NULL, cx, NULL, t199, t201, t203, t205, t207, t209, t211, t212);
                if (gm_unw.kind) {
                    goto gm_ld28_2;
                }
                GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&F.ret + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&F.ret + 16, 0);
                ((uint8_t *)&F.ret)[0] = 0;
                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                goto gm_ld28_2;
            }
gm_lb25:;
        }
    }
    {
        void * t214 = (void *)((uint8_t *)&F.l17);
        gm_f_deinit_r70pji5(t214);
    }
    {
        void * t215 = (void *)((uint8_t *)&F.l5);
        gm_f_deinit_r70pji5(t215);
    }
    goto gm_ls216;
gm_ld28_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t217 = (void *)((uint8_t *)&F.l17);
        gm_f_deinit_r70pji5(t217);
        gm_unw = gm_saved;
    }
gm_ld28_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t218 = (void *)((uint8_t *)&F.l5);
        gm_f_deinit_r70pji5(t218);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls216:;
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
__attribute__((aligned(4))) void gm_f_format_value_vmle7qr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint8_t a4) {
    struct gm_fr_format_value_vmle7qr F;
    void * gm_l0; /* m */
    void * gm_l1; /* out */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    uint8_t gm_l4; /* top */
    uint16_t gm_l5; /* bits */
    gm_t88rcucg1b7uk gm_l6; /* elem */
    gm_t2lqu8jsj511d gm_l7; /* sp */
    uint64_t gm_l8; /* esz */
    uint64_t gm_l9; /* total */
    gm_b16_8 gm_l10; /* data */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_b16_8 gm_l14; /* elems */
    gm_b16_8 gm_l15; /* names */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    gm_t88rcucg1b7uk gm_l19; /* et */
    gm_t88rcucg1b7uk gm_l20; /* inner */
    gm_t88rcucg1b7uk gm_l21; /* err */
    gm_t88rcucg1b7uk gm_l22; /* ok */
    gm_b16_8 gm_l23; /* payload */
    GM_STACK_CHECK(&F, 2378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t53at80pfdus3 gm_l24;
    gm_b16_8 gm_l25;
    gm_tf5srh4mp4b3i gm_l26;
    gm_b16_8 gm_l27;
    gm_t934k1j7u70ct gm_l28;
    gm_tl572d7579hns gm_l29;
    gm_tl572d7579hns gm_l30;
    gm_tlcm4lvu3g1a8 gm_l31;
    gm_tl572d7579hns gm_l32;
    gm_tl572d7579hns gm_l33;
    gm_tl572d7579hns gm_l34;
    gm_tl572d7579hns gm_l35;
    gm_tl572d7579hns gm_l36;
    {
        void * t30 = gm_l0;
        gm_t88rcucg1b7uk t31 = gm_l2;
        gm_f_kind_htv6093((void *)&gm_l24, t30, GM_CONV(gm_csguankko4lmhd, t31));
        {
            {
                {
                    {
                        {
                            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                            if (!t33) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)1ULL));
                            if (!t35) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
                            if (!t37) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t38 = gm_l0;
                    void * t39 = gm_l1;
                    gm_t88rcucg1b7uk t40 = gm_l2;
                    gm_b16_8 t41 = gm_l3;
                    gm_b0_1 t42 = gm_f_fmt_int_svhqra7((void *)NULL, cx, NULL, t38, t39, t40, t41);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb2:;
                {
                    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)3ULL));
                    if (!t44) {
                        goto gm_lb7;
                    }
                    uint16_t t45 = GM_LD(uint16_t, (((uint8_t *)&gm_l24) + 8));
                    gm_l5 = t45;
                    void * t46 = gm_l1;
                    void * t47 = gm_l0;
                    uint16_t t48 = gm_l5;
                    gm_b16_8 t49 = gm_l3;
                    gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
                    double t51 = gm_f_fmt_float_bits_9d6f5r5(t47, t48, t50);
                    uint16_t t52 = gm_l5;
                    gm_b0_1 t53 = gm_f_fmt_float_1ivmudg((void *)NULL, cx, NULL, t46, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb7:;
                {
                    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)4ULL));
                    if (!t55) {
                        goto gm_lb8;
                    }
                    void * t56 = gm_l1;
                    void * t57 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t58, gm_srcfde9lsgge1ld, 12, 32);
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t57) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t60 = (!(t59 == ((uint8_t)0ULL)));
                    if (t60) {
                        gm_b16_8 t61;
                        GM_ST(void *, (uint8_t *)&t61, (void *)(gm_sehko5bb96s6p));
                        GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(4));
                        gm_l25 = t61;
                    } else {
                        gm_b16_8 t62;
                        GM_ST(void *, (uint8_t *)&t62, (void *)(gm_sogehh8t1m7tn));
                        GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(5));
                        gm_l25 = t62;
                    }
                    gm_b16_8 t63 = gm_l25;
                    gm_b0_1 t64 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t56, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb8:;
                {
                    {
                        {
                            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)8ULL));
                            if (!t66) {
                                goto gm_lb11;
                            }
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)9ULL));
                            if (!t68) {
                                goto gm_lb12;
                            }
                            goto gm_lb10;
                        }
gm_lb12:;
                        {
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)7ULL));
                            if (!t70) {
                                goto gm_lb13;
                            }
                            goto gm_lb10;
                        }
gm_lb13:;
                        {
                            uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)16ULL));
                            if (!t72) {
                                goto gm_lb14;
                            }
                            goto gm_lb10;
                        }
gm_lb14:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    void * t73 = gm_l1;
                    void * t74 = gm_l0;
                    gm_b16_8 t75 = gm_l3;
                    gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                    uint64_t t77 = gm_f_ptr_of_b77b4c9(t74, t76);
                    gm_t4ce0jd3tdro4 t78;
                    GM_ST(uint64_t, ((uint8_t *)&t78 + 0), t77);
                    gm_b0_1 t79 = gm_f_write_kvqtui9((void *)NULL, cx, NULL, t73, t78);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb9:;
            }
            {
                {
                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)10ULL));
                    if (!t81) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l24) + 8) + 4));
                    gm_l6 = t82;
                    void * t83 = gm_l0;
                    gm_b16_8 t84 = gm_l3;
                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                    gm_t2lqu8jsj511d t86 = gm_f_slice_parts_1se5hu4(t83, t85);
                    gm_l7 = t86;
                    void * t87 = gm_l0;
                    gm_t88rcucg1b7uk t88 = gm_l6;
                    uint64_t t89 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t87, t88);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t89;
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t91 = gm_l8;
                    uint64_t r92; bool o93 = __builtin_mul_overflow(t90, t91, &r92);
                    gm_tf5srh4mp4b3i t94;
                    if (o93) {
                    gm_tf5srh4mp4b3i t95;
                    memset(&t95, 0, sizeof t95);
                        t94 = t95;
                    } else {
                    uint64_t t96 = r92;
                    gm_tf5srh4mp4b3i t97;
                    GM_ST(uint8_t, (uint8_t *)&t97 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t97 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t97 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t97), t96);
                    ((uint8_t *)&t97)[8] = 1;
                        t94 = t97;
                    }
                    gm_l26 = t94;
                    uint8_t t98 = (uint8_t)((((uint8_t *)&gm_l26))[8] != 0);
                    if (t98) {
                        uint64_t t99 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                        gm_l9 = t99;
                    } else {
                        gm_b16_8 t100;
                        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sqp26euqk4rkd));
                        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(15));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t100);
                        goto gm_fdone;
                    }
                    gm_b16_8 t101 = gm_f_empty_slice_ijtp9lo();
                    gm_l10 = t101;
                    uint64_t t102 = gm_l9;
                    uint8_t t103 = (t102 > ((uint64_t)0ULL));
                    if (t103) {
                        void * t104 = gm_l0;
                        void * t105 = (void *)(((uint8_t *)t104) + 184);
                        uint64_t t106 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        uint64_t t107 = gm_l9;
                        gm_f_read_u6r4vns((void *)&gm_l28, t105, t106, t107, ((uint64_t)1ULL));
                        uint8_t t108 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                        if (t108) {
                            gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
                            gm_l27 = t109;
                        } else {
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l28) + 8), 40);
                            }
                            {
                                gm_b16_8 t110 = gm_f_mem_message_e0go901((void *)NULL, cx, NULL, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l11)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t110);
                                goto gm_fdone;
                            }
                        }
                        gm_b16_8 t111 = gm_l27;
                        gm_l10 = t111;
                    }
                    {
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l6;
                        gm_t53at80pfdus3 t114;
                        gm_f_kind_htv6093((void *)&t114, t112, GM_CONV(gm_csguankko4lmhd, t113));
                        gm_tjcj4j2gbh6c8 t115;
                        GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)0));
                        GM_ST(uint16_t, ((uint8_t *)&t115 + 2), ((uint16_t)8ULL));
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&t114) + 0));
                        uint8_t t117 = (uint8_t)(t116 == ((uint8_t)0ULL));
                        if (t117) {
                            gm_tjcj4j2gbh6c8 t118 = GM_LD(gm_tjcj4j2gbh6c8, (((uint8_t *)&t114) + 8));
                            t117 = (uint8_t)gm_eqo3v9599nus(((uint8_t *)&t118), ((uint8_t *)&t115));
                        }
                        uint8_t t119 = (uint8_t)(t117);
                        gm_t53at80pfdus3 t120;
                        memset(&t120, 0, sizeof t120);
                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t120 + 8), t115);
                        if (t119) {
                            uint8_t t121 = gm_l4;
                            if (t121) {
                                void * t122 = gm_l1;
                                gm_b16_8 t123 = gm_l10;
                                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                                gm_b0_1 t125 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t122, t124);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            } else {
                                void * t126 = gm_l1;
                                gm_b16_8 t127 = gm_l10;
                                gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                                gm_b0_1 t129 = gm_f_fmt_quote_f7sotri((void *)NULL, cx, NULL, t126, t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        } else {
                            {
                                void * t130 = gm_l0;
                                void * t131 = gm_l1;
                                gm_t88rcucg1b7uk t132 = gm_l6;
                                uint64_t t133 = gm_l8;
                                uint64_t t134 = gm_f_us_cuv01fp(t133);
                                gm_b16_8 t135 = gm_l10;
                                uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t137 = gm_f_us_cuv01fp(t136);
                                gm_f_fmt_seq_c3i8abi((void *)&gm_l29, (void *)NULL, cx, NULL, t130, t131, t132, t134, t135, t137);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t138 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                            if (t138) {
                            } else {
                                gm_b16_8 t139 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t139);
                                goto gm_fdone;
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                        }
                    }
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t141 = (uint8_t)(t140 == ((uint8_t)11ULL));
                    if (!t141) {
                        goto gm_lb16;
                    }
                    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                    gm_l12 = t142;
                    gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l24) + 8) + 8));
                    gm_l13 = t143;
                    {
                        void * t144 = gm_l0;
                        void * t145 = gm_l1;
                        gm_t88rcucg1b7uk t146 = gm_l13;
                        void * t147 = gm_l0;
                        gm_t88rcucg1b7uk t148 = gm_l13;
                        uint64_t t149 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t147, t148);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t150 = gm_f_us_cuv01fp(t149);
                        gm_b16_8 t151 = gm_l3;
                        uint64_t t152 = gm_l12;
                        uint64_t t153 = gm_f_us_cuv01fp(t152);
                        gm_f_fmt_seq_c3i8abi((void *)&gm_l30, (void *)NULL, cx, NULL, t144, t145, t146, t150, t151, t153);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                    if (t154) {
                    } else {
                        gm_b16_8 t155 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t155);
                        goto gm_fdone;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
gm_lb16:;
                {
                    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t157 = (uint8_t)(t156 == ((uint8_t)12ULL));
                    if (!t157) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 8));
                    gm_l14 = t158;
                    gm_b16_8 t159 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l24) + 8) + 16));
                    gm_l15 = t159;
                    void * t160 = gm_l1;
                    gm_b0_1 t161 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t160, ((uint8_t)40ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t162 = gm_l14;
                    gm_l16 = t162;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t163 = gm_l17;
                            uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t165 = (t163 < t164);
                            if (!t165) {
                                goto gm_lb18;
                            }
                            {
                                uint64_t t166 = gm_l17;
                                void * t167 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                uint64_t t169 = gm_l17;
                                gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t167) + (uintptr_t)t169 * 4));
                                gm_tlcm4lvu3g1a8 t171;
                                GM_ST(uint32_t, (uint8_t *)&t171 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t171 + 0), t166);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t171 + 8), t170);
                                gm_l31 = t171;
                                {
                                    {
                                        uint64_t t172 = GM_LD(uint64_t, ((uint8_t *)&gm_l31));
                                        gm_l18 = t172;
                                        gm_t88rcucg1b7uk t173 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l31) + 8));
                                        gm_l19 = t173;
                                        uint64_t t174 = gm_l18;
                                        uint8_t t175 = (t174 > ((uint64_t)0ULL));
                                        if (t175) {
                                            void * t176 = gm_l1;
                                            gm_b16_8 t177;
                                            GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sg5gdnrith2i6));
                                            GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(2));
                                            gm_b0_1 t178 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t176, t177);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t180 = (t179 > ((uint64_t)0ULL));
                                        if (t180) {
                                            void * t181 = gm_l1;
                                            void * t182 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t184 = gm_l18;
                                            if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srcfde9lsgge1ld, 32, 32);
                                            gm_b16_8 t185 = GM_LD(gm_b16_8, (((uint8_t *)t182) + (uintptr_t)t184 * 16));
                                            gm_b0_1 t186 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t181, t185);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t187 = gm_l1;
                                            gm_b16_8 t188;
                                            GM_ST(void *, (uint8_t *)&t188, (void *)(gm_slgmqgkioa4u6));
                                            GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(2));
                                            gm_b0_1 t189 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t187, t188);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t190 = gm_l0;
                                        void * t191 = gm_l1;
                                        gm_t88rcucg1b7uk t192 = gm_l19;
                                        void * t193 = gm_l0;
                                        gm_t88rcucg1b7uk t194 = gm_l2;
                                        gm_b16_8 t195 = gm_l3;
                                        uint64_t t196 = gm_l18;
                                        if (!((uint64_t)(t196) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcfde9lsgge1ld, 35, 66);
                                        uint32_t t197 = (uint32_t)t196;
                                        gm_b16_8 t198 = gm_f_field_bytes_bhivr4s((void *)NULL, cx, NULL, t193, t194, t195, t197);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_f_format_value_vmle7qr((void *)&gm_l32, (void *)NULL, cx, NULL, t190, t191, t192, t198, ((uint8_t)0));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t199 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                                        if (t199) {
                                        } else {
                                            gm_b16_8 t200 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t200);
                                            goto gm_fdone;
                                        }
                                        goto gm_lb21;
                                    }
gm_lb22:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 29, 13);
                                }
gm_lb21:;
                            }
gm_lb20:;
                            uint64_t t201 = gm_l17;
                            uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                            uint64_t t204 = r202;
                            gm_l17 = t204;
                        }
                    }
gm_lb18:;
                    {
                        {
                            uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint8_t t206 = ((t205 == ((uint64_t)1ULL)));
                            if (!t206) {
                                goto gm_lb24;
                            }
                            uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t208 = ((t207 == ((uint64_t)0ULL)));
                            if (!t208) {
                                goto gm_lb24;
                            }
                            void * t209 = gm_l1;
                            gm_b0_1 t210 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t209, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                    }
gm_lb23:;
                    void * t211 = gm_l1;
                    gm_b0_1 t212 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t211, ((uint8_t)41ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t213 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t214 = (uint8_t)(t213 == ((uint8_t)13ULL));
                    if (!t214) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l24) + 8));
                    gm_l20 = t215;
                    void * t216 = gm_l0;
                    gm_t88rcucg1b7uk t217 = gm_l2;
                    gm_b16_8 t218 = gm_l3;
                    gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                    uint8_t t220 = gm_f_opt_present_lb4i2ip((void *)NULL, cx, NULL, t216, t217, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t220) {
                        {
                            void * t221 = gm_l0;
                            void * t222 = gm_l1;
                            gm_t88rcucg1b7uk t223 = gm_l20;
                            void * t224 = gm_l0;
                            gm_t88rcucg1b7uk t225 = gm_l2;
                            gm_b16_8 t226 = gm_l3;
                            gm_b16_8 t227 = gm_f_opt_payload_1pbnobb((void *)NULL, cx, NULL, t224, t225, t226);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_format_value_vmle7qr((void *)&gm_l33, (void *)NULL, cx, NULL, t221, t222, t223, t227, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t228 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                        if (t228) {
                        } else {
                            gm_b16_8 t229 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t229);
                            goto gm_fdone;
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                    } else {
                        void * t230 = gm_l1;
                        gm_b16_8 t231;
                        GM_ST(void *, (uint8_t *)&t231, (void *)(gm_squedv51820an));
                        GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(4));
                        gm_b0_1 t232 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t230, t231);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
gm_lb25:;
                {
                    uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)14ULL));
                    if (!t234) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t235 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l24) + 8));
                    gm_l21 = t235;
                    gm_t88rcucg1b7uk t236 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l24) + 8) + 4));
                    gm_l22 = t236;
                    void * t237 = gm_l0;
                    gm_t88rcucg1b7uk t238 = gm_l2;
                    gm_b16_8 t239 = gm_l3;
                    gm_b16_8 t240 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t237, t238, t239);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t240;
                    void * t241 = gm_l0;
                    gm_t88rcucg1b7uk t242 = gm_l2;
                    gm_b16_8 t243 = gm_l3;
                    gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&t243));
                    uint8_t t245 = gm_f_res_is_err_8jbgndp((void *)NULL, cx, NULL, t241, t242, t244);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t245) {
                        void * t246 = gm_l1;
                        gm_b0_1 t247 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t246, ((uint8_t)33ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            void * t248 = gm_l0;
                            void * t249 = gm_l1;
                            gm_t88rcucg1b7uk t250 = gm_l21;
                            gm_b16_8 t251 = gm_l23;
                            gm_f_format_value_vmle7qr((void *)&gm_l34, (void *)NULL, cx, NULL, t248, t249, t250, t251, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t252 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                        if (t252) {
                        } else {
                            gm_b16_8 t253 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t253);
                            goto gm_fdone;
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                    } else {
                        {
                            void * t254 = gm_l0;
                            void * t255 = gm_l1;
                            gm_t88rcucg1b7uk t256 = gm_l22;
                            gm_b16_8 t257 = gm_l23;
                            gm_f_format_value_vmle7qr((void *)&gm_l35, (void *)NULL, cx, NULL, t254, t255, t256, t257, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t258 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                        if (t258) {
                        } else {
                            gm_b16_8 t259 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l35) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t259);
                            goto gm_fdone;
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                    }
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t260 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                    uint8_t t261 = (uint8_t)(t260 == ((uint8_t)17ULL));
                    if (!t261) {
                        goto gm_lb27;
                    }
                    {
                        void * t262 = gm_l0;
                        void * t263 = gm_l1;
                        gm_t88rcucg1b7uk t264 = gm_l2;
                        gm_b16_8 t265 = gm_l3;
                        gm_f_fmt_adt_p6448k2((void *)&gm_l36, (void *)NULL, cx, NULL, t262, t263, t264, t265);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t266 = (uint8_t)!((((uint8_t *)&gm_l36))[0] != 0);
                    if (t266) {
                    } else {
                        gm_b16_8 t267 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l36) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t267);
                        goto gm_fdone;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
gm_lb27:;
                {
                    void * t268 = gm_l1;
                    void * t269 = gm_l0;
                    void * t270 = GM_LD(void *, (((uint8_t *)t269) + 8));
                    gm_t88rcucg1b7uk t271 = gm_l2;
                    gm_b16_8 t272 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t270, t271);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t273;
                    GM_ST(gm_b16_8, ((uint8_t *)&t273 + 0), t272);
                    gm_b0_1 t274 = gm_f_write_jvie1fn((void *)NULL, cx, NULL, t268, t273);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
gm_lb28:;
                gm_trap("no match arm matched the scrutinee", gm_srcfde9lsgge1ld, 9, 5);
            }
        }
gm_lb1:;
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
