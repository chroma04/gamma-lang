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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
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
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; void * f2; } gm_t6f9getr6gcpr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; } gm_th2d9c7aju8hp;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6f9getr6gcpr) == 24 && _Alignof(gm_t6f9getr6gcpr) == 8 && offsetof(gm_t6f9getr6gcpr, f0) == 0 && offsetof(gm_t6f9getr6gcpr, f1) == 4 && offsetof(gm_t6f9getr6gcpr, f2) == 16, "layout of `Prechecked`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_t6f9getr6gcpr f0; uint8_t f1; uint8_t pe[7]; } gm_t6o9qfcuqmagd;
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { gm_tnnjeerolos0a f0; gm_tnnjeerolos0a f1; } gm_tcf2f71ra2nps;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2d9c7aju8hp) == 112 && _Alignof(gm_th2d9c7aju8hp) == 8 && offsetof(gm_th2d9c7aju8hp, f0) == 0 && offsetof(gm_th2d9c7aju8hp, f1) == 16 && offsetof(gm_th2d9c7aju8hp, f2) == 32 && offsetof(gm_th2d9c7aju8hp, f3) == 48 && offsetof(gm_th2d9c7aju8hp, f4) == 64 && offsetof(gm_th2d9c7aju8hp, f5) == 80 && offsetof(gm_th2d9c7aju8hp, f6) == 96, "layout of `(string, string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
typedef struct { uint64_t f0; gm_tep2drsl9408b f1; } gm_tjvm1fbs3qbum;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
typedef struct { gm_th2lqbo77pvsc f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tm7a6rksvs6n5;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_th2lqbo77pvsc f0; void * f1; } gm_tpouv9r7lrri2;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t6o9qfcuqmagd) == 32 && _Alignof(gm_t6o9qfcuqmagd) == 8 && offsetof(gm_t6o9qfcuqmagd, f0) == 0 && offsetof(gm_t6o9qfcuqmagd, f1) == 24, "layout of `?Prechecked`");
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tcf2f71ra2nps) == 16 && _Alignof(gm_tcf2f71ra2nps) == 4 && offsetof(gm_tcf2f71ra2nps, f0) == 0 && offsetof(gm_tcf2f71ra2nps, f1) == 8, "layout of `(ArrayKind, ArrayKind)`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbci5ospk5nnn f2; } gm_tckdobunaulee;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { gm_tbci5ospk5nnn f0; uint8_t f1; uint8_t pe[7]; } gm_thrdpodrs8pgt;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjvm1fbs3qbum) == 32 && _Alignof(gm_tjvm1fbs3qbum) == 8 && offsetof(gm_tjvm1fbs3qbum, f0) == 0 && offsetof(gm_tjvm1fbs3qbum, f1) == 8, "layout of `(usize, SourceField)`");
_Static_assert(sizeof(gm_tm7a6rksvs6n5) == 48 && _Alignof(gm_tm7a6rksvs6n5) == 8 && offsetof(gm_tm7a6rksvs6n5, f0) == 0 && offsetof(gm_tm7a6rksvs6n5, f1) == 24 && offsetof(gm_tm7a6rksvs6n5, f2) == 32, "layout of `TuplePart`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpouv9r7lrri2) == 32 && _Alignof(gm_tpouv9r7lrri2) == 8 && offsetof(gm_tpouv9r7lrri2, f0) == 0 && offsetof(gm_tpouv9r7lrri2, f1) == 24, "layout of `SpreadPart`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
typedef struct { uint64_t f0; gm_tckdobunaulee f1; } gm_t3l8idb2m6c1r;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tckdobunaulee) == 72 && _Alignof(gm_tckdobunaulee) == 8 && offsetof(gm_tckdobunaulee, f0) == 0 && offsetof(gm_tckdobunaulee, f1) == 16 && offsetof(gm_tckdobunaulee, f2) == 24, "layout of `VariantDef`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_thrdpodrs8pgt) == 56 && _Alignof(gm_thrdpodrs8pgt) == 8 && offsetof(gm_thrdpodrs8pgt, f0) == 0 && offsetof(gm_thrdpodrs8pgt, f1) == 48, "layout of `?Int`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
typedef struct { gm_t53at80pfdus3 f0; gm_t53at80pfdus3 f1; } gm_tptlb4d8ee6a6;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_t3l8idb2m6c1r) == 80 && _Alignof(gm_t3l8idb2m6c1r) == 8 && offsetof(gm_t3l8idb2m6c1r, f0) == 0 && offsetof(gm_t3l8idb2m6c1r, f1) == 8, "layout of `(usize, VariantDef)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_tptlb4d8ee6a6) == 112 && _Alignof(gm_tptlb4d8ee6a6) == 8 && offsetof(gm_tptlb4d8ee6a6, f0) == 0 && offsetof(gm_tptlb4d8ee6a6, f1) == 56, "layout of `(TyKind, TyKind)`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_bind_temp_sa5rcbr {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_clear_4qp22g2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_construct_struct_ve6tb88 {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* stmts */
    gm_trqfvmjtt4sij l10; /* slots */
    gm_trqfvmjtt4sij l11; /* explicit */
    gm_trqfvmjtt4sij l14; /* written */
    gm_tghiimnea794m l18; /* arg */
    gm_t5si4verbkncp l19; /* e */
    gm_t5si4verbkncp l21; /* e */
    gm_t0mglksrkfa5e l26; /* f */
    gm_t5si4verbkncp l29; /* e */
    gm_t0mglksrkfa5e l46; /* f */
    gm_trqfvmjtt4sij l57; /* values */
    void * ret;
};
struct gm_fr_construct_tuple_6ee5ejf {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* slots */
    gm_tghiimnea794m l13; /* a */
    gm_trqfvmjtt4sij l14; /* stmts */
    gm_t5si4verbkncp l16; /* e */
    gm_tghiimnea794m l24; /* arg */
    gm_trqfvmjtt4sij l25; /* parts */
    gm_t5si4verbkncp l26; /* e */
    gm_t5si4verbkncp l28; /* e */
    gm_t5si4verbkncp l30; /* e */
    gm_tm7a6rksvs6n5 l37; /* part */
    gm_trqfvmjtt4sij l41; /* values */
    void * ret;
};
struct gm_fr_construct_variant_o6is81c {
    gm_frame h;
    gm_tckdobunaulee l10; /* v */
    gm_t5si4verbkncp l18; /* x */
    void * ret;
};
struct gm_fr_copy_pmkg67r {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_default_value_lo723gi {
    gm_frame h;
    gm_tbci5ospk5nnn l11; /* v */
    gm_tngtuiuskn938 l13; /* r */
    void * ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8q3kspo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_b8btuen {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dtfif5p {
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
struct gm_fr_empty_slice_ose1ba9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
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
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_field_default_4ssmakm {
    gm_frame h;
    gm_tpautr4br7h3l l7; /* def */
    void * ret;
};
struct gm_fr_field_default_expr_tqfuiff {
    gm_frame h;
    void * ret;
};
struct gm_fr_field_value_19vleud {
    gm_frame h;
    void * ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_float_value_cr4h9gi {
    gm_frame h;
    gm_tngtuiuskn938 l1; /* r */
    void * ret;
};
struct gm_fr_format_08c4erh {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_0o3uitj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0o67o8r {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_1e409ou {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3tnlp8q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_56u2kan {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6fdilsr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6nmb3uf {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_7her5m9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_843cvhd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9i81nmj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9tg469g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a07tfib {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_adtncrl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ahgk48j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bbsjt91 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bm4rhr0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e1r9br2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i5q75si {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_j4le8o0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ktbu9b9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l002mid {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lc07prd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s1oodgm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ska3sag {
    gm_frame h;
    gm_th2d9c7aju8hp l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_t8pf89n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* i */
    gm_tngtuiuskn938 ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_integer_limit_60t3fsg {
    gm_frame h;
    gm_t53at80pfdus3 l5; /* kind */
    gm_tbci5ospk5nnn l9; /* v */
    gm_t4gut2c9fj1kt l12; /* e */
    gm_t4gut2c9fj1kt l14; /* e */
    gm_t4gut2c9fj1kt l15; /* d */
    void * ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_plain_data_ej4mh2m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_zero_5aept6u {
    gm_frame h;
    gm_tngtuiuskn938 l0; /* r */
    uint8_t ret;
};
struct gm_fr_is_zero_8tcct9o {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5kthfl8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7gsrufb {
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
struct gm_fr_list_pmp06kq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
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
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_tmun1frmr8p8u l1; /* kind */
    void * ret;
};
struct gm_fr_neg_0u9uqg6 {
    gm_frame h;
    gm_tngtuiuskn938 l0; /* r */
    gm_tngtuiuskn938 ret;
};
struct gm_fr_neg_agd5c5k {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_9a0n4ld {
    gm_frame h;
    gm_tm7a6rksvs6n5 l1; /* x */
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
struct gm_fr_push_lnebar3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_r2k6rjf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_52486fh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_gp456bk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j7fb9h1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_kind_i0329tq {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_spread_fill_c0kc3v9 {
    gm_frame h;
    gm_t5si4verbkncp l3; /* x */
    void * ret;
};
struct gm_fr_spread_source_fields_5csral7 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t0mglksrkfa5e l13; /* f */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_strip_wrappers_e5thpib {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_template_9o92cvv {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_to_float_o1iop8t {
    gm_frame h;
    gm_tngtuiuskn938 l0; /* r */
    double ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_l1kjtap(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_check_const_expr_2ot4q9v(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void gm_f_clear_4qp22g2(void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_construct_struct_ve6tb88(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_construct_tuple_6ee5ejf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_default_const_k60bpu4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_b8btuen(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dtfif5p(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ose1ba9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_field_default_4ssmakm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void * gm_f_field_default_expr_tqfuiff(void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) void * gm_f_field_value_19vleud(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_float_value_cr4h9gi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08c4erh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o3uitj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o67o8r(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1e409ou(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnlp8q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_56u2kan(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fdilsr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb3uf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7her5m9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_843cvhd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a07tfib(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adtncrl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bbsjt91(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bm4rhr0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1r9br2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i5q75si(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4le8o0(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jah3ip3(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc07prd(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1oodgm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ska3sag(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8pf89n(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_hidden_field_u7uao2s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_o9r57ha(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_int_limit_nncqn56(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
__attribute__((aligned(4))) void * gm_f_integer_limit_60t3fsg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_data_ej4mh2m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_n60iihm(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_5aept6u(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lift_temps_7c6gk6l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kthfl8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7gsrufb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9a0n4ld(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lnebar3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_52486fh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gp456bk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_same_kind_i0329tq(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_soa_construct_8nun9tl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_soa_info_pq4q43l(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_spread_fill_c0kc3v9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_spread_parts_e62q2l2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_spread_source_fields_5csral7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_strip_wrappers_e5thpib(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1);
__attribute__((aligned(4))) double gm_f_to_f16_0pcu0pq(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) float gm_f_to_f32_8bnhsji(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_uninit_message_u2c3peu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern uint8_t gm_kn1k0rc59ml[40] __attribute__((aligned(8)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s0pkba3mf607h[69];
extern const uint8_t gm_s0uum3co6vapt[23];
extern const uint8_t gm_s187rb18i1kgk[4];
extern const uint8_t gm_s1em47ck0102g[9];
extern const uint8_t gm_s1lj31vo6lvqe[26];
extern const uint8_t gm_s227chtk543nk[56];
extern const uint8_t gm_s2haaj13v41fd[25];
extern const uint8_t gm_s2mtoab140jp6[4];
extern const uint8_t gm_s323uftq8kr36[49];
extern const uint8_t gm_s3m5ql5voef28[6];
extern const uint8_t gm_s454sq1vshj3e[77];
extern const uint8_t gm_s4to5figdcmmn[8];
extern const uint8_t gm_s6ommaq7bo382[4];
extern const uint8_t gm_s7bgih11drnlr[66];
extern const uint8_t gm_s802sbfa6mtsg[27];
extern const uint8_t gm_s9pf9com5692e[39];
extern const uint8_t gm_sbapuchngtvak[28];
extern const uint8_t gm_sbdqlrmtee4eo[66];
extern const uint8_t gm_sbg8fmrcjudlj[22];
extern const uint8_t gm_sc6uqn3rvm1p8[56];
extern const uint8_t gm_ser747td9jt8d[41];
extern const uint8_t gm_setofg57no9qt[34];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfdj0c5vltira[31];
extern const uint8_t gm_sglgjrjci6t1d[25];
extern const uint8_t gm_sgo00f0mafbnd[4];
extern const uint8_t gm_shi1s7rq8m35t[40];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_sida59h6mlkuj[32];
extern const uint8_t gm_sknpneumdgqfs[38];
extern const uint8_t gm_skqd6sribr4qj[32];
extern const uint8_t gm_slpi6dabivg2e[29];
extern const uint8_t gm_sm3o0uerjumpm[4];
extern const uint8_t gm_smrla0cd2esrp[14];
extern const uint8_t gm_sna4vk4o059d0[10];
extern const uint8_t gm_so1m4qmhi2fvm[93];
extern const uint8_t gm_spsmb3vs9hclh[14];
extern const uint8_t gm_sr2ptnspelf8s[98];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src7nt72u848oha[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srrqh3pev0igg[9];
extern const uint8_t gm_ssodrg3kfal6u[4];
extern const uint8_t gm_sto8li44rv2ou[8];
extern const gm_tmpl gm_tpl0c6dqa77t4d7;
extern const gm_tmpl gm_tpl1g1lh0kp24oa;
extern const gm_tmpl gm_tpl3mqfas2fo4ue;
extern const gm_tmpl gm_tpl56vg2jjplgvg;
extern const gm_tmpl gm_tpl5hraomijgptv;
extern const gm_tmpl gm_tpl9vu8tqcv1d9s;
extern const gm_tmpl gm_tpld7c5g4bvnev2;
extern const gm_tmpl gm_tpldp3bk13rlc44;
extern const gm_tmpl gm_tple75bobdc6q0g;
extern const gm_tmpl gm_tplful0p0r5pifs;
extern const gm_tmpl gm_tplg575kk57c4i8;
extern const gm_tmpl gm_tplh6c513o0038j;
extern const gm_tmpl gm_tplir6i0jod9ogg;
extern const gm_tmpl gm_tplk7hjamhd5jcl;
extern const gm_tmpl gm_tplpf7ckn15kjth;
extern const gm_tmpl gm_tplq5eond7ctc71;
extern const gm_tmpl gm_tplqbtvqd3a4g25;
extern const gm_tmpl gm_tplqjfk6t5rn06e;
extern const gm_tmpl gm_tplr869c1s382eh;
extern const gm_tmpl gm_tplre5cfbnr7ltv;
extern const gm_tmpl gm_tplrivm1rlf1ps3;
extern const gm_tmpl gm_tpls3402qmr7otb;
extern const gm_tmpl gm_tplsnlr78cvfrao;
extern const gm_tmpl gm_tplsqibbtt8789o;
extern const gm_tmpl gm_tplt71r3qrvms75;
extern const gm_tmpl gm_tpltvrl7dp7h9m1;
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
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)1) return gm_eq9m6mvtmgde(a + 4, b + 4);
    return true;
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
inline __attribute__((aligned(4))) void gm_f_clear_4qp22g2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_4qp22g2 F;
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
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 159, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)a0));
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73v4ttb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8q3kspo F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_b8btuen(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_b8btuen F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dtfif5p(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dtfif5p F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ose1ba9(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ose1ba9 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s1lbe5s F;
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
inline __attribute__((aligned(4))) void * gm_f_field_default_expr_tqfuiff(void * a0, uint32_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_field_default_expr_tqfuiff F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* exprs */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 1088));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1088) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srclv0dcbbfhves, 766, 14);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)t3) + (uintptr_t)t5 * 208) + 96));
    gm_l3 = t6;
    uint64_t t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t9 = (t7 >= t8);
    if (t9) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t12 = gm_l2;
    void * t13 = GM_LD(void *, (((uint8_t *)t10) + (uintptr_t)t12 * 8));
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_file_o15fqku F;
    void * gm_l0; /* sm */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 82, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08c4erh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_08c4erh F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7bgih11drnlr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplir6i0jod9ogg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o3uitj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0o3uitj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spsmb3vs9hclh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0c6dqa77t4d7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o67o8r(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0o67o8r F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s454sq1vshj3e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(76));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpltvrl7dp7h9m1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1e409ou(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1e409ou F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbdqlrmtee4eo));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplr869c1s382eh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnlp8q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3tnlp8q F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfdj0c5vltira));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls3402qmr7otb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_56u2kan(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_56u2kan F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s227chtk543nk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3mqfas2fo4ue), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fdilsr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6fdilsr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s323uftq8kr36));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplre5cfbnr7ltv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb3uf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6nmb3uf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so1m4qmhi2fvm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(92));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplk7hjamhd5jcl), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7her5m9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7her5m9 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrla0cd2esrp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqjfk6t5rn06e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_843cvhd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_843cvhd F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9pf9com5692e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsnlr78cvfrao), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9i81nmj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ser747td9jt8d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1g1lh0kp24oa), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9tg469g F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknpneumdgqfs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldp3bk13rlc44), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a07tfib(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a07tfib F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc6uqn3rvm1p8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh6c513o0038j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adtncrl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_adtncrl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slpi6dabivg2e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpf7ckn15kjth), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ahgk48j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m5ql5voef28));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tple75bobdc6q0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bbsjt91(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bbsjt91 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1lj31vo6lvqe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl56vg2jjplgvg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bm4rhr0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bm4rhr0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2haaj13v41fd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqbtvqd3a4g25), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1r9br2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_e1r9br2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shi1s7rq8m35t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5hraomijgptv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i5q75si(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_i5q75si F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg8fmrcjudlj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplt71r3qrvms75), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4le8o0(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j4le8o0 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s802sbfa6mtsg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplful0p0r5pifs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ktbu9b9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbapuchngtvak));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq5eond7ctc71), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l002mid F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sglgjrjci6t1d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg575kk57c4i8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc07prd(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lc07prd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0uum3co6vapt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9vu8tqcv1d9s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1oodgm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s1oodgm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr2ptnspelf8s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(97));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsqibbtt8789o), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ska3sag(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ska3sag F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0pkba3mf607h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(68));
    gm_b16_8 t3 = gm_f_format_jah3ip3((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tpld7c5g4bvnev2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8pf89n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t8pf89n F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_setofg57no9qt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplrivm1rlf1ps3), t2);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
    gm_tbci5ospk5nnn t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 0), t2);
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_param_u9t0efs F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 249, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_data_ej4mh2m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_plain_data_ej4mh2m F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_error_8k27gd1(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
        gm_t88rcucg1b7uk t9 = gm_l1;
        uint8_t t10 = gm_f_is_plain_n60iihm(t8, GM_CONV(gm_csguankko4lmhd, t9));
        gm_l2 = t10;
    }
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_5aept6u(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_5aept6u F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_8tcct9o F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    F.ret = t3;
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5kthfl8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kthfl8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_b8btuen();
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
inline __attribute__((aligned(4))) void gm_f_list_7gsrufb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7gsrufb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dtfif5p();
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
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pmp06kq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8q3kspo();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_0u9uqg6 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn t2;
    gm_f_neg_agd5c5k((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, (((uint8_t *)&F.l0) + 48));
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 0), t2);
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
        gm_f_copy_pmkg67r((void *)&F.l1, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)&F.l0) + 8) + 8));
        uint8_t t6 = (t5 > ((uint64_t)0ULL));
        gm_l2 = t6;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l2;
    GM_ST(uint8_t, ((uint8_t *)&F.l1), t7);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9a0n4ld(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9a0n4ld F;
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
        gm_b16_8 t9 = gm_f_empty_slice_b8btuen();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_52486fh((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lnebar3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_lnebar3 F;
    void * gm_l0; /* l */
    gm_tep2drsl9408b gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dtfif5p();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gp456bk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_r2k6rjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8q3kspo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j7fb9h1((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_52486fh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_52486fh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gp456bk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gp456bk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j7fb9h1 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1) {
    struct gm_fr_to_float_o1iop8t F;
    uint16_t gm_l1; /* bits */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        double t4 = gm_f_to_f16_0pcu0pq((void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t4;
        goto gm_fret;
    }
    uint16_t t5 = gm_l1;
    uint8_t t6 = ((t5 == ((uint16_t)32ULL)));
    if (t6) {
        float t7 = gm_f_to_f32_8bnhsji((void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        double t8 = (double)t7;
        F.ret = t8;
        goto gm_fret;
    }
    double t9 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l0)));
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
inline __attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_bind_temp_sa5rcbr F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    void * gm_l2; /* stmts */
    uint32_t gm_l3; /* t */
    GM_STACK_CHECK(&F, 322u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    void * t12 = gm_l1;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)2ULL));
            if (!t18) {
                goto gm_lb4;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)3ULL));
            if (!t20) {
                goto gm_lb5;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
            if (!t22) {
                goto gm_lb6;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)6ULL));
            if (!t24) {
                goto gm_lb7;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)7ULL));
            if (!t26) {
                goto gm_lb8;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)13ULL));
            if (!t28) {
                goto gm_lb9;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 417, 8);
    }
gm_lb1:;
    uint8_t t29 = gm_l4;
    if (t29) {
        void * t30 = gm_l1;
        F.ret = t30;
        goto gm_fret;
    }
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    void * t33 = gm_l2;
    gm_b0_1 t34 = gm_f_lift_temps_7c6gk6l((void *)NULL, cx, NULL, t31, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l0;
    void * t36 = gm_l1;
    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t36));
    void * t38 = gm_l1;
    gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
    uint32_t t40 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t35, t37, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t40;
    {
        void * t41 = gm_l2;
        uint32_t t42 = gm_l3;
        void * t43 = gm_l1;
        gm_ttggq7ng4kp3p t44;
        GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t44 + 0), t42);
        GM_ST(void *, ((uint8_t *)&t44 + 8), t43);
        gm_trcmmd12cefb1 t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t45 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t45 + 8), t44);
        gm_b0_1 t46 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t41, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t47 = gm_l1;
        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
        uint32_t t49 = gm_l3;
        void * t50 = gm_l1;
        gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72));
        gm_tmun1frmr8p8u t52;
        memset(&t52, 0, sizeof t52);
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t52 + 8), t49);
        void * t53 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t48, &t52, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t53;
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
__attribute__((aligned(4))) void * gm_f_construct_struct_ve6tb88(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_construct_struct_ve6tb88 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* id */
    gm_tjpqvfd72o62u gm_l5; /* info */
    gm_t6j6smj7qoctu gm_l6; /* h */
    gm_b16_8 gm_l7; /* fields */
    uint64_t gm_l8; /* n */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l15; /* bad_args */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t08olq97rscn3 gm_l20; /* fname */
    gm_tf5srh4mp4b3i gm_l22; /* found */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    uint64_t gm_l27; /* i */
    void * gm_l28; /* v */
    void * gm_l30; /* v */
    gm_t88rcucg1b7uk gm_l31; /* vt */
    gm_b16_8 gm_l32; /* src */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* w */
    void * gm_l36; /* x */
    void * gm_l37; /* base */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* k */
    gm_tep2drsl9408b gm_l41; /* sf */
    gm_tf5srh4mp4b3i gm_l42; /* found */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    uint64_t gm_l47; /* i */
    void * gm_l48; /* proj */
    uint8_t gm_l49; /* out_of_order */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* k */
    gm_b16_8 gm_l53; /* <tmp> */
    uint64_t gm_l54; /* <tmp> */
    uint64_t gm_l55; /* w */
    void * gm_l56; /* v */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* i */
    void * gm_l61; /* v */
    gm_t88rcucg1b7uk gm_l62; /* ft */
    void * gm_l63; /* d */
    void * gm_l64; /* agg */
    GM_STACK_CHECK(&F, 5231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l65;
    gm_t53at80pfdus3 gm_l66;
    gm_t8cc1mtbrhlpt gm_l67;
    gm_ttu09lij36f8c gm_l68;
    gm_th2lqbo77pvsc gm_l69;
    gm_t8ta482bl6be0 gm_l70;
    gm_th2lqbo77pvsc gm_l71;
    gm_tjvm1fbs3qbum gm_l72;
    gm_t8ta482bl6be0 gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    gm_tkn42u7na3t81 gm_l76;
    gm_th7vjdre624ls gm_l77;
    void * gm_l78;
    {
        {
            {
                {
                    {
                        void * t73 = gm_l0;
                        void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
                        void * t75 = (void *)(((uint8_t *)t74) + 8);
                        gm_t88rcucg1b7uk t76 = gm_l1;
                        gm_f_kind_jcnt4hm((void *)&gm_l66, t75, GM_CONV(gm_csguankko4lmhd, t76));
                        uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l66) + 0));
                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)17ULL));
                        if (!t78) {
                            goto gm_lb2;
                        }
                        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&gm_l66) + 8));
                        gm_l4 = t79;
                        {
                            {
                                {
                                    void * t80 = gm_l0;
                                    void * t81 = GM_LD(void *, (((uint8_t *)t80) + 384));
                                    gm_t88rcucg1b7uk t82 = gm_l1;
                                    gm_f_soa_info_pq4q43l((void *)&gm_l67, t81, GM_CONV(gm_csguankko4lmhd, t82));
                                }
                                uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l67))[32] != 0);
                                if (!t83) {
                                    goto gm_lb4;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l67), 32);
                                }
                                {
                                    void * t84 = gm_l0;
                                    gm_t88rcucg1b7uk t85 = gm_l1;
                                    gm_b16_8 t86 = gm_l2;
                                    gm_tl874t2atnlh3 t87 = gm_l3;
                                    void * t88 = gm_f_soa_construct_8nun9tl((void *)NULL, cx, NULL, t84, t85, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l5)), t86, t87);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t88;
                                    goto gm_fret;
                                }
                            }
gm_lb4:;
                        }
gm_lb3:;
                        {
                            {
                                {
                                    void * t89 = gm_l0;
                                    gm_t88rcucg1b7uk t90 = gm_l1;
                                    gm_f_hidden_field_u7uao2s((void *)&gm_l68, t89, GM_CONV(gm_csguankko4lmhd, t90));
                                }
                                uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l68))[32] != 0);
                                if (!t91) {
                                    goto gm_lb6;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l68), 32);
                                }
                                {
                                    void * t92 = gm_l0;
                                    gm_tl874t2atnlh3 t93 = gm_l3;
                                    void * t94 = gm_l0;
                                    gm_t88rcucg1b7uk t95 = gm_l1;
                                    gm_b16_8 t96 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t94, t95);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 16));
                                    gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                                    gm_tfeab279c16rr t99;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t96);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 16), t97);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 32), t98);
                                    gm_b16_8 t100 = gm_f_format_0o67o8r((void *)NULL, cx, NULL, &t99);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                                    gm_b0_1 t102 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t92, t93, t101);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t103 = gm_l0;
                                void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
                                gm_tl874t2atnlh3 t105 = gm_l3;
                                void * t106 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t104, t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t106;
                                goto gm_fret;
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint32_t t107 = gm_l4;
                        void * t108 = gm_l0;
                        void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                        gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t109) + 1896));
                        uint8_t t111 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t110) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t110))) + i * 4, ((uint8_t *)&t107))) { t111 = 1; break; }
                        uint8_t t112 = (uint8_t)(t111);
                        if (t112) {
                            void * t113 = gm_l0;
                            gm_tl874t2atnlh3 t114 = gm_l3;
                            void * t115 = gm_l0;
                            gm_t88rcucg1b7uk t116 = gm_l1;
                            gm_b16_8 t117 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t115, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t118;
                            GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t117);
                            gm_b16_8 t119 = gm_f_format_s1oodgm((void *)NULL, cx, NULL, t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                            gm_b0_1 t121 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t113, t114, t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t122 = gm_l0;
                            void * t123 = GM_LD(void *, (((uint8_t *)t122) + 384));
                            gm_tl874t2atnlh3 t124 = gm_l3;
                            void * t125 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t123, t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t125;
                            goto gm_fret;
                        }
                    }
                    {
                        void * t126 = gm_l0;
                        void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
                        gm_t88rcucg1b7uk t128 = gm_l1;
                        gm_f_struct_fields_chqu3it((void *)&gm_l69, t127, GM_CONV(gm_csguankko4lmhd, t128));
                        uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l69))[16] != 0);
                        if (t129) {
                            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l69));
                            gm_l7 = t130;
                        } else {
                            gm_b16_8 t131 = gm_f_empty_slice_ose1ba9();
                            gm_l7 = t131;
                        }
                        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        gm_l8 = t132;
                        gm_trqfvmjtt4sij t133;
                        gm_f_list_ir0h3tc_2((void *)&t133, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l9 = t133;
                        gm_trqfvmjtt4sij t134;
                        gm_f_list_pmp06kq((void *)&t134, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t134;
                        gm_trqfvmjtt4sij t135;
                        gm_f_list_s83jn2q((void *)&t135, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t135;
                        gm_l13 = ((uint64_t)0ULL);
                        uint64_t t136 = gm_l8;
                        gm_l12 = t136;
                        {
                            for (;;) {
                                uint64_t t137 = gm_l13;
                                uint64_t t138 = gm_l12;
                                uint8_t t139 = (t137 < t138);
                                if (!t139) {
                                    goto gm_lb7;
                                }
                                {
                                    {
                                        {
                                            void * t140 = (void *)((uint8_t *)&F.l10);
                                            gm_b0_1 t141 = gm_f_push_r2k6rjf((void *)NULL, cx, NULL, t140, ((void *)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t142 = (void *)((uint8_t *)&F.l11);
                                            gm_b0_1 t143 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t142, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 246, 5);
                                    }
gm_lb10:;
                                }
gm_lb9:;
                                uint64_t t144 = gm_l13;
                                uint64_t r145; bool o146 = __builtin_add_overflow(t144, ((uint64_t)1ULL), &r145);
                                uint64_t t147 = r145;
                                gm_l13 = t147;
                            }
                        }
gm_lb7:;
                        gm_trqfvmjtt4sij t148;
                        gm_f_list_5dhgg4i((void *)&t148, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l14 = t148;
                        gm_l15 = ((uint8_t)0);
                        gm_b16_8 t149 = gm_l2;
                        gm_l16 = t149;
                        gm_l17 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                {
                                    uint64_t t150 = gm_l17;
                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t152 = (t150 < t151);
                                    if (!t152) {
                                        goto gm_lb12;
                                    }
                                    {
                                        {
                                            void * t153 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t155 = gm_l17;
                                            {
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t153) + (uintptr_t)t155 * 152), 152);
                                                            {
                                                                {
                                                                    {
                                                                        uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t157 = (uint8_t)(t156 == ((uint8_t)0ULL));
                                                                        if (!t157) {
                                                                            goto gm_lb18;
                                                                        }
                                                                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&F.l18) + 8), 96);
                                                                        uint8_t t158 = gm_l15;
                                                                        uint8_t t159 = (uint8_t)!t158;
                                                                        if (t159) {
                                                                            void * t160 = gm_l0;
                                                                            gm_tl874t2atnlh3 t161 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l19) + 80));
                                                                            void * t162 = gm_l0;
                                                                            gm_t88rcucg1b7uk t163 = gm_l1;
                                                                            gm_b16_8 t164 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t162, t163);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t165 = gm_l0;
                                                                            gm_t88rcucg1b7uk t166 = gm_l1;
                                                                            gm_b16_8 t167 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t165, t166);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_t6j6smj7qoctu t168;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t168 + 0), t164);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t168 + 16), t167);
                                                                            gm_b16_8 t169 = gm_f_format_1e409ou((void *)NULL, cx, NULL, &t168);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                                                                            gm_b0_1 t171 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t160, t161, t170);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        gm_l15 = ((uint8_t)1);
                                                                        goto gm_lb17;
                                                                    }
gm_lb18:;
                                                                    {
                                                                        uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t173 = (uint8_t)(t172 == ((uint8_t)1ULL));
                                                                        if (!t173) {
                                                                            goto gm_lb19;
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&gm_l20), (((uint8_t *)&F.l18) + 8), 32);
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&F.l21), ((((uint8_t *)&F.l18) + 8) + 32), 96);
                                                                        }
                                                                        gm_tf5srh4mp4b3i t174;
                                                                        memset(&t174, 0, sizeof t174);
                                                                        gm_l22 = t174;
                                                                        gm_b16_8 t175 = gm_l7;
                                                                        gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                                                                        gm_l23 = t176;
                                                                        gm_l24 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t177 = gm_l24;
                                                                                uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                                                uint8_t t179 = (t177 < t178);
                                                                                if (!t179) {
                                                                                    goto gm_lb20;
                                                                                }
                                                                                {
                                                                                    {
                                                                                        uint64_t t180 = gm_l24;
                                                                                        void * t181 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                                                        uint64_t t183 = gm_l24;
                                                                                        gm_t0mglksrkfa5e t184 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t181) + (uintptr_t)t183 * 40));
                                                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l70 + 0), t180);
                                                                                        GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l70 + 8), t184);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint64_t t185 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                                                                            gm_l25 = t185;
                                                                                            memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l70) + 8), 40);
                                                                                            gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                                                            gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                                            uint8_t t188 = (gm_eq0iqiubfm7e(((uint8_t *)&t186), ((uint8_t *)&t187)));
                                                                                            if (t188) {
                                                                                                uint64_t t189 = gm_l25;
                                                                                                gm_tf5srh4mp4b3i t190;
                                                                                                GM_ST(uint8_t, (uint8_t *)&t190 + 9, 0);
                                                                                                GM_ST(uint16_t, (uint8_t *)&t190 + 10, 0);
                                                                                                GM_ST(uint32_t, (uint8_t *)&t190 + 12, 0);
                                                                                                GM_ST(uint64_t, ((uint8_t *)&t190), t189);
                                                                                                ((uint8_t *)&t190)[8] = 1;
                                                                                                gm_l22 = t190;
                                                                                                goto gm_lb20;
                                                                                            }
                                                                                            goto gm_lb23;
                                                                                        }
gm_lb24:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 262, 17);
                                                                                    }
gm_lb23:;
                                                                                }
gm_lb22:;
                                                                                uint64_t t191 = gm_l24;
                                                                                uint64_t r192; bool o193 = __builtin_add_overflow(t191, ((uint64_t)1ULL), &r192);
                                                                                uint64_t t194 = r192;
                                                                                gm_l24 = t194;
                                                                            }
                                                                        }
gm_lb20:;
                                                                        uint8_t t195 = (uint8_t)((((uint8_t *)&gm_l22))[8] != 0);
                                                                        if (t195) {
                                                                            uint64_t t196 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                                                            gm_l27 = t196;
                                                                        } else {
                                                                            void * t197 = gm_l0;
                                                                            gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 16));
                                                                            void * t199 = gm_l0;
                                                                            gm_t88rcucg1b7uk t200 = gm_l1;
                                                                            gm_b16_8 t201 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t199, t200);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                            gm_t6j6smj7qoctu t203;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t203 + 0), t201);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t203 + 16), t202);
                                                                            gm_b16_8 t204 = gm_f_format_lc07prd((void *)NULL, cx, NULL, &t203);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&t204));
                                                                            gm_b0_1 t206 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t197, t198, t205);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t207 = gm_l0;
                                                                            void * t208 = (void *)((uint8_t *)&F.l21);
                                                                            gm_tkn42u7na3t81 t209;
                                                                            memset(&t209, 0, sizeof t209);
                                                                            void * t210 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t207, t208, t209);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            goto gm_lb14;
                                                                        }
                                                                        void * t211 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                        uint64_t t212 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                        uint64_t t213 = gm_l27;
                                                                        if ((uintptr_t)t213 >= (uintptr_t)(t212)) gm_trap_index((uintptr_t)t213, t212, gm_src7nt72u848oha, 273, 20);
                                                                        uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)t211) + (uintptr_t)t213 * 1));
                                                                        if (t214) {
                                                                            void * t215 = gm_l0;
                                                                            gm_tl874t2atnlh3 t216 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 16));
                                                                            gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                            gm_tnpifv20irnph t218;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t218 + 0), t217);
                                                                            gm_b16_8 t219 = gm_f_format_bbsjt91((void *)NULL, cx, NULL, t218);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&t219));
                                                                            gm_b0_1 t221 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t215, t216, t220);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        void * t222 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                        uint64_t t223 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                        uint64_t t224 = gm_l27;
                                                                        if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_src7nt72u848oha, 274, 17);
                                                                        GM_ST(uint8_t, (((uint8_t *)t222) + (uintptr_t)t224 * 1), ((uint8_t)1));
                                                                        void * t225 = gm_l0;
                                                                        void * t226 = (void *)((uint8_t *)&F.l21);
                                                                        void * t227 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                                        uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                                        uint64_t t229 = gm_l27;
                                                                        if ((uintptr_t)t229 >= (uintptr_t)(t228)) gm_trap_index((uintptr_t)t229, t228, gm_src7nt72u848oha, 275, 41);
                                                                        gm_t88rcucg1b7uk t230 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t227) + (uintptr_t)t229 * 40) + 16));
                                                                        void * t231 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t225, t226, t230);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l28 = t231;
                                                                        void * t232 = (void *)((uint8_t *)&F.l14);
                                                                        uint64_t t233 = gm_l27;
                                                                        gm_b0_1 t234 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t232, t233);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        void * t235 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                        uint64_t t237 = gm_l27;
                                                                        if ((uintptr_t)t237 >= (uintptr_t)(t236)) gm_trap_index((uintptr_t)t237, t236, gm_src7nt72u848oha, 277, 17);
                                                                        void * t238 = gm_l28;
                                                                        GM_ST(void *, (((uint8_t *)t235) + (uintptr_t)t237 * 8), t238);
                                                                        goto gm_lb17;
                                                                    }
gm_lb19:;
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t239 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t240 = (uint8_t)(t239 == ((uint8_t)2ULL));
                                                                        if (!t240) {
                                                                            goto gm_lb25;
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&F.l29), (((uint8_t *)&F.l18) + 8), 96);
                                                                        }
                                                                        void * t241 = gm_l0;
                                                                        void * t242 = (void *)((uint8_t *)&F.l29);
                                                                        gm_tkn42u7na3t81 t243;
                                                                        memset(&t243, 0, sizeof t243);
                                                                        void * t244 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t241, t242, t243);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l30 = t244;
                                                                        void * t245 = gm_l0;
                                                                        void * t246 = (void *)(((uint8_t *)t245) + 440);
                                                                        void * t247 = gm_l0;
                                                                        void * t248 = GM_LD(void *, (((uint8_t *)t247) + 384));
                                                                        void * t249 = gm_l30;
                                                                        gm_t88rcucg1b7uk t250 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t249));
                                                                        gm_t88rcucg1b7uk t251 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t246, t248, t250);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l31 = t251;
                                                                        {
                                                                            void * t252 = gm_l0;
                                                                            gm_t88rcucg1b7uk t253 = gm_l31;
                                                                            void * t254 = (void *)((uint8_t *)&F.l29);
                                                                            gm_f_spread_source_fields_5csral7((void *)&gm_l71, (void *)NULL, cx, NULL, t252, t253, t254);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        uint8_t t255 = (uint8_t)((((uint8_t *)&gm_l71))[16] != 0);
                                                                        if (t255) {
                                                                            gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l71));
                                                                            gm_l32 = t256;
                                                                        } else {
                                                                            goto gm_lb14;
                                                                        }
                                                                        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                                                        gm_l33 = t257;
                                                                        gm_l34 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t258 = gm_l34;
                                                                                uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                                uint8_t t260 = (t258 < t259);
                                                                                if (!t260) {
                                                                                    goto gm_lb26;
                                                                                }
                                                                                {
                                                                                    void * t261 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                                    uint64_t t263 = gm_l34;
                                                                                    {
                                                                                        {
                                                                                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)t261) + (uintptr_t)t263 * 8));
                                                                                            gm_l35 = t264;
                                                                                            {
                                                                                                {
                                                                                                    void * t265 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                                    uint64_t t267 = gm_l35;
                                                                                                    if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_src7nt72u848oha, 285, 30);
                                                                                                    uint8_t t268 = (uint8_t)(GM_LD(void *, (((uint8_t *)t265) + (uintptr_t)t267 * 8)) != 0);
                                                                                                    if (!t268) {
                                                                                                        goto gm_lb32;
                                                                                                    }
                                                                                                    void * t269 = GM_LD(void *, (((uint8_t *)t265) + (uintptr_t)t267 * 8));
                                                                                                    gm_l36 = t269;
                                                                                                    void * t270 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                                    uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                                    uint64_t t272 = gm_l35;
                                                                                                    if ((uintptr_t)t272 >= (uintptr_t)(t271)) gm_trap_index((uintptr_t)t272, t271, gm_src7nt72u848oha, 285, 41);
                                                                                                    void * t273 = gm_l0;
                                                                                                    void * t274 = gm_l36;
                                                                                                    void * t275 = (void *)((uint8_t *)&F.l9);
                                                                                                    void * t276 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t273, t274, t275);
                                                                                                    if (gm_unw.kind) {
                                                                                                        goto gm_lad;
                                                                                                    }
                                                                                                    GM_ST(void *, (((uint8_t *)t270) + (uintptr_t)t272 * 8), t276);
                                                                                                    goto gm_lb31;
                                                                                                }
gm_lb32:;
                                                                                            }
gm_lb31:;
                                                                                            goto gm_lb29;
                                                                                        }
gm_lb30:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 284, 17);
                                                                                    }
gm_lb29:;
                                                                                }
gm_lb28:;
                                                                                uint64_t t277 = gm_l34;
                                                                                uint64_t r278; bool o279 = __builtin_add_overflow(t277, ((uint64_t)1ULL), &r278);
                                                                                uint64_t t280 = r278;
                                                                                gm_l34 = t280;
                                                                            }
                                                                        }
gm_lb26:;
                                                                        void * t281 = (void *)((uint8_t *)&F.l14);
                                                                        gm_f_clear_4qp22g2(t281);
                                                                        void * t282 = gm_l0;
                                                                        void * t283 = gm_l30;
                                                                        void * t284 = (void *)((uint8_t *)&F.l9);
                                                                        void * t285 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t282, t283, t284);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l37 = t285;
                                                                        gm_b16_8 t286 = gm_l32;
                                                                        gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&t286));
                                                                        gm_l38 = t287;
                                                                        gm_l39 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t288 = gm_l39;
                                                                                uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                                                uint8_t t290 = (t288 < t289);
                                                                                if (!t290) {
                                                                                    goto gm_lb33;
                                                                                }
                                                                                {
                                                                                    {
                                                                                        uint64_t t291 = gm_l39;
                                                                                        void * t292 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                                                                        uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                                                        uint64_t t294 = gm_l39;
                                                                                        gm_tep2drsl9408b t295 = GM_LD(gm_tep2drsl9408b, (((uint8_t *)t292) + (uintptr_t)t294 * 24));
                                                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l72 + 0), t291);
                                                                                        GM_ST(gm_tep2drsl9408b, ((uint8_t *)&gm_l72 + 8), t295);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint64_t t296 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                                                                                            gm_l40 = t296;
                                                                                            {
                                                                                                memmove(((uint8_t *)&gm_l41), (((uint8_t *)&gm_l72) + 8), 24);
                                                                                            }
                                                                                            gm_tf5srh4mp4b3i t297;
                                                                                            memset(&t297, 0, sizeof t297);
                                                                                            gm_l42 = t297;
                                                                                            gm_b16_8 t298 = gm_l7;
                                                                                            gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                                                                                            gm_l43 = t299;
                                                                                            gm_l44 = ((uint64_t)0ULL);
                                                                                            {
                                                                                                for (;;) {
                                                                                                    uint64_t t300 = gm_l44;
                                                                                                    uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                                                    uint8_t t302 = (t300 < t301);
                                                                                                    if (!t302) {
                                                                                                        goto gm_lb38;
                                                                                                    }
                                                                                                    {
                                                                                                        {
                                                                                                            uint64_t t303 = gm_l44;
                                                                                                            void * t304 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                                                                                            uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                                                            uint64_t t306 = gm_l44;
                                                                                                            gm_t0mglksrkfa5e t307 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t304) + (uintptr_t)t306 * 40));
                                                                                                            GM_ST(uint64_t, ((uint8_t *)&gm_l73 + 0), t303);
                                                                                                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l73 + 8), t307);
                                                                                                        }
                                                                                                        {
                                                                                                            {
                                                                                                                uint64_t t308 = GM_LD(uint64_t, ((uint8_t *)&gm_l73));
                                                                                                                gm_l45 = t308;
                                                                                                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l73) + 8), 40);
                                                                                                                gm_b16_8 t309 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                                                                                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                                uint8_t t311 = (gm_eq0iqiubfm7e(((uint8_t *)&t309), ((uint8_t *)&t310)));
                                                                                                                if (t311) {
                                                                                                                    uint64_t t312 = gm_l45;
                                                                                                                    gm_tf5srh4mp4b3i t313;
                                                                                                                    GM_ST(uint8_t, (uint8_t *)&t313 + 9, 0);
                                                                                                                    GM_ST(uint16_t, (uint8_t *)&t313 + 10, 0);
                                                                                                                    GM_ST(uint32_t, (uint8_t *)&t313 + 12, 0);
                                                                                                                    GM_ST(uint64_t, ((uint8_t *)&t313), t312);
                                                                                                                    ((uint8_t *)&t313)[8] = 1;
                                                                                                                    gm_l42 = t313;
                                                                                                                    goto gm_lb38;
                                                                                                                }
                                                                                                                goto gm_lb41;
                                                                                                            }
gm_lb42:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 291, 21);
                                                                                                        }
gm_lb41:;
                                                                                                    }
gm_lb40:;
                                                                                                    uint64_t t314 = gm_l44;
                                                                                                    uint64_t r315; bool o316 = __builtin_add_overflow(t314, ((uint64_t)1ULL), &r315);
                                                                                                    uint64_t t317 = r315;
                                                                                                    gm_l44 = t317;
                                                                                                }
                                                                                            }
gm_lb38:;
                                                                                            uint8_t t318 = (uint8_t)((((uint8_t *)&gm_l42))[8] != 0);
                                                                                            if (t318) {
                                                                                                uint64_t t319 = GM_LD(uint64_t, ((uint8_t *)&gm_l42));
                                                                                                gm_l47 = t319;
                                                                                            } else {
                                                                                                void * t320 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t321 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                void * t322 = gm_l0;
                                                                                                gm_t88rcucg1b7uk t323 = gm_l1;
                                                                                                gm_b16_8 t324 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t322, t323);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_t6j6smj7qoctu t326;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t326 + 0), t324);
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t326 + 16), t325);
                                                                                                gm_b16_8 t327 = gm_f_format_6fdilsr((void *)NULL, cx, NULL, &t326);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t328 = GM_LD(gm_b16_8, ((uint8_t *)&t327));
                                                                                                gm_b0_1 t329 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t320, t321, t328);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                goto gm_lb35;
                                                                                            }
                                                                                            void * t330 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                                            uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                                            uint64_t t332 = gm_l47;
                                                                                            if ((uintptr_t)t332 >= (uintptr_t)(t331)) gm_trap_index((uintptr_t)t332, t331, gm_src7nt72u848oha, 301, 24);
                                                                                            uint8_t t333 = GM_LD(uint8_t, (((uint8_t *)t330) + (uintptr_t)t332 * 1));
                                                                                            if (t333) {
                                                                                                void * t334 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t335 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_tnpifv20irnph t337;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t337 + 0), t336);
                                                                                                gm_b16_8 t338 = gm_f_format_adtncrl((void *)NULL, cx, NULL, t337);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t339 = GM_LD(gm_b16_8, ((uint8_t *)&t338));
                                                                                                gm_b0_1 t340 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t334, t335, t339);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                goto gm_lb35;
                                                                                            }
                                                                                            void * t341 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                            uint64_t t342 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                            uint64_t t343 = gm_l47;
                                                                                            if ((uintptr_t)t343 >= (uintptr_t)(t342)) gm_trap_index((uintptr_t)t343, t342, gm_src7nt72u848oha, 307, 24);
                                                                                            {
                                                                                                {
                                                                                                    uint8_t t344 = (uint8_t)(GM_LD(void *, (((uint8_t *)t341) + (uintptr_t)t343 * 8)) != 0);
                                                                                                    if (t344) {
                                                                                                        goto gm_lb44;
                                                                                                    }
                                                                                                    gm_l74 = ((uint8_t)0);
                                                                                                    goto gm_lb43;
                                                                                                }
gm_lb44:;
                                                                                                {
                                                                                                    gm_l74 = ((uint8_t)1);
                                                                                                    goto gm_lb43;
                                                                                                }
gm_lb45:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 307, 24);
                                                                                            }
gm_lb43:;
                                                                                            uint8_t t345 = gm_l74;
                                                                                            if (t345) {
                                                                                                void * t346 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t347 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_tnpifv20irnph t349;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t349 + 0), t348);
                                                                                                gm_b16_8 t350 = gm_f_format_9tg469g((void *)NULL, cx, NULL, t349);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t351 = GM_LD(gm_b16_8, ((uint8_t *)&t350));
                                                                                                gm_b0_1 t352 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t346, t347, t351);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                            }
                                                                                            {
                                                                                                gm_t88rcucg1b7uk t353 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l41) + 16));
                                                                                                void * t354 = gm_l37;
                                                                                                uint64_t t355 = gm_l40;
                                                                                                if (!((uint64_t)(t355) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 308, 56);
                                                                                                uint32_t t356 = (uint32_t)t355;
                                                                                                gm_tbl8il92l97ut t357;
                                                                                                GM_ST(uint32_t, (uint8_t *)&t357 + 12, 0);
                                                                                                GM_ST(void *, ((uint8_t *)&t357 + 0), t354);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t357 + 8), t356);
                                                                                                gm_tl874t2atnlh3 t358 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_tmun1frmr8p8u t359;
                                                                                                memset(&t359, 0, sizeof t359);
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t359 + 0), ((uint8_t)18ULL));
                                                                                                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t359 + 8), t357);
                                                                                                void * t360 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t353, &t359, t358);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_l48 = t360;
                                                                                            }
                                                                                            void * t361 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                            uint64_t t362 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                            uint64_t t363 = gm_l47;
                                                                                            if ((uintptr_t)t363 >= (uintptr_t)(t362)) gm_trap_index((uintptr_t)t363, t362, gm_src7nt72u848oha, 309, 21);
                                                                                            void * t364 = gm_l0;
                                                                                            void * t365 = gm_l48;
                                                                                            void * t366 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                                                            uint64_t t367 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                                                            uint64_t t368 = gm_l47;
                                                                                            if ((uintptr_t)t368 >= (uintptr_t)(t367)) gm_trap_index((uintptr_t)t368, t367, gm_src7nt72u848oha, 309, 48);
                                                                                            gm_t88rcucg1b7uk t369 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t366) + (uintptr_t)t368 * 40) + 16));
                                                                                            void * t370 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t364, t365, t369);
                                                                                            if (gm_unw.kind) {
                                                                                                goto gm_lad;
                                                                                            }
                                                                                            GM_ST(void *, (((uint8_t *)t361) + (uintptr_t)t363 * 8), t370);
                                                                                            goto gm_lb36;
                                                                                        }
gm_lb37:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 289, 17);
                                                                                    }
gm_lb36:;
                                                                                }
gm_lb35:;
                                                                                uint64_t t371 = gm_l39;
                                                                                uint64_t r372; bool o373 = __builtin_add_overflow(t371, ((uint64_t)1ULL), &r372);
                                                                                uint64_t t374 = r372;
                                                                                gm_l39 = t374;
                                                                            }
                                                                        }
gm_lb33:;
                                                                        goto gm_lb17;
                                                                    }
gm_lb25:;
                                                                }
                                                                {
                                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 253, 9);
                                                                }
                                                            }
gm_lb17:;
                                                        }
                                                        {
                                                            goto gm_lb15;
                                                        }
                                                    }
gm_lb16:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 252, 5);
                                                }
                                            }
gm_lb15:;
                                        }
                                    }
gm_lb14:;
                                }
                                {
                                    uint64_t t375 = gm_l17;
                                    uint64_t r376; bool o377 = __builtin_add_overflow(t375, ((uint64_t)1ULL), &r376);
                                    uint64_t t378 = r376;
                                    gm_l17 = t378;
                                }
                            }
                        }
gm_lb12:;
                    }
                    {
                        gm_l49 = ((uint8_t)0);
                        gm_l51 = ((uint64_t)1ULL);
                        uint64_t t379 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                        uint64_t t380 = (t379 > ((uint64_t)1ULL) ? t379 : ((uint64_t)1ULL));
                        gm_l50 = t380;
                        {
                            for (;;) {
                                uint64_t t381 = gm_l51;
                                uint64_t t382 = gm_l50;
                                uint8_t t383 = (t381 < t382);
                                if (!t383) {
                                    goto gm_lb46;
                                }
                                {
                                    {
                                        {
                                            uint64_t t384 = gm_l51;
                                            gm_l52 = t384;
                                            void * t385 = GM_LD(void *, ((uint8_t *)&F.l14));
                                            uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                            uint64_t t387 = gm_l52;
                                            uint64_t r388; bool o389 = __builtin_sub_overflow(t387, ((uint64_t)1ULL), &r388);
                                            if (o389) gm_trap("integer overflow in `-`", gm_src7nt72u848oha, 318, 20);
                                            uint64_t t390 = r388;
                                            if ((uintptr_t)t390 >= (uintptr_t)(t386)) gm_trap_index((uintptr_t)t390, t386, gm_src7nt72u848oha, 318, 12);
                                            uint64_t t391 = GM_LD(uint64_t, (((uint8_t *)t385) + (uintptr_t)t390 * 8));
                                            void * t392 = GM_LD(void *, ((uint8_t *)&F.l14));
                                            uint64_t t393 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                            uint64_t t394 = gm_l52;
                                            if ((uintptr_t)t394 >= (uintptr_t)(t393)) gm_trap_index((uintptr_t)t394, t393, gm_src7nt72u848oha, 318, 29);
                                            uint64_t t395 = GM_LD(uint64_t, (((uint8_t *)t392) + (uintptr_t)t394 * 8));
                                            uint8_t t396 = (t391 > t395);
                                            if (t396) {
                                                gm_l49 = ((uint8_t)1);
                                            }
                                            goto gm_lb49;
                                        }
gm_lb50:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 317, 5);
                                    }
gm_lb49:;
                                }
gm_lb48:;
                                uint64_t t397 = gm_l51;
                                uint64_t r398; bool o399 = __builtin_add_overflow(t397, ((uint64_t)1ULL), &r398);
                                uint64_t t400 = r398;
                                gm_l51 = t400;
                            }
                        }
gm_lb46:;
                        uint8_t t401 = gm_l49;
                        if (t401) {
                            gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                            gm_l53 = t402;
                            gm_l54 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t403 = gm_l54;
                                    uint64_t t404 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                    uint8_t t405 = (t403 < t404);
                                    if (!t405) {
                                        goto gm_lb51;
                                    }
                                    {
                                        void * t406 = GM_LD(void *, ((uint8_t *)&gm_l53));
                                        uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                        uint64_t t408 = gm_l54;
                                        {
                                            {
                                                uint64_t t409 = GM_LD(uint64_t, (((uint8_t *)t406) + (uintptr_t)t408 * 8));
                                                gm_l55 = t409;
                                                {
                                                    {
                                                        void * t410 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                        uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                        uint64_t t412 = gm_l55;
                                                        if ((uintptr_t)t412 >= (uintptr_t)(t411)) gm_trap_index((uintptr_t)t412, t411, gm_src7nt72u848oha, 322, 22);
                                                        uint8_t t413 = (uint8_t)(GM_LD(void *, (((uint8_t *)t410) + (uintptr_t)t412 * 8)) != 0);
                                                        if (!t413) {
                                                            goto gm_lb57;
                                                        }
                                                        void * t414 = GM_LD(void *, (((uint8_t *)t410) + (uintptr_t)t412 * 8));
                                                        gm_l56 = t414;
                                                        void * t415 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                        uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                        uint64_t t417 = gm_l55;
                                                        if ((uintptr_t)t417 >= (uintptr_t)(t416)) gm_trap_index((uintptr_t)t417, t416, gm_src7nt72u848oha, 322, 33);
                                                        void * t418 = gm_l0;
                                                        void * t419 = gm_l56;
                                                        void * t420 = (void *)((uint8_t *)&F.l9);
                                                        void * t421 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t418, t419, t420);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(void *, (((uint8_t *)t415) + (uintptr_t)t417 * 8), t421);
                                                        goto gm_lb56;
                                                    }
gm_lb57:;
                                                }
gm_lb56:;
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 321, 9);
                                        }
gm_lb54:;
                                    }
gm_lb53:;
                                    uint64_t t422 = gm_l54;
                                    uint64_t r423; bool o424 = __builtin_add_overflow(t422, ((uint64_t)1ULL), &r423);
                                    uint64_t t425 = r423;
                                    gm_l54 = t425;
                                }
                            }
gm_lb51:;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t426;
                        gm_f_list_vp1djv1_2((void *)&t426, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l57 = t426;
                        gm_l59 = ((uint64_t)0ULL);
                        uint64_t t427 = gm_l8;
                        gm_l58 = t427;
                        {
                            for (;;) {
                                uint64_t t428 = gm_l59;
                                uint64_t t429 = gm_l58;
                                uint8_t t430 = (t428 < t429);
                                if (!t430) {
                                    goto gm_lb58;
                                }
                                {
                                    {
                                        {
                                            uint64_t t431 = gm_l59;
                                            gm_l60 = t431;
                                            {
                                                {
                                                    void * t432 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                    uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                    uint64_t t434 = gm_l60;
                                                    if ((uintptr_t)t434 >= (uintptr_t)(t433)) gm_trap_index((uintptr_t)t434, t433, gm_src7nt72u848oha, 327, 18);
                                                    uint8_t t435 = (uint8_t)(GM_LD(void *, (((uint8_t *)t432) + (uintptr_t)t434 * 8)) != 0);
                                                    if (!t435) {
                                                        goto gm_lb64;
                                                    }
                                                    void * t436 = GM_LD(void *, (((uint8_t *)t432) + (uintptr_t)t434 * 8));
                                                    gm_l61 = t436;
                                                    void * t437 = (void *)((uint8_t *)&F.l57);
                                                    void * t438 = gm_l61;
                                                    gm_b0_1 t439 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t437, &(*(gm_th7vjdre624ls *)((uint8_t *)t438)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb60;
                                                }
gm_lb64:;
                                            }
gm_lb63:;
                                            {
                                                {
                                                    void * t440 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t441 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t442 = gm_l60;
                                                    gm_b16_8 t443 = GM_LD(gm_b16_8, (((uint8_t *)t440) + (uintptr_t)t442 * 40));
                                                    gm_b16_8 t444;
                                                    GM_ST(void *, (uint8_t *)&t444, (void *)(gm_sfdbfrv46lihd));
                                                    GM_ST(uintptr_t, (uint8_t *)&t444 + 8, (uintptr_t)(1));
                                                    uint8_t t445 = (gm_eq0iqiubfm7e(((uint8_t *)&t443), ((uint8_t *)&t444)));
                                                    if (!t445) {
                                                        goto gm_lb66;
                                                    }
                                                    void * t446 = gm_l0;
                                                    void * t447 = GM_LD(void *, (((uint8_t *)t446) + 384));
                                                    gm_t88rcucg1b7uk t448 = gm_l1;
                                                    gm_tkn42u7na3t81 t449 = gm_f_bits_struct_ty_l1kjtap(t447, GM_CONV(gm_csguankko4lmhd, t448));
                                                    gm_l76 = t449;
                                                    {
                                                        {
                                                            uint8_t t450 = (uint8_t)((((uint8_t *)&gm_l76))[4] != 0);
                                                            if (t450) {
                                                                goto gm_lb68;
                                                            }
                                                            gm_l75 = ((uint8_t)0);
                                                            goto gm_lb67;
                                                        }
gm_lb68:;
                                                        {
                                                            gm_l75 = ((uint8_t)1);
                                                            goto gm_lb67;
                                                        }
gm_lb69:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 332, 38);
                                                    }
gm_lb67:;
                                                    uint8_t t451 = gm_l75;
                                                    if (!t451) {
                                                        goto gm_lb66;
                                                    }
                                                    void * t452 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t453 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t454 = gm_l60;
                                                    gm_t88rcucg1b7uk t455 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t452) + (uintptr_t)t454 * 40) + 16));
                                                    gm_l62 = t455;
                                                    {
                                                        void * t456 = (void *)((uint8_t *)&F.l57);
                                                        void * t457 = gm_l0;
                                                        void * t458 = GM_LD(void *, (((uint8_t *)t457) + 384));
                                                        void * t459 = (void *)(((uint8_t *)t458) + 8);
                                                        gm_t88rcucg1b7uk t460 = gm_l62;
                                                        gm_t53at80pfdus3 t461;
                                                        gm_f_kind_jcnt4hm((void *)&t461, t459, GM_CONV(gm_csguankko4lmhd, t460));
                                                        uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&t461) + 0));
                                                        uint8_t t463 = (uint8_t)((t462 == ((uint8_t)4ULL)));
                                                        gm_t53at80pfdus3 t464;
                                                        memset(&t464, 0, sizeof t464);
                                                        GM_ST(uint8_t, ((uint8_t *)&t464 + 0), ((uint8_t)4ULL));
                                                        if (t463) {
                                                            gm_t88rcucg1b7uk t465 = gm_l62;
                                                            gm_tl874t2atnlh3 t466 = gm_l3;
                                                            gm_tmun1frmr8p8u t467;
                                                            memset(&t467, 0, sizeof t467);
                                                            GM_ST(uint8_t, ((uint8_t *)&t467 + 0), ((uint8_t)3ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t467 + 8), ((uint8_t)0));
                                                            void * t468 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t465, &t467, t466);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            memmove(((uint8_t *)&gm_l77), ((uint8_t *)t468), 88);
                                                        } else {
                                                            gm_t88rcucg1b7uk t469 = gm_l62;
                                                            gm_tbci5ospk5nnn t470;
                                                            gm_f_zero_s25l990((void *)&t470, (void *)NULL, cx, NULL);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tl874t2atnlh3 t471 = gm_l3;
                                                            gm_tmun1frmr8p8u t472;
                                                            GM_ST(uint8_t, (uint8_t *)&t472 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t472 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t472 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t472 + 56, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t472 + 0), ((uint8_t)0ULL));
                                                            GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t472 + 8), t470);
                                                            void * t473 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t469, &t472, t471);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            memmove(((uint8_t *)&gm_l77), ((uint8_t *)t473), 88);
                                                        }
                                                        gm_b0_1 t474 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t456, &(*(gm_th7vjdre624ls *)((uint8_t *)&gm_l77)));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb60;
                                                }
gm_lb66:;
                                            }
gm_lb65:;
                                            {
                                                {
                                                    void * t475 = gm_l0;
                                                    uint32_t t476 = gm_l4;
                                                    uint64_t t477 = gm_l60;
                                                    void * t478 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t479 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t480 = gm_l60;
                                                    gm_t88rcucg1b7uk t481 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t478) + (uintptr_t)t480 * 40) + 16));
                                                    void * t482 = gm_f_field_default_4ssmakm((void *)NULL, cx, NULL, t475, t476, t477, t481);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l78 = t482;
                                                    uint8_t t483 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l78)) != 0);
                                                    if (!t483) {
                                                        goto gm_lb71;
                                                    }
                                                    void * t484 = GM_LD(void *, ((uint8_t *)&gm_l78));
                                                    gm_l63 = t484;
                                                    void * t485 = (void *)((uint8_t *)&F.l57);
                                                    void * t486 = gm_l63;
                                                    gm_b0_1 t487 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t485, &(*(gm_th7vjdre624ls *)((uint8_t *)t486)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb70;
                                                }
gm_lb71:;
                                                uint8_t t488 = gm_l15;
                                                uint8_t t489 = (uint8_t)!t488;
                                                if (t489) {
                                                    void * t490 = gm_l0;
                                                    gm_tl874t2atnlh3 t491 = gm_l3;
                                                    void * t492 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t493 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t494 = gm_l60;
                                                    gm_b16_8 t495 = GM_LD(gm_b16_8, (((uint8_t *)t492) + (uintptr_t)t494 * 40));
                                                    gm_tnpifv20irnph t496;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t496 + 0), t495);
                                                    gm_b16_8 t497 = gm_f_format_843cvhd((void *)NULL, cx, NULL, t496);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t498 = GM_LD(gm_b16_8, ((uint8_t *)&t497));
                                                    gm_b0_1 t499 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t490, t491, t498);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t500 = (void *)((uint8_t *)&F.l57);
                                                void * t501 = gm_l0;
                                                void * t502 = GM_LD(void *, (((uint8_t *)t501) + 384));
                                                gm_tl874t2atnlh3 t503 = gm_l3;
                                                void * t504 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t502, t503);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t505 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t500, &(*(gm_th7vjdre624ls *)((uint8_t *)t504)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb70:;
                                            goto gm_lb61;
                                        }
gm_lb62:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 326, 5);
                                    }
gm_lb61:;
                                }
gm_lb60:;
                                uint64_t t506 = gm_l59;
                                uint64_t r507; bool o508 = __builtin_add_overflow(t506, ((uint64_t)1ULL), &r507);
                                uint64_t t509 = r507;
                                gm_l59 = t509;
                            }
                        }
gm_lb58:;
                    }
                    {
                        gm_t88rcucg1b7uk t510 = gm_l1;
                        gm_b16_8 t511 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
                        gm_tl874t2atnlh3 t512 = gm_l3;
                        gm_tmun1frmr8p8u t513;
                        memset(&t513, 0, sizeof t513);
                        GM_ST(uint8_t, ((uint8_t *)&t513 + 0), ((uint8_t)34ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t513 + 8), t511);
                        void * t514 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t510, &t513, t512);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l64 = t514;
                        uint64_t t515 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        uint8_t t516 = ((t515 == ((uint64_t)0ULL)));
                        if (t516) {
                            void * t517 = gm_l64;
                            F.ret = t517;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t518 = gm_l1;
                        gm_b16_8 t519 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        void * t520 = gm_l64;
                        gm_tl874t2atnlh3 t521 = gm_l3;
                        void * t522 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t518, t519, t520, t521);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t522;
                        goto gm_fret;
                        gm_l65 = ((void *)0);
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                void * t523 = gm_l0;
                void * t524 = GM_LD(void *, (((uint8_t *)t523) + 384));
                gm_tl874t2atnlh3 t525 = gm_l3;
                void * t526 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t524, t525);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t526;
                goto gm_fret;
                gm_l65 = ((void *)0);
            }
        }
gm_lb1:;
    }
    {
        void * t527 = gm_l65;
        F.ret = t527;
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
__attribute__((aligned(4))) void * gm_f_construct_tuple_6ee5ejf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_construct_tuple_6ee5ejf F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* elems */
    gm_b16_8 gm_l3; /* names */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* next */
    uint8_t gm_l10; /* spreading */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint8_t gm_l15; /* spread_failed */
    void * gm_l17; /* v */
    gm_t88rcucg1b7uk gm_l18; /* vt */
    gm_tnnjeerolos0a gm_l19; /* kind */
    gm_th2lqbo77pvsc gm_l20; /* what */
    gm_b16_8 gm_l21; /* w */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_t08olq97rscn3 gm_l27; /* n */
    uint64_t gm_l29; /* i */
    gm_b16_8 gm_l31; /* ps */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_tpouv9r7lrri2 gm_l34; /* p */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l38; /* i */
    gm_b16_8 gm_l39; /* n */
    void * gm_l40; /* v */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* i */
    void * gm_l45; /* v */
    void * gm_l46; /* agg */
    GM_STACK_CHECK(&F, 3500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l47;
    gm_t53at80pfdus3 gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tf5srh4mp4b3i gm_l50;
    gm_th2lqbo77pvsc gm_l51;
    uint64_t gm_l52;
    gm_tf5srh4mp4b3i gm_l53;
    uint8_t gm_l54;
    void * gm_l55;
    {
        gm_trqfvmjtt4sij t54;
        gm_f_list_pmp06kq((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t54;
        gm_b16_8 t55 = gm_l2;
        gm_l7 = t55;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t56 = gm_l8;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb1;
                }
                {
                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t61 = gm_l8;
                    {
                        {
                            void * t62 = (void *)((uint8_t *)&F.l6);
                            gm_b0_1 t63 = gm_f_push_r2k6rjf((void *)NULL, cx, NULL, t62, ((void *)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 84, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t64 = gm_l8;
                uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                uint64_t t67 = r65;
                gm_l8 = t67;
            }
        }
gm_lb1:;
        gm_l9 = ((uint64_t)0ULL);
        gm_l10 = ((uint8_t)0);
        gm_b16_8 t68 = gm_l4;
        gm_l11 = t68;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t69 = gm_l12;
                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t71 = (t69 < t70);
                if (!t71) {
                    goto gm_lb6;
                }
                {
                    void * t72 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t74 = gm_l12;
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t72) + (uintptr_t)t74 * 152), 152);
                            {
                                {
                                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)2ULL));
                                    if (!t76) {
                                        goto gm_lb12;
                                    }
                                    gm_l47 = ((uint8_t)1);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    gm_l47 = ((uint8_t)0);
                                    goto gm_lb11;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 89, 12);
                            }
gm_lb11:;
                            uint8_t t77 = gm_l47;
                            if (t77) {
                                gm_l10 = ((uint8_t)1);
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 88, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t78 = gm_l12;
                uint64_t r79; bool o80 = __builtin_add_overflow(t78, ((uint64_t)1ULL), &r79);
                uint64_t t81 = r79;
                gm_l12 = t81;
            }
        }
gm_lb6:;
        gm_trqfvmjtt4sij t82;
        gm_f_list_ir0h3tc_2((void *)&t82, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t82;
        gm_l15 = ((uint8_t)0);
    }
    {
        {
            {
                uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t84 = ((t83 == ((uint64_t)1ULL)));
                if (!t84) {
                    goto gm_lb15;
                }
                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t86 = (!(t85 == ((uint64_t)1ULL)));
                if (!t86) {
                    goto gm_lb15;
                }
                {
                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t88, gm_src7nt72u848oha, 96, 67);
                    uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t87) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)0ULL));
                    if (!t90) {
                        goto gm_lb15;
                    }
                    memmove(((uint8_t *)&F.l16), ((((uint8_t *)t87) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                }
                void * t91 = gm_l0;
                void * t92 = (void *)((uint8_t *)&F.l16);
                gm_tkn42u7na3t81 t93;
                memset(&t93, 0, sizeof t93);
                void * t94 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t91, t92, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l17 = t94;
                void * t95 = gm_l0;
                void * t96 = (void *)(((uint8_t *)t95) + 440);
                void * t97 = gm_l0;
                void * t98 = GM_LD(void *, (((uint8_t *)t97) + 384));
                void * t99 = gm_l17;
                gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t99));
                gm_t88rcucg1b7uk t101 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t96, t98, t100);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t101;
                {
                    void * t102 = gm_l0;
                    void * t103 = GM_LD(void *, (((uint8_t *)t102) + 384));
                    void * t104 = (void *)(((uint8_t *)t103) + 8);
                    gm_t88rcucg1b7uk t105 = gm_l18;
                    gm_f_kind_jcnt4hm((void *)&gm_l48, t104, GM_CONV(gm_csguankko4lmhd, t105));
                }
                {
                    {
                        uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)12ULL));
                        if (!t107) {
                            goto gm_lb17;
                        }
                        gm_b16_8 t108;
                        GM_ST(void *, (uint8_t *)&t108, (void *)(gm_sto8li44rv2ou));
                        GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(7));
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l20), t108);
                        ((uint8_t *)&gm_l20)[16] = 1;
                        goto gm_lb16;
                    }
gm_lb17:;
                    {
                        uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                        uint8_t t110 = (uint8_t)(t109 == ((uint8_t)11ULL));
                        if (!t110) {
                            goto gm_lb18;
                        }
                        gm_tnnjeerolos0a t111 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l48) + 8) + 12));
                        gm_l19 = t111;
                        gm_tnnjeerolos0a t112 = gm_l19;
                        gm_tnnjeerolos0a t113;
                        GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)0ULL));
                        gm_tnnjeerolos0a t114;
                        GM_ST(uint8_t, (uint8_t *)&t114 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t114 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t114 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)2ULL));
                        gm_tcf2f71ra2nps t115;
                        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t115 + 0), t113);
                        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t115 + 8), t114);
                        uint8_t t116 = 0;
                        if (gm_eqb2ul45tidi(((uint8_t *)&t115) + 0, ((uint8_t *)&t112))) t116 = 1;
                        if (gm_eqb2ul45tidi(((uint8_t *)&t115) + 8, ((uint8_t *)&t112))) t116 = 1;
                        uint8_t t117 = (uint8_t)(t116);
                        if (t117) {
                            gm_b16_8 t118;
                            GM_ST(void *, (uint8_t *)&t118, (void *)(gm_srrqh3pev0igg));
                            GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&gm_l49 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l49 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l49 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l49), t118);
                            ((uint8_t *)&gm_l49)[16] = 1;
                        } else {
                            memset(&gm_l49, 0, sizeof gm_l49);
                        }
                        memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l49), 24);
                        goto gm_lb16;
                    }
gm_lb18:;
                    {
                        memset(&gm_l20, 0, sizeof gm_l20);
                        goto gm_lb16;
                    }
gm_lb19:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 99, 25);
                }
gm_lb16:;
                {
                    {
                        uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                        if (!t119) {
                            goto gm_lb21;
                        }
                        gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                        gm_l21 = t120;
                        void * t121 = gm_l0;
                        gm_tl874t2atnlh3 t122 = gm_l5;
                        void * t123 = gm_l0;
                        gm_t88rcucg1b7uk t124 = gm_l1;
                        gm_b16_8 t125 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t123, t124);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t126 = gm_l21;
                        void * t127 = gm_l0;
                        gm_t88rcucg1b7uk t128 = gm_l1;
                        gm_b16_8 t129 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t127, t128);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t130;
                        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t125);
                        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 16), t126);
                        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 32), t129);
                        gm_b16_8 t131 = gm_f_format_6nmb3uf((void *)NULL, cx, NULL, &t130);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
                        gm_b0_1 t133 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t121, t122, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t134 = gm_l0;
                        void * t135 = GM_LD(void *, (((uint8_t *)t134) + 384));
                        gm_tl874t2atnlh3 t136 = gm_l5;
                        void * t137 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t135, t136);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t137;
                        goto gm_fret;
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t139 = (t138 > ((uint64_t)0ULL));
                if (t139) {
                    void * t140 = GM_LD(void *, ((uint8_t *)&F.l6));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t141)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t141, gm_src7nt72u848oha, 109, 13);
                    void * t142 = gm_l0;
                    void * t143 = gm_l17;
                    void * t144 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_t88rcucg1b7uk t146 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t144) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t147 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t142, t143, t146);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(void *, (((uint8_t *)t140) + (uintptr_t)((uint64_t)0ULL) * 8), t147);
                    gm_l9 = ((uint64_t)1ULL);
                }
                goto gm_lb14;
            }
gm_lb15:;
        }
gm_lb14:;
    }
    {
        void * t148 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t150 = gm_l9;
        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t152 = (t150 < t151 ? t150 : t151);
        uint64_t t153 = (uintptr_t)t152;
        uint64_t t154 = (uintptr_t)t149;
        if (t153 > t154 || t154 > (uintptr_t)t149) gm_trap_slice(t153, t154, t149, gm_src7nt72u848oha, 113, 16);
        uint64_t t155 = ((uintptr_t)t149) - (uintptr_t)t152;
        gm_b16_8 t156;
        GM_ST(void *, (uint8_t *)&t156, (void *)(((uint8_t *)t148 + (uintptr_t)t152 * 152)));
        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(t155));
        gm_l22 = t156;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t157 = gm_l23;
                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t159 = (t157 < t158);
                    if (!t159) {
                        goto gm_lb22;
                    }
                    {
                        {
                            void * t160 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t162 = gm_l23;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l24), (((uint8_t *)t160) + (uintptr_t)t162 * 152), 152);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t163;
                                        gm_f_list_5kthfl8((void *)&t163, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l25 = t163;
                                    }
                                    {
                                        {
                                            uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t165 = (uint8_t)(t164 == ((uint8_t)0ULL));
                                            if (!t165) {
                                                goto gm_lb28;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l26), (((uint8_t *)&F.l24) + 8), 96);
                                            }
                                            uint64_t t166 = gm_l9;
                                            uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                            uint8_t t168 = (t166 >= t167);
                                            if (t168) {
                                                void * t169 = gm_l0;
                                                gm_tl874t2atnlh3 t170 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 80));
                                                void * t171 = gm_l0;
                                                gm_t88rcucg1b7uk t172 = gm_l1;
                                                gm_b16_8 t173 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t171, t172);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tnpifv20irnph t174;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t174 + 0), t173);
                                                gm_b16_8 t175 = gm_f_format_bm4rhr0((void *)NULL, cx, NULL, t174);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                                                gm_b0_1 t177 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t169, t170, t176);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t178 = (void *)((uint8_t *)&F.l25);
                                                gm_th2lqbo77pvsc t179;
                                                memset(&t179, 0, sizeof t179);
                                                void * t180 = gm_l0;
                                                void * t181 = (void *)((uint8_t *)&F.l26);
                                                void * t182 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t184 = gm_l9;
                                                gm_t88rcucg1b7uk t185 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t182) + (uintptr_t)t184 * 4));
                                                void * t186 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t180, t181, t185);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t187 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 80));
                                                gm_tm7a6rksvs6n5 t188;
                                                GM_ST(uint32_t, (uint8_t *)&t188 + 44, 0);
                                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t188 + 0), t179);
                                                GM_ST(void *, ((uint8_t *)&t188 + 24), t186);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t188 + 32), t187);
                                                gm_b0_1 t189 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t178, &t188);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        {
                                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t191 = (uint8_t)(t190 == ((uint8_t)1ULL));
                                            if (!t191) {
                                                goto gm_lb29;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l27), (((uint8_t *)&F.l24) + 8), 32);
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l28), ((((uint8_t *)&F.l24) + 8) + 32), 96);
                                            }
                                            gm_b16_8 t192 = gm_l3;
                                            gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                            gm_tf5srh4mp4b3i t194 = gm_f_index_of_o9r57ha(t192, t193);
                                            gm_l50 = t194;
                                            uint8_t t195 = (uint8_t)((((uint8_t *)&gm_l50))[8] != 0);
                                            if (t195) {
                                                uint64_t t196 = GM_LD(uint64_t, ((uint8_t *)&gm_l50));
                                                gm_l29 = t196;
                                            } else {
                                                void * t197 = gm_l0;
                                                gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                void * t199 = gm_l0;
                                                gm_t88rcucg1b7uk t200 = gm_l1;
                                                gm_b16_8 t201 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t199, t200);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                gm_t6j6smj7qoctu t203;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t203 + 0), t201);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t203 + 16), t202);
                                                gm_b16_8 t204 = gm_f_format_3tnlp8q((void *)NULL, cx, NULL, &t203);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&t204));
                                                gm_b0_1 t206 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t197, t198, t205);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t207 = (void *)((uint8_t *)&F.l25);
                                                gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                gm_th2lqbo77pvsc t209;
                                                GM_ST(uint8_t, (uint8_t *)&t209 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t209 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t209 + 20, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t209), t208);
                                                ((uint8_t *)&t209)[16] = 1;
                                                void * t210 = gm_l0;
                                                void * t211 = (void *)((uint8_t *)&F.l28);
                                                void * t212 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t214 = gm_l29;
                                                if ((uintptr_t)t214 >= (uintptr_t)(t213)) gm_trap_index((uintptr_t)t214, t213, gm_src7nt72u848oha, 128, 78);
                                                gm_t88rcucg1b7uk t215 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t212) + (uintptr_t)t214 * 4));
                                                void * t216 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t210, t211, t215);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t217 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                gm_tm7a6rksvs6n5 t218;
                                                GM_ST(uint32_t, (uint8_t *)&t218 + 44, 0);
                                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t218 + 0), t209);
                                                GM_ST(void *, ((uint8_t *)&t218 + 24), t216);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t218 + 32), t217);
                                                gm_b0_1 t219 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t207, &t218);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb29:;
                                        {
                                            uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t221 = (uint8_t)(t220 == ((uint8_t)2ULL));
                                            if (!t221) {
                                                goto gm_lb30;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l30), (((uint8_t *)&F.l24) + 8), 96);
                                            }
                                            {
                                                void * t222 = gm_l0;
                                                void * t223 = (void *)((uint8_t *)&F.l30);
                                                void * t224 = (void *)((uint8_t *)&F.l14);
                                                gm_f_spread_parts_e62q2l2((void *)&gm_l51, (void *)NULL, cx, NULL, t222, t223, t224);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t225 = (uint8_t)((((uint8_t *)&gm_l51))[16] != 0);
                                            if (t225) {
                                                gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                                gm_l31 = t226;
                                            } else {
                                                gm_l15 = ((uint8_t)1);
                                                goto gm_lb24;
                                            }
                                            gm_b16_8 t227 = gm_l31;
                                            gm_l32 = t227;
                                            gm_l33 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t228 = gm_l33;
                                                    uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                    uint8_t t230 = (t228 < t229);
                                                    if (!t230) {
                                                        goto gm_lb31;
                                                    }
                                                    {
                                                        void * t231 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                                        uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                        uint64_t t233 = gm_l33;
                                                        {
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&gm_l34), (((uint8_t *)t231) + (uintptr_t)t233 * 32), 32);
                                                                }
                                                                {
                                                                    void * t234 = (void *)((uint8_t *)&F.l25);
                                                                    void * t235 = GM_LD(void *, (((uint8_t *)&gm_l34) + 24));
                                                                    gm_tl874t2atnlh3 t236 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l30) + 80));
                                                                    gm_th2lqbo77pvsc t237 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                                                                    gm_tm7a6rksvs6n5 t238;
                                                                    GM_ST(uint32_t, (uint8_t *)&t238 + 44, 0);
                                                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t238 + 0), t237);
                                                                    GM_ST(void *, ((uint8_t *)&t238 + 24), t235);
                                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t238 + 32), t236);
                                                                    gm_b0_1 t239 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t234, &t238);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 135, 17);
                                                        }
gm_lb34:;
                                                    }
gm_lb33:;
                                                    uint64_t t240 = gm_l33;
                                                    uint64_t r241; bool o242 = __builtin_add_overflow(t240, ((uint64_t)1ULL), &r241);
                                                    uint64_t t243 = r241;
                                                    gm_l33 = t243;
                                                }
                                            }
gm_lb31:;
                                            goto gm_lb27;
                                        }
gm_lb30:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 115, 9);
                                    }
gm_lb27:;
                                    gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                    gm_l35 = t244;
                                    gm_l36 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t245 = gm_l36;
                                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                            uint8_t t247 = (t245 < t246);
                                            if (!t247) {
                                                goto gm_lb36;
                                            }
                                            {
                                                void * t248 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                uint64_t t250 = gm_l36;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l37), (((uint8_t *)t248) + (uintptr_t)t250 * 48), 48);
                                                        gm_l38 = ((uint64_t)0ULL);
                                                        {
                                                            {
                                                                uint8_t t251 = (uint8_t)((((uint8_t *)&F.l37))[16] != 0);
                                                                if (!t251) {
                                                                    goto gm_lb42;
                                                                }
                                                                gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                                                                gm_l39 = t252;
                                                                gm_b16_8 t253 = gm_l3;
                                                                gm_b16_8 t254 = gm_l39;
                                                                gm_tf5srh4mp4b3i t255 = gm_f_index_of_o9r57ha(t253, t254);
                                                                gm_l53 = t255;
                                                                uint8_t t256 = (uint8_t)((((uint8_t *)&gm_l53))[8] != 0);
                                                                if (t256) {
                                                                    uint64_t t257 = GM_LD(uint64_t, ((uint8_t *)&gm_l53));
                                                                    gm_l52 = t257;
                                                                } else {
                                                                    void * t258 = gm_l0;
                                                                    gm_tl874t2atnlh3 t259 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                                    void * t260 = gm_l0;
                                                                    gm_t88rcucg1b7uk t261 = gm_l1;
                                                                    gm_b16_8 t262 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t260, t261);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t263 = gm_l39;
                                                                    gm_t6j6smj7qoctu t264;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t264 + 0), t262);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t264 + 16), t263);
                                                                    gm_b16_8 t265 = gm_f_format_3tnlp8q((void *)NULL, cx, NULL, &t264);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                                                                    gm_b0_1 t267 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t258, t259, t266);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb38;
                                                                }
                                                                uint64_t t268 = gm_l52;
                                                                gm_l38 = t268;
                                                                goto gm_lb41;
                                                            }
gm_lb42:;
                                                            uint64_t t269 = gm_l9;
                                                            uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint8_t t271 = (t269 >= t270);
                                                            if (t271) {
                                                                void * t272 = gm_l0;
                                                                gm_tl874t2atnlh3 t273 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                                void * t274 = gm_l0;
                                                                gm_t88rcucg1b7uk t275 = gm_l1;
                                                                gm_b16_8 t276 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t274, t275);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_tnpifv20irnph t277;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t277 + 0), t276);
                                                                gm_b16_8 t278 = gm_f_format_bm4rhr0((void *)NULL, cx, NULL, t277);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&t278));
                                                                gm_b0_1 t280 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t272, t273, t279);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb36;
                                                            }
                                                            uint64_t t281 = gm_l9;
                                                            gm_l38 = t281;
                                                            uint64_t t282 = gm_l9;
                                                            uint64_t r283; bool o284 = __builtin_add_overflow(t282, ((uint64_t)1ULL), &r283);
                                                            if (o284) gm_trap("integer overflow in `+`", gm_src7nt72u848oha, 151, 17);
                                                            uint64_t t285 = r283;
                                                            gm_l9 = t285;
                                                        }
gm_lb41:;
                                                        void * t286 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                        uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                        uint64_t t288 = gm_l38;
                                                        if ((uintptr_t)t288 >= (uintptr_t)(t287)) gm_trap_index((uintptr_t)t288, t287, gm_src7nt72u848oha, 153, 16);
                                                        {
                                                            {
                                                                uint8_t t289 = (uint8_t)(GM_LD(void *, (((uint8_t *)t286) + (uintptr_t)t288 * 8)) != 0);
                                                                if (t289) {
                                                                    goto gm_lb44;
                                                                }
                                                                gm_l54 = ((uint8_t)0);
                                                                goto gm_lb43;
                                                            }
gm_lb44:;
                                                            {
                                                                gm_l54 = ((uint8_t)1);
                                                                goto gm_lb43;
                                                            }
gm_lb45:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 153, 16);
                                                        }
gm_lb43:;
                                                        uint8_t t290 = gm_l54;
                                                        if (t290) {
                                                            void * t291 = gm_l0;
                                                            gm_tl874t2atnlh3 t292 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                            uint64_t t293 = gm_l38;
                                                            void * t294 = gm_l0;
                                                            gm_t88rcucg1b7uk t295 = gm_l1;
                                                            gm_b16_8 t296 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t294, t295);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tf1bjg81u0glv t297;
                                                            GM_ST(uint64_t, ((uint8_t *)&t297 + 0), t293);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t297 + 8), t296);
                                                            gm_b16_8 t298 = gm_f_format_t8pf89n((void *)NULL, cx, NULL, &t297);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                                                            gm_b0_1 t300 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t291, t292, t299);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t301 = gm_l0;
                                                        void * t302 = GM_LD(void *, (((uint8_t *)&F.l37) + 24));
                                                        void * t303 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t305 = gm_l38;
                                                        if ((uintptr_t)t305 >= (uintptr_t)(t304)) gm_trap_index((uintptr_t)t305, t304, gm_src7nt72u848oha, 154, 40);
                                                        gm_t88rcucg1b7uk t306 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t303) + (uintptr_t)t305 * 4));
                                                        void * t307 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t301, t302, t306);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l40 = t307;
                                                        void * t308 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                        uint64_t t309 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                        uint64_t t310 = gm_l38;
                                                        if ((uintptr_t)t310 >= (uintptr_t)(t309)) gm_trap_index((uintptr_t)t310, t309, gm_src7nt72u848oha, 155, 13);
                                                        uint8_t t311 = gm_l10;
                                                        if (t311) {
                                                            void * t312 = gm_l0;
                                                            void * t313 = gm_l40;
                                                            void * t314 = (void *)((uint8_t *)&F.l14);
                                                            void * t315 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t312, t313, t314);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l55 = t315;
                                                        } else {
                                                            void * t316 = gm_l40;
                                                            gm_l55 = t316;
                                                        }
                                                        void * t317 = gm_l55;
                                                        GM_ST(void *, (((uint8_t *)t308) + (uintptr_t)t310 * 8), t317);
                                                        goto gm_lb39;
                                                    }
gm_lb40:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 138, 9);
                                                }
gm_lb39:;
                                            }
gm_lb38:;
                                            uint64_t t318 = gm_l36;
                                            uint64_t r319; bool o320 = __builtin_add_overflow(t318, ((uint64_t)1ULL), &r319);
                                            uint64_t t321 = r319;
                                            gm_l36 = t321;
                                        }
                                    }
gm_lb36:;
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 113, 5);
                            }
gm_lb25:;
                        }
                    }
gm_lb24:;
                }
                {
                    uint64_t t322 = gm_l23;
                    uint64_t r323; bool o324 = __builtin_add_overflow(t322, ((uint64_t)1ULL), &r323);
                    uint64_t t325 = r323;
                    gm_l23 = t325;
                }
            }
        }
gm_lb22:;
    }
    {
        gm_trqfvmjtt4sij t326;
        gm_f_list_vp1djv1_2((void *)&t326, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t326;
        gm_l43 = ((uint64_t)0ULL);
        uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l42 = t327;
        {
            for (;;) {
                uint64_t t328 = gm_l43;
                uint64_t t329 = gm_l42;
                uint8_t t330 = (t328 < t329);
                if (!t330) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t331 = gm_l43;
                            gm_l44 = t331;
                            {
                                {
                                    void * t332 = GM_LD(void *, ((uint8_t *)&F.l6));
                                    uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                    uint64_t t334 = gm_l44;
                                    if ((uintptr_t)t334 >= (uintptr_t)(t333)) gm_trap_index((uintptr_t)t334, t333, gm_src7nt72u848oha, 160, 18);
                                    uint8_t t335 = (uint8_t)(GM_LD(void *, (((uint8_t *)t332) + (uintptr_t)t334 * 8)) != 0);
                                    if (!t335) {
                                        goto gm_lb52;
                                    }
                                    void * t336 = GM_LD(void *, (((uint8_t *)t332) + (uintptr_t)t334 * 8));
                                    gm_l45 = t336;
                                    void * t337 = (void *)((uint8_t *)&F.l41);
                                    void * t338 = gm_l45;
                                    gm_b0_1 t339 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t337, &(*(gm_th7vjdre624ls *)((uint8_t *)t338)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb51;
                                }
gm_lb52:;
                                uint8_t t340 = gm_l15;
                                uint8_t t341 = (uint8_t)!t340;
                                if (t341) {
                                    void * t342 = gm_l0;
                                    gm_tl874t2atnlh3 t343 = gm_l5;
                                    uint64_t t344 = gm_l44;
                                    void * t345 = gm_l0;
                                    gm_t88rcucg1b7uk t346 = gm_l1;
                                    gm_b16_8 t347 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t345, t346);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tf1bjg81u0glv t348;
                                    GM_ST(uint64_t, ((uint8_t *)&t348 + 0), t344);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t348 + 8), t347);
                                    gm_b16_8 t349 = gm_f_format_j4le8o0((void *)NULL, cx, NULL, &t348);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t350 = GM_LD(gm_b16_8, ((uint8_t *)&t349));
                                    gm_b0_1 t351 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t342, t343, t350);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t352 = (void *)((uint8_t *)&F.l41);
                                void * t353 = gm_l0;
                                void * t354 = GM_LD(void *, (((uint8_t *)t353) + 384));
                                gm_tl874t2atnlh3 t355 = gm_l5;
                                void * t356 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t354, t355);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t357 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t352, &(*(gm_th7vjdre624ls *)((uint8_t *)t356)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb51:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 159, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t358 = gm_l43;
                uint64_t r359; bool o360 = __builtin_add_overflow(t358, ((uint64_t)1ULL), &r359);
                uint64_t t361 = r359;
                gm_l43 = t361;
            }
        }
gm_lb46:;
        gm_t88rcucg1b7uk t362 = gm_l1;
        gm_b16_8 t363 = GM_LD(gm_b16_8, ((uint8_t *)&F.l41));
        gm_tl874t2atnlh3 t364 = gm_l5;
        gm_tmun1frmr8p8u t365;
        memset(&t365, 0, sizeof t365);
        GM_ST(uint8_t, ((uint8_t *)&t365 + 0), ((uint8_t)34ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 8), t363);
        void * t366 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t362, &t365, t364);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l46 = t366;
        uint64_t t367 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
        uint8_t t368 = ((t367 == ((uint64_t)0ULL)));
        if (t368) {
            void * t369 = gm_l46;
            F.ret = t369;
            goto gm_fret;
        }
    }
    {
        gm_t88rcucg1b7uk t370 = gm_l1;
        gm_b16_8 t371 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        void * t372 = gm_l46;
        gm_tl874t2atnlh3 t373 = gm_l5;
        void * t374 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t370, t371, t372, t373);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t374;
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
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_construct_variant_o6is81c F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* u */
    gm_t08olq97rscn3 gm_l2; /* name */
    gm_th2lqbo77pvsc gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_tep2drsl9408b gm_l5; /* vs */
    gm_tf5srh4mp4b3i gm_l6; /* idx */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint64_t gm_l11; /* i */
    gm_tkn42u7na3t81 gm_l12; /* payload_ty */
    void * gm_l13; /* payload */
    gm_t88rcucg1b7uk gm_l14; /* pt */
    gm_b16_8 gm_l15; /* a */
    gm_b16_8 gm_l16; /* elems */
    gm_b16_8 gm_l17; /* names */
    GM_STACK_CHECK(&F, 2026u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    gm_tdlpv0q69lov1 gm_l19;
    gm_t3l8idb2m6c1r gm_l20;
    gm_t53at80pfdus3 gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        gm_t88rcucg1b7uk t24 = gm_l1;
        gm_f_union_variants_a7khaqp((void *)&gm_l19, t23, GM_CONV(gm_csguankko4lmhd, t24));
        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l19))[24] != 0);
        if (t25) {
            memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l19), 24);
        } else {
            void * t26 = gm_l0;
            gm_tl874t2atnlh3 t27 = gm_l4;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            void * t29 = gm_l0;
            gm_t88rcucg1b7uk t30 = gm_l1;
            gm_b16_8 t31 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t32;
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t28);
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 16), t31);
            gm_b16_8 t33 = gm_f_format_56u2kan((void *)NULL, cx, NULL, &t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
            gm_b0_1 t35 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t26, t27, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
            gm_tl874t2atnlh3 t38 = gm_l4;
            void * t39 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t39;
            goto gm_fret;
        }
        gm_tf5srh4mp4b3i t40;
        memset(&t40, 0, sizeof t40);
        gm_l6 = t40;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_l7 = t42;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t43 = gm_l8;
                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t45 = (t43 < t44);
                if (!t45) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t46 = gm_l8;
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t49 = gm_l8;
                        gm_tckdobunaulee t50 = GM_LD(gm_tckdobunaulee, (((uint8_t *)t47) + (uintptr_t)t49 * 72));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l20 + 0), t46);
                        GM_ST(gm_tckdobunaulee, ((uint8_t *)&gm_l20 + 8), t50);
                    }
                    {
                        {
                            uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                            gm_l9 = t51;
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l20) + 8), 72);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                            uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                            if (t54) {
                                uint64_t t55 = gm_l9;
                                gm_tf5srh4mp4b3i t56;
                                GM_ST(uint8_t, (uint8_t *)&t56 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t56 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t56 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t56), t55);
                                ((uint8_t *)&t56)[8] = 1;
                                gm_l6 = t56;
                                goto gm_lb1;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 24, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t57 = gm_l8;
                uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                uint64_t t60 = r58;
                gm_l8 = t60;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
        if (t61) {
            uint64_t t62 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
            gm_l11 = t62;
        } else {
            void * t63 = gm_l0;
            gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
            void * t65 = gm_l0;
            gm_t88rcucg1b7uk t66 = gm_l1;
            gm_b16_8 t67 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_t6j6smj7qoctu t69;
            GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
            GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
            gm_b16_8 t70 = gm_f_format_l002mid((void *)NULL, cx, NULL, &t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
            gm_b0_1 t72 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t63, t64, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t73 = gm_l0;
            void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
            gm_tl874t2atnlh3 t75 = gm_l4;
            void * t76 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t74, t75);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t76;
            goto gm_fret;
        }
        void * t77 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t79 = gm_l11;
        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_src7nt72u848oha, 34, 19);
        gm_tkn42u7na3t81 t80 = GM_LD(gm_tkn42u7na3t81, ((((uint8_t *)t77) + (uintptr_t)t79 * 72) + 16));
        gm_l12 = t80;
        gm_l13 = ((void *)0);
        {
            {
                uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                if (!t81) {
                    goto gm_lb7;
                }
                gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                gm_l14 = t82;
                uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                if (t83) {
                    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_l15 = t84;
                } else {
                    void * t85 = gm_l0;
                    gm_tl874t2atnlh3 t86 = gm_l4;
                    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_t6j6smj7qoctu t89;
                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t87);
                    GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t88);
                    gm_b16_8 t90 = gm_f_format_9i81nmj((void *)NULL, cx, NULL, &t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                    gm_b0_1 t92 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t85, t86, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t93 = gm_l0;
                    void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                    gm_tl874t2atnlh3 t95 = gm_l4;
                    void * t96 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t96;
                    goto gm_fret;
                }
                {
                    {
                        void * t97 = gm_l0;
                        void * t98 = GM_LD(void *, (((uint8_t *)t97) + 384));
                        void * t99 = (void *)(((uint8_t *)t98) + 8);
                        gm_t88rcucg1b7uk t100 = gm_l14;
                        gm_f_kind_jcnt4hm((void *)&gm_l21, t99, GM_CONV(gm_csguankko4lmhd, t100));
                        uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                        uint8_t t102 = (uint8_t)(t101 == ((uint8_t)12ULL));
                        if (!t102) {
                            goto gm_lb9;
                        }
                        gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
                        gm_l16 = t103;
                        gm_b16_8 t104 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l21) + 8) + 16));
                        gm_l17 = t104;
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t106 = (!(t105 == ((uint64_t)1ULL)));
                        if (t106) {
                            gm_l23 = ((uint8_t)1);
                        } else {
                            uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t108 = (!(t107 == ((uint64_t)1ULL)));
                            gm_l23 = t108;
                        }
                        uint8_t t109 = gm_l23;
                        if (t109) {
                            gm_l22 = ((uint8_t)1);
                        } else {
                            void * t110 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t111, gm_src7nt72u848oha, 43, 56);
                            {
                                {
                                    uint8_t t112 = GM_LD(uint8_t, ((((uint8_t *)t110) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)1ULL));
                                    if (!t113) {
                                        goto gm_lb11;
                                    }
                                    gm_l24 = ((uint8_t)1);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    gm_l24 = ((uint8_t)0);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 43, 56);
                            }
gm_lb10:;
                            uint8_t t114 = gm_l24;
                            gm_l22 = t114;
                        }
                        uint8_t t115 = gm_l22;
                        if (t115) {
                            void * t116 = gm_l0;
                            gm_t88rcucg1b7uk t117 = gm_l14;
                            gm_b16_8 t118 = gm_l16;
                            gm_b16_8 t119 = gm_l17;
                            gm_b16_8 t120 = gm_l15;
                            gm_tl874t2atnlh3 t121 = gm_l4;
                            void * t122 = gm_f_construct_tuple_6ee5ejf((void *)NULL, cx, NULL, t116, t117, t118, t119, t120, t121);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l13 = t122;
                            gm_t88rcucg1b7uk t123 = gm_l1;
                            uint64_t t124 = gm_l11;
                            if (!((uint64_t)(t124) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 45, 68);
                            uint32_t t125 = (uint32_t)t124;
                            void * t126 = gm_l13;
                            gm_ttggq7ng4kp3p t127;
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t127 + 0), t125);
                            GM_ST(void *, ((uint8_t *)&t127 + 8), t126);
                            gm_tl874t2atnlh3 t128 = gm_l4;
                            gm_tmun1frmr8p8u t129;
                            memset(&t129, 0, sizeof t129);
                            GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)37ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t129 + 8), t127);
                            void * t130 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t123, &t129, t128);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t130;
                            goto gm_fret;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t132 = (!(t131 == ((uint64_t)1ULL)));
                if (t132) {
                    gm_l25 = ((uint8_t)1);
                } else {
                    void * t133 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t134)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t134, gm_src7nt72u848oha, 48, 30);
                    {
                        {
                            uint8_t t135 = GM_LD(uint8_t, ((((uint8_t *)t133) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)0ULL));
                            if (!t136) {
                                goto gm_lb14;
                            }
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb13;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 48, 30);
                    }
gm_lb13:;
                    uint8_t t137 = gm_l26;
                    gm_l25 = t137;
                }
                uint8_t t138 = gm_l25;
                if (t138) {
                    void * t139 = gm_l0;
                    gm_tl874t2atnlh3 t140 = gm_l4;
                    void * t141 = gm_l0;
                    gm_t88rcucg1b7uk t142 = gm_l14;
                    gm_b16_8 t143 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t141, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t144;
                    GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t143);
                    gm_b16_8 t145 = gm_f_format_e1r9br2((void *)NULL, cx, NULL, t144);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                    gm_b0_1 t147 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t139, t140, t146);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t148 = gm_l0;
                    void * t149 = GM_LD(void *, (((uint8_t *)t148) + 384));
                    gm_tl874t2atnlh3 t150 = gm_l4;
                    void * t151 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t149, t150);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t151;
                    goto gm_fret;
                }
                {
                    {
                        void * t152 = GM_LD(void *, ((uint8_t *)&gm_l15));
                        uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t153)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t153, gm_src7nt72u848oha, 52, 27);
                        uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t152) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                        uint8_t t155 = (uint8_t)(t154 == ((uint8_t)0ULL));
                        if (!t155) {
                            goto gm_lb17;
                        }
                        memmove(((uint8_t *)&F.l18), ((((uint8_t *)t152) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                        void * t156 = gm_l0;
                        void * t157 = (void *)((uint8_t *)&F.l18);
                        gm_t88rcucg1b7uk t158 = gm_l14;
                        void * t159 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t156, t157, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t159;
                        goto gm_lb16;
                    }
gm_lb17:;
                    void * t160 = gm_l0;
                    void * t161 = GM_LD(void *, (((uint8_t *)t160) + 384));
                    gm_tl874t2atnlh3 t162 = gm_l4;
                    void * t163 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t161, t162);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t163;
                    goto gm_fret;
                }
gm_lb16:;
                goto gm_lb6;
            }
gm_lb7:;
            {
                {
                    uint8_t t164 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                    if (t164) {
                        goto gm_lb19;
                    }
                    gm_l27 = ((uint8_t)0);
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    gm_l27 = ((uint8_t)1);
                    goto gm_lb18;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 54, 15);
            }
gm_lb18:;
            uint8_t t165 = gm_l27;
            if (t165) {
                void * t166 = gm_l0;
                gm_tl874t2atnlh3 t167 = gm_l4;
                gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_tnpifv20irnph t169;
                GM_ST(gm_b16_8, ((uint8_t *)&t169 + 0), t168);
                gm_b16_8 t170 = gm_f_format_ktbu9b9((void *)NULL, cx, NULL, t169);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                gm_b0_1 t172 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t166, t167, t171);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t173 = gm_l0;
                void * t174 = GM_LD(void *, (((uint8_t *)t173) + 384));
                gm_tl874t2atnlh3 t175 = gm_l4;
                void * t176 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t174, t175);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t176;
                goto gm_fret;
            }
        }
gm_lb6:;
    }
    {
        gm_t88rcucg1b7uk t177 = gm_l1;
        uint64_t t178 = gm_l11;
        if (!((uint64_t)(t178) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 58, 56);
        uint32_t t179 = (uint32_t)t178;
        void * t180 = gm_l13;
        gm_ttggq7ng4kp3p t181;
        GM_ST(uint32_t, (uint8_t *)&t181 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t181 + 0), t179);
        GM_ST(void *, ((uint8_t *)&t181 + 8), t180);
        gm_tl874t2atnlh3 t182 = gm_l4;
        gm_tmun1frmr8p8u t183;
        memset(&t183, 0, sizeof t183);
        GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)37ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t183 + 8), t181);
        void * t184 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t177, &t183, t182);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t184;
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
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_value_lo723gi F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* tys */
    void * gm_l5; /* e */
    void * gm_l6; /* inner */
    uint8_t gm_l7; /* negative */
    void * gm_l8; /* x */
    uint8_t gm_l9; /* numeric */
    void * gm_l10; /* lit */
    void * gm_l12; /* lit */
    uint8_t gm_l14; /* b */
    GM_STACK_CHECK(&F, 1789u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_t53at80pfdus3 gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_t53at80pfdus3 gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    gm_t53at80pfdus3 gm_l24;
    {
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
        void * t38 = (void *)(((uint8_t *)t37) + 8);
        gm_l4 = t38;
        void * t39 = gm_l2;
        gm_l5 = t39;
        {
            for (;;) {
                void * t40 = gm_l5;
                uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)9ULL));
                if (!t42) {
                    goto gm_lb1;
                }
                void * t43 = GM_LD(void *, ((((uint8_t *)t40) + 8) + 8));
                gm_l6 = t43;
                {
                    void * t44 = gm_l6;
                    gm_l5 = t44;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        gm_l7 = ((uint8_t)0);
        {
            {
                void * t45 = gm_l5;
                uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t45) + 8) + 0));
                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)12ULL));
                if (!t47) {
                    goto gm_lb5;
                }
                uint8_t t48 = GM_LD(uint8_t, (((((uint8_t *)t45) + 8) + 8) + 0));
                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                if (!t49) {
                    goto gm_lb5;
                }
                void * t50 = GM_LD(void *, (((((uint8_t *)t45) + 8) + 8) + 8));
                gm_l8 = t50;
                void * t51 = gm_l8;
                {
                    {
                        uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t51) + 8) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                        if (!t53) {
                            goto gm_lb7;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t51) + 8) + 0));
                        uint8_t t55 = (uint8_t)(t54 == ((uint8_t)1ULL));
                        if (!t55) {
                            goto gm_lb8;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb8:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 376, 38);
                }
gm_lb6:;
                uint8_t t56 = gm_l15;
                if (!t56) {
                    goto gm_lb5;
                }
                gm_l7 = ((uint8_t)1);
                void * t57 = gm_l8;
                gm_l5 = t57;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
        void * t58 = gm_l4;
        gm_t88rcucg1b7uk t59 = gm_l3;
        uint8_t t60 = gm_f_is_integer_8d4f9ek(t58, GM_CONV(gm_csguankko4lmhd, t59));
        if (t60) {
            gm_l16 = ((uint8_t)1);
        } else {
            void * t61 = gm_l4;
            gm_t88rcucg1b7uk t62 = gm_l3;
            gm_f_kind_jcnt4hm((void *)&gm_l18, t61, GM_CONV(gm_csguankko4lmhd, t62));
            {
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)3ULL));
                    if (!t64) {
                        goto gm_lb11;
                    }
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 380, 38);
            }
gm_lb10:;
            uint8_t t65 = gm_l17;
            gm_l16 = t65;
        }
    }
    {
        uint8_t t66 = gm_l16;
        gm_l9 = t66;
        void * t67 = gm_l5;
        {
            {
                uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t69 = (uint8_t)(t68 == ((uint8_t)0ULL));
                if (!t69) {
                    goto gm_lb14;
                }
                void * t70 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                gm_l10 = t70;
                {
                    {
                        uint8_t t71 = gm_l9;
                        if (!t71) {
                            goto gm_lb16;
                        }
                        void * t72 = gm_l10;
                        {
                            {
                                uint8_t t73 = (uint8_t)(((((uint8_t *)t72) + 48))[8] != 0);
                                if (t73) {
                                    goto gm_lb18;
                                }
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 382, 37);
                        }
gm_lb17:;
                        uint8_t t74 = gm_l19;
                        if (!t74) {
                            goto gm_lb16;
                        }
                        {
                            void * t75 = gm_l10;
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)t75), 48);
                        }
                        uint8_t t76 = gm_l7;
                        if (t76) {
                            gm_tbci5ospk5nnn t77 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l11));
                            gm_f_neg_agd5c5k((void *)&F.l11, (void *)NULL, cx, NULL, &t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t78 = gm_l4;
                        gm_t88rcucg1b7uk t79 = gm_l3;
                        uint8_t t80 = gm_f_is_integer_8d4f9ek(t78, GM_CONV(gm_csguankko4lmhd, t79));
                        if (t80) {
                            gm_t88rcucg1b7uk t81 = gm_l3;
                            gm_tbci5ospk5nnn t82 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l11));
                            void * t83 = gm_l2;
                            gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t83) + 80));
                            gm_tmun1frmr8p8u t85;
                            GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t85 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t85 + 8), t82);
                            void * t86 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t81, &t85, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t86;
                            goto gm_fret;
                        }
                        {
                            void * t87 = gm_l0;
                            gm_tngtuiuskn938 t88;
                            gm_f_from_int_ofjuoqh((void *)&t88, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t89 = gm_l3;
                            void * t90 = gm_l2;
                            gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 80));
                            void * t92 = gm_f_float_value_cr4h9gi((void *)NULL, cx, NULL, t87, &t88, t89, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t92;
                            goto gm_fret;
                        }
                    }
gm_lb16:;
                }
gm_lb15:;
                goto gm_lb13;
            }
gm_lb14:;
            {
                uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                if (!t94) {
                    goto gm_lb20;
                }
                void * t95 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                gm_l12 = t95;
                {
                    {
                        {
                            void * t96 = gm_l4;
                            gm_t88rcucg1b7uk t97 = gm_l3;
                            gm_f_kind_jcnt4hm((void *)&gm_l21, t96, GM_CONV(gm_csguankko4lmhd, t97));
                        }
                        {
                            {
                                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                uint8_t t99 = (uint8_t)(t98 == ((uint8_t)3ULL));
                                if (!t99) {
                                    goto gm_lb24;
                                }
                                gm_l20 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l20 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 388, 27);
                        }
gm_lb23:;
                        uint8_t t100 = gm_l20;
                        if (!t100) {
                            goto gm_lb22;
                        }
                        void * t101 = gm_l12;
                        {
                            {
                                uint8_t t102 = (uint8_t)(((((uint8_t *)t101) + 96))[1] != 0);
                                if (t102) {
                                    goto gm_lb27;
                                }
                                gm_l22 = ((uint8_t)1);
                                goto gm_lb26;
                            }
gm_lb27:;
                            {
                                gm_l22 = ((uint8_t)0);
                                goto gm_lb26;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 388, 57);
                        }
gm_lb26:;
                        uint8_t t103 = gm_l22;
                        if (!t103) {
                            goto gm_lb22;
                        }
                        {
                            void * t104 = gm_l12;
                            memmove(((uint8_t *)&F.l13), ((uint8_t *)t104), 96);
                        }
                        uint8_t t105 = gm_l7;
                        if (t105) {
                            {
                                uint8_t t106 = gm_f_is_zero_5aept6u(&(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l13)));
                                if (t106) {
                                    void * t107 = gm_l0;
                                    void * t108 = GM_LD(void *, (((uint8_t *)t107) + 384));
                                    uint64_t t109 = gm_l1;
                                    void * t110 = gm_l2;
                                    gm_t88rcucg1b7uk t111 = gm_l3;
                                    uint8_t t112 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t108, t109, t110, t111);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t113 = (uint8_t)!t112;
                                    if (t113) {
                                        void * t114 = gm_l0;
                                        void * t115 = GM_LD(void *, (((uint8_t *)t114) + 384));
                                        void * t116 = gm_l2;
                                        gm_tl874t2atnlh3 t117 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t116) + 80));
                                        void * t118 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t115, t117);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t118;
                                        goto gm_fret;
                                    }
                                    {
                                        gm_t88rcucg1b7uk t119 = gm_l3;
                                        gm_b16_8 t120;
                                        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_sna4vk4o059d0));
                                        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(9));
                                        void * t121 = gm_l2;
                                        gm_tl874t2atnlh3 t122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t121) + 80));
                                        gm_t08olq97rscn3 t123;
                                        GM_ST(uint32_t, (uint8_t *)&t123 + 28, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t123 + 0), t120);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t123 + 16), t122);
                                        void * t124 = gm_l2;
                                        gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t124) + 80));
                                        gm_tmun1frmr8p8u t126;
                                        GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 48, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)13ULL));
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t126 + 8), t123);
                                        void * t127 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t119, &t126, t125);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t127;
                                        goto gm_fret;
                                    }
                                }
                            }
                            {
                                gm_tngtuiuskn938 t128 = GM_LD(gm_tngtuiuskn938, ((uint8_t *)&F.l13));
                                gm_f_neg_0u9uqg6((void *)&F.l13, (void *)NULL, cx, NULL, &t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        {
                            void * t129 = gm_l0;
                            gm_t88rcucg1b7uk t130 = gm_l3;
                            void * t131 = gm_l2;
                            gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t131) + 80));
                            void * t133 = gm_f_float_value_cr4h9gi((void *)NULL, cx, NULL, t129, &(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l13)), t130, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t133;
                            goto gm_fret;
                        }
                    }
gm_lb22:;
                }
gm_lb21:;
                goto gm_lb13;
            }
gm_lb20:;
            {
                uint8_t t134 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t135 = (uint8_t)(t134 == ((uint8_t)3ULL));
                if (!t135) {
                    goto gm_lb29;
                }
                uint8_t t136 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 8));
                gm_l14 = t136;
                {
                    void * t137 = gm_l4;
                    gm_t88rcucg1b7uk t138 = gm_l3;
                    gm_t53at80pfdus3 t139;
                    gm_f_kind_jcnt4hm((void *)&t139, t137, GM_CONV(gm_csguankko4lmhd, t138));
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&t139) + 0));
                    uint8_t t141 = (uint8_t)((t140 == ((uint8_t)4ULL)));
                    gm_t53at80pfdus3 t142;
                    memset(&t142, 0, sizeof t142);
                    GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)4ULL));
                    if (t141) {
                        gm_t88rcucg1b7uk t143 = gm_l3;
                        uint8_t t144 = gm_l14;
                        void * t145 = gm_l2;
                        gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 80));
                        gm_tmun1frmr8p8u t147;
                        memset(&t147, 0, sizeof t147);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)3ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 8), t144);
                        void * t148 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t143, &t147, t146);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t148;
                        goto gm_fret;
                    }
                }
                goto gm_lb13;
            }
gm_lb29:;
            {
                uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t150 = (uint8_t)(t149 == ((uint8_t)4ULL));
                if (!t150) {
                    goto gm_lb30;
                }
                void * t151 = gm_l4;
                gm_t88rcucg1b7uk t152 = gm_l3;
                gm_f_kind_jcnt4hm((void *)&gm_l24, t151, GM_CONV(gm_csguankko4lmhd, t152));
                {
                    {
                        uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                        uint8_t t154 = (uint8_t)(t153 == ((uint8_t)13ULL));
                        if (!t154) {
                            goto gm_lb32;
                        }
                        gm_l23 = ((uint8_t)1);
                        goto gm_lb31;
                    }
gm_lb32:;
                    {
                        gm_l23 = ((uint8_t)0);
                        goto gm_lb31;
                    }
gm_lb33:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 400, 21);
                }
gm_lb31:;
                uint8_t t155 = gm_l23;
                if (t155) {
                    gm_t88rcucg1b7uk t156 = gm_l3;
                    void * t157 = gm_l2;
                    gm_tl874t2atnlh3 t158 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t157) + 80));
                    gm_tmun1frmr8p8u t159;
                    memset(&t159, 0, sizeof t159);
                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)6ULL));
                    void * t160 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t156, &t159, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t160;
                    goto gm_fret;
                }
                goto gm_lb13;
            }
gm_lb30:;
            {
                goto gm_lb13;
            }
gm_lb34:;
            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 381, 5);
        }
gm_lb13:;
    }
    {
        void * t161 = gm_l0;
        void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
        uint64_t t163 = gm_l1;
        void * t164 = gm_l2;
        gm_t88rcucg1b7uk t165 = gm_l3;
        uint8_t t166 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t162, t163, t164, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t167 = (uint8_t)!t166;
        if (t167) {
            void * t168 = gm_l0;
            void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
            void * t170 = gm_l2;
            gm_tl874t2atnlh3 t171 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t170) + 80));
            void * t172 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t169, t171);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t172;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t173 = gm_l3;
        gm_b16_8 t174;
        GM_ST(void *, (uint8_t *)&t174, (void *)(gm_sna4vk4o059d0));
        GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(9));
        void * t175 = gm_l2;
        gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t175) + 80));
        gm_t08olq97rscn3 t177;
        GM_ST(uint32_t, (uint8_t *)&t177 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t177 + 0), t174);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t177 + 16), t176);
        void * t178 = gm_l2;
        gm_tl874t2atnlh3 t179 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t178) + 80));
        gm_tmun1frmr8p8u t180;
        GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t180 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t180 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)13ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t180 + 8), t177);
        void * t181 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t173, &t180, t179);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t181;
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
__attribute__((aligned(4))) void * gm_f_field_default_4ssmakm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_field_default_4ssmakm F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* id */
    uint64_t gm_l2; /* i */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    gm_b16_8 gm_l4; /* defaults */
    void * gm_l5; /* d */
    uint32_t gm_l6; /* tid */
    void * gm_l8; /* v */
    GM_STACK_CHECK(&F, 628u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l9;
    void * gm_l10;
    void * gm_l11;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 1088));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 1088) + 8));
    uint32_t t10 = gm_l1;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_src7nt72u848oha, 353, 17);
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((((uint8_t *)t8) + (uintptr_t)t10 * 208) + 80));
    gm_l4 = t11;
    uint64_t t12 = gm_l2;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint8_t t14 = (t12 >= t13);
    if (t14) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t17 = gm_l2;
        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t17 * 1));
        uint8_t t19 = (uint8_t)!t18;
        gm_l9 = t19;
    }
    uint8_t t20 = gm_l9;
    if (t20) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
    uint32_t t23 = gm_l1;
    uint64_t t24 = gm_l2;
    void * t25 = gm_f_field_default_expr_tqfuiff(t22, t23, t24);
    gm_l10 = t25;
    uint8_t t26 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
    if (t26) {
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l10));
        gm_l5 = t27;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
    void * t30 = (void *)(((uint8_t *)t29) + 8);
    uint32_t t31 = gm_l1;
    uint32_t t32 = gm_f_template_9o92cvv(t30, t31);
    gm_l6 = t32;
    uint32_t t33 = gm_l6;
    uint32_t t34 = gm_l1;
    uint8_t t35 = (!(t33 == t34));
    if (t35) {
        {
            {
                void * t36 = gm_l0;
                void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 1088));
                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 1088) + 8));
                uint32_t t40 = gm_l6;
                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src7nt72u848oha, 360, 28);
                uint8_t t41 = GM_LD(uint8_t, (((((uint8_t *)t38) + (uintptr_t)t40 * 208) + 24) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)0ULL));
                if (!t42) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l7), (((((uint8_t *)t38) + (uintptr_t)t40 * 208) + 24) + 8), 48);
                {
                    {
                        uint64_t t43 = gm_l2;
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        uint8_t t45 = (t43 < t44);
                        if (!t45) {
                            goto gm_lb4;
                        }
                        void * t46 = gm_l0;
                        void * t47 = GM_LD(void *, (((uint8_t *)t46) + 384));
                        void * t48 = (void *)(((uint8_t *)t47) + 8);
                        void * t49 = GM_LD(void *, ((uint8_t *)&F.l7));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        uint64_t t51 = gm_l2;
                        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t49) + (uintptr_t)t51 * 40) + 16));
                        uint8_t t53 = gm_f_has_param_u9t0efs(t48, GM_CONV(gm_csguankko4lmhd, t52));
                        if (!t53) {
                            goto gm_lb4;
                        }
                        void * t54 = gm_l0;
                        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
                        void * t56 = gm_l0;
                        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
                        void * t58 = GM_LD(void *, (((uint8_t *)t57) + 1088));
                        uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 1088) + 8));
                        uint32_t t60 = gm_l1;
                        if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_src7nt72u848oha, 362, 45);
                        uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t58) + (uintptr_t)t60 * 208) + 16));
                        void * t62 = gm_l5;
                        void * t63 = GM_LD(void *, ((uint8_t *)&F.l7));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        uint64_t t65 = gm_l2;
                        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t63) + (uintptr_t)t65 * 40) + 16));
                        gm_tkn42u7na3t81 t67;
                        GM_ST(uint8_t, (uint8_t *)&t67 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t67 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t67), t66);
                        ((uint8_t *)&t67)[4] = 1;
                        void * t68 = gm_f_check_const_expr_2ot4q9v((void *)NULL, cx, NULL, t55, t61, t62, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t68;
                        uint8_t t69 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
                        if (t69) {
                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            gm_l11 = t70;
                        } else {
                            void * t71 = gm_l0;
                            void * t72 = GM_LD(void *, (((uint8_t *)t71) + 384));
                            void * t73 = gm_l5;
                            gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t73) + 80));
                            void * t75 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t72, t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l11 = t75;
                        }
                        void * t76 = gm_l11;
                        F.ret = t76;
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
    }
    void * t77 = gm_l0;
    void * t78 = gm_l0;
    void * t79 = GM_LD(void *, (((uint8_t *)t78) + 384));
    void * t80 = GM_LD(void *, (((uint8_t *)t79) + 1088));
    uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t79) + 1088) + 8));
    uint32_t t82 = gm_l1;
    if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_src7nt72u848oha, 367, 29);
    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t80) + (uintptr_t)t82 * 208) + 16));
    void * t84 = gm_l5;
    gm_t88rcucg1b7uk t85 = gm_l3;
    void * t86 = gm_f_default_value_lo723gi((void *)NULL, cx, NULL, t77, t83, t84, t85);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t86;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_field_value_19vleud(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_field_value_19vleud F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l3; /* v */
    GM_STACK_CHECK(&F, 436u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l1;
        uint8_t t3 = GM_LD(uint8_t, ((((uint8_t *)t2) + 8) + 0));
        uint8_t t4 = (uint8_t)((t3 == ((uint8_t)5ULL)));
        gm_tgred596vnmpr t5 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t2) + 8));
        gm_tgred596vnmpr t6;
        memset(&t6, 0, sizeof t6);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)5ULL));
        if (t4) {
            void * t7 = gm_l0;
            gm_t88rcucg1b7uk t8 = gm_l2;
            uint8_t t9 = gm_f_is_plain_data_ej4mh2m((void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t10 = (uint8_t)!t9;
            if (t10) {
                void * t11 = gm_l0;
                void * t12 = gm_l1;
                gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 80));
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
                gm_t88rcucg1b7uk t16 = gm_l2;
                gm_b16_8 t17 = gm_f_uninit_message_u2c3peu((void *)NULL, cx, NULL, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t18 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t11, t13, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_t88rcucg1b7uk t19 = gm_l2;
            void * t20 = gm_l1;
            gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 80));
            gm_tmun1frmr8p8u t22;
            memset(&t22, 0, sizeof t22);
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)7ULL));
            void * t23 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t19, &t22, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t23;
            goto gm_fret;
        }
    }
    void * t24 = gm_l0;
    void * t25 = gm_l1;
    gm_t88rcucg1b7uk t26 = gm_l2;
    gm_tkn42u7na3t81 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t27), t26);
    ((uint8_t *)&t27)[4] = 1;
    void * t28 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t24, t25, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t28;
    void * t29 = gm_l0;
    void * t30 = gm_l3;
    gm_t88rcucg1b7uk t31 = gm_l2;
    void * t32 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t29, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t32;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_float_value_cr4h9gi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_float_value_cr4h9gi F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint16_t gm_l4; /* bits */
    double gm_l5; /* x */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l6;
    gm_t53at80pfdus3 gm_l7;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l7, t6, GM_CONV(gm_csguankko4lmhd, t7));
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)3ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint16_t t10 = GM_LD(uint16_t, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t10;
            {
                uint16_t t11 = gm_l4;
                double t12 = gm_f_to_float_o1iop8t((void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l1)), t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t12;
            }
            {
                gm_t88rcucg1b7uk t13 = gm_l2;
                double t14 = gm_l5;
                gm_tl874t2atnlh3 t15 = gm_l3;
                gm_tmun1frmr8p8u t16;
                memset(&t16, 0, sizeof t16);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
                GM_ST(double, ((uint8_t *)&t16 + 8), t14);
                void * t17 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t13, &t16, t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t17;
                goto gm_fret;
            }
            gm_l6 = ((void *)0);
            goto gm_lb1;
        }
gm_lb2:;
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
        gm_tl874t2atnlh3 t20 = gm_l3;
        void * t21 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
        gm_l6 = ((void *)0);
    }
gm_lb1:;
    void * t22 = gm_l6;
    F.ret = t22;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_integer_limit_60t3fsg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, const void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_integer_limit_60t3fsg F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* base */
    gm_t08olq97rscn3 gm_l3; /* name */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint8_t gm_l6; /* param */
    gm_b16_8 gm_l7; /* lower */
    uint8_t gm_l8; /* fixed */
    gm_b16_8 gm_l10; /* text */
    gm_b16_8 gm_l11; /* word */
    gm_b16_8 gm_l13; /* why */
    GM_STACK_CHECK(&F, 2357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_b16_8 gm_l16;
    gm_thrdpodrs8pgt gm_l17;
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_t88rcucg1b7uk t15 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&F.l5, t14, GM_CONV(gm_csguankko4lmhd, t15));
    }
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)19ULL));
            if (!t17) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 432, 14);
    }
gm_lb1:;
    {
        {
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
            void * t20 = (void *)(((uint8_t *)t19) + 8);
            gm_t88rcucg1b7uk t21 = gm_l1;
            uint8_t t22 = gm_f_is_integer_8d4f9ek(t20, GM_CONV(gm_csguankko4lmhd, t21));
            uint8_t t23 = (uint8_t)!t22;
            if (!t23) {
                goto gm_lb5;
            }
            uint8_t t24 = gm_l6;
            uint8_t t25 = (uint8_t)!t24;
            if (!t25) {
                goto gm_lb5;
            }
            F.ret = ((void *)0);
            goto gm_fret;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s6ommaq7bo382));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(3));
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s2mtoab140jp6));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(3));
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sgo00f0mafbnd));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
        gm_tfeab279c16rr t30;
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 32), t29);
        uint8_t t31 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 0, ((uint8_t *)&t26))) t31 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 16, ((uint8_t *)&t26))) t31 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 32, ((uint8_t *)&t26))) t31 = 1;
        uint8_t t32 = (uint8_t)(t31);
        if (t32) {
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s2mtoab140jp6));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(3));
            gm_l7 = t33;
        } else {
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_ssodrg3kfal6u));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(3));
            gm_b16_8 t36;
            GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sm3o0uerjumpm));
            GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(3));
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s187rb18i1kgk));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
            gm_tfeab279c16rr t38;
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t35);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t36);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 32), t37);
            uint8_t t39 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 0, ((uint8_t *)&t34))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 16, ((uint8_t *)&t34))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 32, ((uint8_t *)&t34))) t39 = 1;
            uint8_t t40 = (uint8_t)(t39);
            if (t40) {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sm3o0uerjumpm));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(3));
                gm_l16 = t41;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
                gm_l16 = GM_ZERO(gm_b16_8);
            }
            gm_b16_8 t42 = gm_l16;
            gm_l7 = t42;
        }
    }
    {
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)0ULL));
            if (!t44) {
                goto gm_lb7;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb7:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 435, 14);
    }
gm_lb6:;
    {
        {
            uint8_t t45 = gm_l8;
            if (!t45) {
                goto gm_lb10;
            }
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t47 = gm_l7;
            uint8_t t48 = (gm_eq0iqiubfm7e(((uint8_t *)&t46), ((uint8_t *)&t47)));
            if (!t48) {
                goto gm_lb10;
            }
            {
                void * t49 = gm_l0;
                void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
                gm_t88rcucg1b7uk t51 = gm_l1;
                gm_b16_8 t52 = gm_l7;
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s2mtoab140jp6));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(3));
                uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                gm_f_int_limit_nncqn56((void *)&gm_l17, (void *)NULL, cx, NULL, t50, t51, t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l17))[48] != 0);
            if (t55) {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l17), 48);
            } else {
                void * t56 = gm_l0;
                void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
                gm_tl874t2atnlh3 t58 = gm_l4;
                void * t59 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t57, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t59;
                goto gm_fret;
            }
            {
                gm_t88rcucg1b7uk t60 = gm_l1;
                gm_tbci5ospk5nnn t61 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l9));
                gm_tl874t2atnlh3 t62 = gm_l4;
                gm_tmun1frmr8p8u t63;
                GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t63 + 8), t61);
                void * t64 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t60, &t63, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t64;
                goto gm_fret;
            }
        }
gm_lb10:;
    }
gm_lb9:;
    void * t65 = gm_l0;
    void * t66 = GM_LD(void *, (((uint8_t *)t65) + 384));
    void * t67 = GM_LD(void *, ((uint8_t *)t66));
    void * t68 = GM_LD(void *, ((uint8_t *)t67));
    uint32_t t69 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    void * t70 = gm_f_file_o15fqku(t68, t69);
    void * t71 = GM_LD(void *, (((uint8_t *)t70) + 16));
    uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t70) + 16) + 8));
    void * t73 = gm_l2;
    uint32_t t74 = GM_LD(uint32_t, ((((uint8_t *)t73) + 80) + 4));
    void * t75 = gm_l2;
    uint32_t t76 = GM_LD(uint32_t, ((((uint8_t *)t75) + 80) + 8));
    uint64_t t77 = (uintptr_t)t74;
    uint64_t t78 = (uintptr_t)t76;
    if (t77 > t78 || t78 > (uintptr_t)t72) gm_trap_slice(t77, t78, t72, gm_src7nt72u848oha, 440, 13);
    uint64_t t79 = ((uintptr_t)t76) - (uintptr_t)t74;
    gm_b16_8 t80;
    GM_ST(void *, (uint8_t *)&t80, (void *)(((uint8_t *)t71 + (uintptr_t)t74 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(t79));
    gm_l10 = t80;
    gm_b16_8 t81 = gm_l7;
    gm_b16_8 t82;
    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_s2mtoab140jp6));
    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(3));
    uint8_t t83 = (gm_eq0iqiubfm7e(((uint8_t *)&t81), ((uint8_t *)&t82)));
    if (t83) {
        gm_b16_8 t84;
        GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s4to5figdcmmn));
        GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(7));
        gm_l11 = t84;
    } else {
        gm_b16_8 t85;
        GM_ST(void *, (uint8_t *)&t85, (void *)(gm_s1em47ck0102g));
        GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(8));
        gm_l11 = t85;
    }
    uint8_t t86 = gm_l8;
    if (t86) {
        {
            gm_tl874t2atnlh3 t87 = gm_l4;
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t89 = gm_l11;
            gm_b16_8 t90 = gm_l10;
            gm_b16_8 t91 = gm_l10;
            gm_b16_8 t92 = gm_l7;
            gm_tud7oovfvnf43 t93;
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t88);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t89);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 32), t90);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 48), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 64), t92);
            gm_b16_8 t94 = gm_f_format_08c4erh((void *)NULL, cx, NULL, &t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
            gm_t4gut2c9fj1kt t96;
            gm_f_error_s6hn871((void *)&t96, (void *)NULL, cx, NULL, t87, t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l12 = t96;
        }
        {
            void * t97 = (void *)((uint8_t *)&F.l12);
            gm_b16_8 t98 = gm_l10;
            gm_b16_8 t99 = gm_l7;
            gm_t6j6smj7qoctu t100;
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t98);
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t99);
            gm_b16_8 t101 = gm_f_format_7her5m9((void *)NULL, cx, NULL, &t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
            gm_tl874t2atnlh3 t103 = gm_l4;
            gm_b16_8 t104 = gm_l10;
            gm_b16_8 t105 = gm_l7;
            gm_t6j6smj7qoctu t106;
            GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t104);
            GM_ST(gm_b16_8, ((uint8_t *)&t106 + 16), t105);
            gm_b16_8 t107 = gm_f_format_ahgk48j((void *)NULL, cx, NULL, &t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
            gm_b0_1 t109 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t97, t102, t103, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l12), 184);
        }
    } else {
        uint8_t t110 = gm_l6;
        if (t110) {
            gm_b16_8 t111;
            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sida59h6mlkuj));
            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(31));
            gm_l13 = t111;
        } else {
            gm_b16_8 t112;
            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_skqd6sribr4qj));
            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(31));
            gm_l13 = t112;
        }
        {
            gm_tl874t2atnlh3 t113 = gm_l4;
            gm_b16_8 t114 = gm_l10;
            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t116 = gm_l13;
            gm_b16_8 t117 = gm_l11;
            gm_b16_8 t118 = gm_l10;
            gm_b16_8 t119 = gm_l7;
            gm_b16_8 t120 = gm_l10;
            gm_th2d9c7aju8hp t121;
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t114);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 16), t115);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 32), t116);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 48), t117);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 64), t118);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 80), t119);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 96), t120);
            gm_b16_8 t122 = gm_f_format_ska3sag((void *)NULL, cx, NULL, &t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&t122));
            gm_t4gut2c9fj1kt t124;
            gm_f_error_s6hn871((void *)&t124, (void *)NULL, cx, NULL, t113, t123);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l14 = t124;
        }
        {
            void * t125 = (void *)((uint8_t *)&F.l14);
            gm_b16_8 t126 = gm_l7;
            gm_b16_8 t127 = gm_l10;
            gm_t6j6smj7qoctu t128;
            GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
            GM_ST(gm_b16_8, ((uint8_t *)&t128 + 16), t127);
            gm_b16_8 t129 = gm_f_format_i5q75si((void *)NULL, cx, NULL, &t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
            gm_tl874t2atnlh3 t131 = gm_l4;
            gm_b16_8 t132 = gm_l7;
            gm_b16_8 t133 = gm_l10;
            gm_t6j6smj7qoctu t134;
            GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t132);
            GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
            gm_b16_8 t135 = gm_f_format_0o3uitj((void *)NULL, cx, NULL, &t134);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
            gm_b0_1 t137 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t125, t130, t131, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l14), 184);
        }
    }
    {
        memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l15), 184);
    }
    {
        void * t138 = gm_l0;
        void * t139 = GM_LD(void *, (((uint8_t *)t138) + 384));
        gm_b0_1 t140 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t139, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l15)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t141 = gm_l0;
    void * t142 = GM_LD(void *, (((uint8_t *)t141) + 384));
    gm_tl874t2atnlh3 t143 = gm_l4;
    void * t144 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t144;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_same_kind_i0329tq(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_kind_i0329tq F;
    void * gm_l0; /* tys */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    uint8_t gm_l3;
    gm_tptlb4d8ee6a6 gm_l4;
    {
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_t53at80pfdus3 t13;
        gm_f_kind_jcnt4hm((void *)&t13, t11, GM_CONV(gm_csguankko4lmhd, t12));
        void * t14 = gm_l0;
        gm_t88rcucg1b7uk t15 = gm_l2;
        gm_t53at80pfdus3 t16;
        gm_f_kind_jcnt4hm((void *)&t16, t14, GM_CONV(gm_csguankko4lmhd, t15));
        GM_ST(gm_t53at80pfdus3, ((uint8_t *)&gm_l4 + 0), t13);
        GM_ST(gm_t53at80pfdus3, ((uint8_t *)&gm_l4 + 56), t16);
    }
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)12ULL));
            if (!t18) {
                goto gm_lb2;
            }
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)12ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)11ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)11ULL));
                    if (!t24) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)20ULL));
                    if (!t26) {
                        goto gm_lb6;
                    }
                    uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)20ULL));
                    if (!t28) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)11ULL));
                    if (!t30) {
                        goto gm_lb7;
                    }
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)20ULL));
                    if (!t32) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)20ULL));
                    if (!t34) {
                        goto gm_lb8;
                    }
                    uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)11ULL));
                    if (!t36) {
                        goto gm_lb8;
                    }
                    goto gm_lb4;
                }
gm_lb8:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 220, 12);
    }
gm_lb1:;
    uint8_t t37 = gm_l3;
    F.ret = t37;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_spread_fill_c0kc3v9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_spread_fill_c0kc3v9 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    void * gm_l4; /* tys */
    void * gm_l5; /* v */
    gm_t88rcucg1b7uk gm_l6; /* vt */
    uint8_t gm_l7; /* spreads */
    GM_STACK_CHECK(&F, 494u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l8;
    gm_t53at80pfdus3 gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t15 = (!(t14 == ((uint64_t)1ULL)));
    if (t15) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_src7nt72u848oha, 195, 19);
                uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
                if (!t19) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            void * t20 = gm_l0;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
            void * t22 = (void *)(((uint8_t *)t21) + 8);
            gm_l4 = t22;
            void * t23 = gm_l0;
            void * t24 = (void *)((uint8_t *)&F.l3);
            gm_t88rcucg1b7uk t25 = gm_l2;
            gm_tkn42u7na3t81 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t26), t25);
            ((uint8_t *)&t26)[4] = 1;
            void * t27 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t23, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t27;
            void * t28 = gm_l0;
            void * t29 = (void *)(((uint8_t *)t28) + 440);
            void * t30 = gm_l0;
            void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
            void * t32 = gm_l5;
            gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t32));
            gm_t88rcucg1b7uk t34 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t29, t31, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t34;
            {
                void * t35 = gm_l4;
                gm_t88rcucg1b7uk t36 = gm_l6;
                gm_f_kind_jcnt4hm((void *)&gm_l9, t35, GM_CONV(gm_csguankko4lmhd, t36));
            }
            {
                {
                    {
                        {
                            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)12ULL));
                            if (!t38) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)20ULL));
                            if (!t42) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t43 = gm_l4;
                    gm_t88rcucg1b7uk t44 = gm_l6;
                    uint8_t t45 = gm_f_has_infer_3o82a0b(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    if (t45) {
                        void * t46 = gm_l4;
                        gm_t88rcucg1b7uk t47 = gm_l6;
                        gm_t88rcucg1b7uk t48 = gm_l2;
                        uint8_t t49 = gm_f_same_kind_i0329tq(t46, GM_CONV(gm_csguankko4lmhd, t47), GM_CONV(gm_csguankko4lmhd, t48));
                        uint8_t t50 = (uint8_t)!t49;
                        gm_l10 = t50;
                    } else {
                        gm_t88rcucg1b7uk t51 = gm_l6;
                        gm_t88rcucg1b7uk t52 = gm_l2;
                        uint8_t t53 = (!gm_eq9m6mvtmgde(((uint8_t *)&t51), ((uint8_t *)&t52)));
                        if (t53) {
                            void * t54 = gm_l0;
                            gm_t88rcucg1b7uk t55 = gm_l6;
                            gm_t88rcucg1b7uk t56 = gm_l2;
                            gm_f_coercion_steps_ibqvhta((void *)&gm_l13, (void *)NULL, cx, NULL, t54, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                    if (t57) {
                                        goto gm_lb10;
                                    }
                                    gm_l12 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l12 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 206, 36);
                            }
gm_lb9:;
                            uint8_t t58 = gm_l12;
                            gm_l11 = t58;
                        } else {
                            gm_l11 = ((uint8_t)0);
                        }
                        uint8_t t59 = gm_l11;
                        gm_l10 = t59;
                    }
                    uint8_t t60 = gm_l10;
                    gm_l7 = t60;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 199, 16);
            }
gm_lb3:;
            uint8_t t61 = gm_l7;
            if (t61) {
                {
                    void * t62 = gm_l0;
                    uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&F.l3));
                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 80));
                    void * t65 = gm_l5;
                    gm_t6f9getr6gcpr t66;
                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), t63);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 4), t64);
                    GM_ST(void *, ((uint8_t *)&t66 + 16), t65);
                    gm_t6o9qfcuqmagd t67;
                    GM_ST(uint8_t, (uint8_t *)&t67 + 25, 0);
                    GM_ST(uint16_t, (uint8_t *)&t67 + 26, 0);
                    GM_ST(uint32_t, (uint8_t *)&t67 + 28, 0);
                    GM_ST(gm_t6f9getr6gcpr, ((uint8_t *)&t67), t66);
                    ((uint8_t *)&t67)[24] = 1;
                    GM_ST(gm_t6o9qfcuqmagd, (((uint8_t *)t62) + 728), t67);
                }
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t68 = gm_l0;
            void * t69 = gm_l5;
            gm_t88rcucg1b7uk t70 = gm_l2;
            void * t71 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t68, t69, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t71;
            goto gm_fret;
            gm_l8 = ((void *)0);
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((void *)0);
        goto gm_fret;
        gm_l8 = ((void *)0);
    }
gm_lb1:;
    void * t72 = gm_l8;
    F.ret = t72;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_spread_source_fields_5csral7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2) {
    struct gm_fr_spread_source_fields_5csral7 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* vt */
    void * gm_l2; /* e */
    gm_b16_8 gm_l4; /* elems */
    gm_b16_8 gm_l5; /* names */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_b16_8 gm_l9; /* n */
    gm_b16_8 gm_l10; /* fs */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 880u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l14;
    gm_tf1bjg81u0glv gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_7gsrufb((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t14;
    }
    {
        {
            {
                void * t15 = gm_l0;
                void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                void * t17 = (void *)(((uint8_t *)t16) + 8);
                gm_t88rcucg1b7uk t18 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t17, GM_CONV(gm_csguankko4lmhd, t18));
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)12ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
            gm_l4 = t21;
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l14) + 8) + 16));
            gm_l5 = t22;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t24 = (t23 > ((uint64_t)0ULL));
            if (!t24) {
                goto gm_lb2;
            }
            gm_b16_8 t25 = gm_l5;
            gm_l6 = t25;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t29 = gm_l7;
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t32 = gm_l7;
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 16));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l15 + 0), t29);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l15 + 8), t33);
                        {
                            {
                                uint64_t t34 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                gm_l8 = t34;
                                gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                gm_l9 = t35;
                                void * t36 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t37 = gm_l9;
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t40 = gm_l8;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src7nt72u848oha, 65, 74);
                                gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                                gm_tep2drsl9408b t42;
                                GM_ST(uint32_t, (uint8_t *)&t42 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t37);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42 + 16), t41);
                                gm_b0_1 t43 = gm_f_push_lnebar3((void *)NULL, cx, NULL, t36, &t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 65, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t44 = gm_l7;
                    uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
                    uint64_t t47 = r45;
                    gm_l7 = t47;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t48);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t49 = gm_l0;
        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
        gm_t88rcucg1b7uk t51 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l16, t50, GM_CONV(gm_csguankko4lmhd, t51));
    }
    uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
    if (t52) {
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
        gm_l10 = t53;
    } else {
        void * t54 = gm_l0;
        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
        void * t56 = (void *)(((uint8_t *)t55) + 8);
        gm_t88rcucg1b7uk t57 = gm_l1;
        uint8_t t58 = gm_f_is_error_8k27gd1(t56, GM_CONV(gm_csguankko4lmhd, t57));
        uint8_t t59 = (uint8_t)!t58;
        if (t59) {
            void * t60 = gm_l0;
            void * t61 = gm_l2;
            gm_tl874t2atnlh3 t62 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t61) + 80));
            void * t63 = gm_l0;
            gm_t88rcucg1b7uk t64 = gm_l1;
            gm_b16_8 t65 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t66;
            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t65);
            gm_b16_8 t67 = gm_f_format_a07tfib((void *)NULL, cx, NULL, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
            gm_b0_1 t69 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t60, t62, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t70 = gm_l10;
    gm_l11 = t70;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t71 = gm_l12;
            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t73 = (t71 < t72);
            if (!t73) {
                goto gm_lb8;
            }
            {
                void * t74 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t76 = gm_l12;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t74) + (uintptr_t)t76 * 40), 40);
                        }
                        {
                            void * t77 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 16));
                            gm_tep2drsl9408b t80;
                            GM_ST(uint32_t, (uint8_t *)&t80 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t78);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t80 + 16), t79);
                            gm_b0_1 t81 = gm_f_push_lnebar3((void *)NULL, cx, NULL, t77, &t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 72, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t82 = gm_l12;
            uint64_t r83; bool o84 = __builtin_add_overflow(t82, ((uint64_t)1ULL), &r83);
            uint64_t t85 = r83;
            gm_l12 = t85;
        }
    }
gm_lb8:;
    {
        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t86);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_strip_wrappers_e5thpib(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_strip_wrappers_e5thpib F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t0 */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* i */
    gm_t88rcucg1b7uk gm_l4; /* ok */
    GM_STACK_CHECK_SHALLOW(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_t53at80pfdus3 gm_l5;
    gm_t88rcucg1b7uk t9 = gm_l1;
    gm_l2 = t9;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = GM_LD(void *, (((uint8_t *)t10) + 384));
                void * t12 = (void *)(((uint8_t *)t11) + 8);
                gm_t88rcucg1b7uk t13 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l5, t12, GM_CONV(gm_csguankko4lmhd, t13));
                {
                    {
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t15 = (uint8_t)(t14 == ((uint8_t)13ULL));
                        if (!t15) {
                            goto gm_lb5;
                        }
                        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                        gm_l3 = t16;
                        gm_t88rcucg1b7uk t17 = gm_l3;
                        gm_l2 = t17;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t19 = (uint8_t)(t18 == ((uint8_t)14ULL));
                        if (!t19) {
                            goto gm_lb6;
                        }
                        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 4));
                        gm_l4 = t20;
                        gm_t88rcucg1b7uk t21 = gm_l4;
                        gm_l2 = t21;
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        gm_t88rcucg1b7uk t22 = gm_l2;
                        F.ret = t22;
                        goto gm_fret;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 9, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
