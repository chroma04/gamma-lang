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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
struct gm_fr_exhausted_390002a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_crckf8e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_r9r5644 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_raw_4ag1s1i {
    gm_frame h;
    gm_b0_1 ret;
};
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_crckf8e(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_r9r5644(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sb9n84p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sj8os3n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
extern const uint8_t gm_s1okgcsikv9p1[38];
extern const uint8_t gm_sidpdvffdra02[14];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_390002a F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_node *pn4 = gm_find(cx, 587034433);
    if (!pn4) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 33, 37);
    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn4->clauses[1])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_390002a F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_390002a_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_390002a F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_390002a(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_crckf8e(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_crckf8e F;
    gm_t2cmv53p8kr8d gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sidpdvffdra02));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), gm_srcf5u59b6eh8ac, 42, 37);
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_r9r5644(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_r9r5644 F;
    gm_t2cmv53p8kr8d gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s1okgcsikv9p1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), gm_srcf5u59b6eh8ac, 57, 37);
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    struct gm_fr_regrow_raw_4ag1s1i F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    void * gm_l2; /* tail */
    uint64_t gm_l3; /* tail_len */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* align */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* new_cap */
    uint8_t gm_l8; /* in_block */
    void * gm_l9; /* remap */
    void * gm_l10; /* p */
    void * gm_l11; /* raw */
    void * gm_l12; /* p */
    GM_STACK_CHECK(&F, 1781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
        gm_l6 = t15;
        uint64_t t16 = gm_l1;
        uint64_t t17 = gm_l6;
        uint64_t r18; bool o19 = __builtin_sub_overflow(((uint64_t)18446744073709551615ULL), t17, &r18);
        if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 47, 16);
        uint64_t t20 = r18;
        uint8_t t21 = (t16 > t20);
        if (t21) {
            uint64_t t22 = gm_l5;
            gm_node *pn23 = gm_find(cx, 587034433);
            if (!pn23) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 47, 40);
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn23->clauses[1])(pn23->env, pn23->hctx, pn23, ((uint64_t)18446744073709551615ULL), t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        uint64_t t24 = gm_l6;
        uint64_t t25 = gm_l1;
        uint64_t r26; bool o27 = __builtin_add_overflow(t24, t25, &r26);
        if (o27) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 48, 16);
        uint64_t t28 = r26;
        gm_l7 = t28;
        {
            {
                void * t29 = gm_l0;
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 49, 17);
                uint64_t t31 = (uint64_t)(((uint64_t)18446744073709551615ULL) / ((uint64_t)2ULL));
                uint8_t t32 = (t30 <= t31);
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = gm_l0;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 16));
                uint64_t r35; bool o36 = __builtin_mul_overflow(t34, ((uint64_t)2ULL), &r35);
                if (o36) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 43);
                uint64_t t37 = r35;
                uint64_t t38 = gm_l7;
                uint8_t t39 = (t37 > t38);
                if (!t39) {
                    goto gm_lb2;
                }
                void * t40 = gm_l0;
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t40) + 16));
                uint64_t r42; bool o43 = __builtin_mul_overflow(t41, ((uint64_t)2ULL), &r42);
                if (o43) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 75);
                uint64_t t44 = r42;
                gm_l7 = t44;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t45 = gm_l0;
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 16));
                uint8_t t47 = ((t46 == ((uint64_t)0ULL)));
                if (!t47) {
                    goto gm_lb4;
                }
                uint64_t t48 = gm_l7;
                uint8_t t49 = (t48 < ((uint64_t)4ULL));
                if (!t49) {
                    goto gm_lb4;
                }
                gm_l7 = ((uint64_t)4ULL);
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint64_t t50 = gm_l4;
                uint8_t t51 = (t50 > ((uint64_t)0ULL));
                if (!t51) {
                    goto gm_lb6;
                }
                uint64_t t52 = gm_l7;
                uint64_t t53 = gm_l4;
                if (t53 == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 51, 31);
                uint64_t t54 = (uint64_t)(((uint64_t)18446744073709551615ULL) / t53);
                uint8_t t55 = (t52 > t54);
                if (!t55) {
                    goto gm_lb6;
                }
                uint64_t t56 = gm_l5;
                gm_node *pn57 = gm_find(cx, 587034433);
                if (!pn57) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 51, 58);
                ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn57->clauses[1])(pn57->env, pn57->hctx, pn57, ((uint64_t)18446744073709551615ULL), t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
gm_lb6:;
        }
gm_lb5:;
        {
            {
                void * t58 = gm_l0;
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 16));
                uint8_t t60 = (t59 > ((uint64_t)0ULL));
                if (!t60) {
                    goto gm_lb8;
                }
                void * t61 = gm_l0;
                void * t62 = GM_LD(void *, ((((uint8_t *)t61) + 24) + 8));
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                void * t64 = gm_l0;
                void * t65 = GM_LD(void *, (((uint8_t *)t64) + 24));
                void * t66 = gm_l0;
                void * t67 = GM_LD(void *, ((uint8_t *)t66));
                uint64_t t68 = gm_l4;
                void * t69 = gm_l0;
                uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 16));
                uint64_t r71; bool o72 = __builtin_mul_overflow(t68, t70, &r71);
                if (o72) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 67);
                uint64_t t73 = r71;
                uint64_t t74 = gm_l4;
                uint64_t t75 = gm_l7;
                uint64_t r76; bool o77 = __builtin_mul_overflow(t74, t75, &r76);
                if (o77) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 81);
                uint64_t t78 = r76;
                uint64_t t79 = gm_l5;
                void * t80 = t63;
                uint8_t t81;
                t81 = ((uint8_t (*)(void *, void *, uint64_t, uint64_t, uint64_t))t80)(t65, t67, t73, t78, t79);
                if (!t81) {
                    goto gm_lb8;
                }
                void * t82 = gm_l0;
                void * t83 = GM_LD(void *, ((uint8_t *)t82));
                uint64_t t84 = gm_l6;
                uint64_t t85 = gm_l4;
                uint64_t r86; bool o87 = __builtin_mul_overflow(t84, t85, &r86);
                if (o87) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 33);
                uint64_t t88 = r86;
                uint64_t t89 = gm_l6;
                uint64_t t90 = gm_l3;
                uint64_t r91; bool o92 = __builtin_add_overflow(t89, t90, &r91);
                if (o92) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 55, 44);
                uint64_t t93 = r91;
                uint64_t t94 = gm_l4;
                uint64_t r95; bool o96 = __builtin_mul_overflow(t93, t94, &r95);
                if (o96) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 43);
                uint64_t t97 = r95;
                uint64_t t98 = ((uintptr_t)t97) - (uintptr_t)t88;
                gm_b16_8 t99;
                GM_ST(void *, (uint8_t *)&t99, (void *)(((uint8_t *)t83 + (uintptr_t)t88 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(t98));
                void * t100 = gm_l2;
                uint64_t t101 = gm_l3;
                uint64_t t102 = gm_l4;
                uint64_t r103; bool o104 = __builtin_mul_overflow(t101, t102, &r103);
                if (o104) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 75);
                uint64_t t105 = r103;
                uint64_t t106 = ((uintptr_t)t105) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t107;
                GM_ST(void *, (uint8_t *)&t107, (void *)(((uint8_t *)t100 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(t106));
                if (GM_LD(uintptr_t, ((uint8_t *)&t99) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t99)), GM_LD(void *, ((uint8_t *)&t107)), GM_LD(uintptr_t, ((uint8_t *)&t99) + 8) * 1);
                void * t108 = gm_l0;
                uint64_t t109 = gm_l7;
                GM_ST(uint64_t, (((uint8_t *)t108) + 16), t109);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        void * t110 = gm_l2;
        uint64_t t111 = (uintptr_t)t110;
        void * t112 = gm_l0;
        void * t113 = GM_LD(void *, ((uint8_t *)t112));
        uint64_t t114 = (uintptr_t)t113;
        uint8_t t115 = (t111 >= t114);
        if (t115) {
            void * t116 = gm_l2;
            uint64_t t117 = (uintptr_t)t116;
            void * t118 = gm_l0;
            void * t119 = GM_LD(void *, ((uint8_t *)t118));
            uint64_t t120 = (uintptr_t)t119;
            uint64_t t121 = gm_l4;
            void * t122 = gm_l0;
            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)t122) + 16));
            uint64_t r124; bool o125 = __builtin_mul_overflow(t121, t123, &r124);
            if (o125) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 61, 90);
            uint64_t t126 = r124;
            uint64_t r127; bool o128 = __builtin_add_overflow(t120, t126, &r127);
            if (o128) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 61, 69);
            uint64_t t129 = r127;
            uint8_t t130 = (t117 < t129);
            gm_l13 = t130;
        } else {
            gm_l13 = ((uint8_t)0);
        }
        uint8_t t131 = gm_l13;
        gm_l8 = t131;
        {
            {
                void * t132 = gm_l0;
                uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)t132) + 16));
                uint8_t t134 = (t133 > ((uint64_t)0ULL));
                if (!t134) {
                    goto gm_lb10;
                }
                uint8_t t135 = gm_l8;
                uint8_t t136 = (uint8_t)!t135;
                if (!t136) {
                    goto gm_lb10;
                }
                void * t137 = gm_l0;
                void * t138 = GM_LD(void *, ((((uint8_t *)t137) + 24) + 8));
                uint8_t t139 = (uint8_t)(GM_LD(void *, (((uint8_t *)t138) + 24)) != 0);
                if (!t139) {
                    goto gm_lb10;
                }
                void * t140 = GM_LD(void *, (((uint8_t *)t138) + 24));
                gm_l9 = t140;
                {
                    {
                        void * t141 = gm_l9;
                        void * t142 = gm_l0;
                        void * t143 = GM_LD(void *, (((uint8_t *)t142) + 24));
                        void * t144 = gm_l0;
                        void * t145 = GM_LD(void *, ((uint8_t *)t144));
                        uint64_t t146 = gm_l4;
                        void * t147 = gm_l0;
                        uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)t147) + 16));
                        uint64_t r149; bool o150 = __builtin_mul_overflow(t146, t148, &r149);
                        if (o150) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 51);
                        uint64_t t151 = r149;
                        uint64_t t152 = gm_l4;
                        uint64_t t153 = gm_l7;
                        uint64_t r154; bool o155 = __builtin_mul_overflow(t152, t153, &r154);
                        if (o155) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 65);
                        uint64_t t156 = r154;
                        uint64_t t157 = gm_l5;
                        void * t158 = t141;
                        void * t159;
                        t159 = ((void * (*)(void *, void *, uint64_t, uint64_t, uint64_t))t158)(t143, t145, t151, t156, t157);
                        gm_l14 = t159;
                        uint8_t t160 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (!t160) {
                            goto gm_lb12;
                        }
                        void * t161 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l10 = t161;
                        void * t162 = gm_l10;
                        uint64_t t163 = gm_l6;
                        uint64_t t164 = gm_l4;
                        uint64_t r165; bool o166 = __builtin_mul_overflow(t163, t164, &r165);
                        if (o166) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 27);
                        uint64_t t167 = r165;
                        uint64_t t168 = gm_l6;
                        uint64_t t169 = gm_l3;
                        uint64_t r170; bool o171 = __builtin_add_overflow(t168, t169, &r170);
                        if (o171) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 64, 38);
                        uint64_t t172 = r170;
                        uint64_t t173 = gm_l4;
                        uint64_t r174; bool o175 = __builtin_mul_overflow(t172, t173, &r174);
                        if (o175) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 37);
                        uint64_t t176 = r174;
                        uint64_t t177 = ((uintptr_t)t176) - (uintptr_t)t167;
                        gm_b16_8 t178;
                        GM_ST(void *, (uint8_t *)&t178, (void *)(((uint8_t *)t162 + (uintptr_t)t167 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(t177));
                        void * t179 = gm_l2;
                        uint64_t t180 = gm_l3;
                        uint64_t t181 = gm_l4;
                        uint64_t r182; bool o183 = __builtin_mul_overflow(t180, t181, &r182);
                        if (o183) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 69);
                        uint64_t t184 = r182;
                        uint64_t t185 = ((uintptr_t)t184) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t186;
                        GM_ST(void *, (uint8_t *)&t186, (void *)(((uint8_t *)t179 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(t185));
                        if (GM_LD(uintptr_t, ((uint8_t *)&t178) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t178)), GM_LD(void *, ((uint8_t *)&t186)), GM_LD(uintptr_t, ((uint8_t *)&t178) + 8) * 1);
                        void * t187 = gm_l0;
                        void * t188 = gm_l10;
                        uint64_t t189 = gm_l6;
                        uint64_t t190 = ((uintptr_t)t189) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t191;
                        GM_ST(void *, (uint8_t *)&t191, (void *)(((uint8_t *)t188 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t191 + 8, (uintptr_t)(t190));
                        GM_ST(gm_b16_8, ((uint8_t *)t187), t191);
                        void * t192 = gm_l0;
                        uint64_t t193 = gm_l7;
                        GM_ST(uint64_t, (((uint8_t *)t192) + 16), t193);
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        void * t194 = gm_l0;
        void * t195 = GM_LD(void *, ((((uint8_t *)t194) + 24) + 8));
        void * t196 = GM_LD(void *, ((uint8_t *)t195));
        void * t197 = gm_l0;
        void * t198 = GM_LD(void *, (((uint8_t *)t197) + 24));
        uint64_t t199 = gm_l4;
        uint64_t t200 = gm_l7;
        uint64_t r201; bool o202 = __builtin_mul_overflow(t199, t200, &r201);
        if (o202) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 43);
        uint64_t t203 = r201;
        uint64_t t204 = gm_l5;
        void * t205 = t196;
        void * t206;
        t206 = ((void * (*)(void *, uint64_t, uint64_t))t205)(t198, t203, t204);
        gm_l15 = t206;
        uint8_t t207 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
        if (t207) {
            void * t208 = GM_LD(void *, ((uint8_t *)&gm_l15));
            gm_l11 = t208;
        } else {
            uint64_t t209 = gm_l4;
            uint64_t t210 = gm_l7;
            uint64_t r211; bool o212 = __builtin_mul_overflow(t209, t210, &r211);
            if (o212) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 85);
            uint64_t t213 = r211;
            uint64_t t214 = gm_l5;
            gm_node *pn215 = gm_find(cx, 587034433);
            if (!pn215) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 70, 69);
            ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn215->clauses[1])(pn215->env, pn215->hctx, pn215, t213, t214);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t216 = gm_l11;
        gm_l12 = t216;
        void * t217 = gm_l12;
        uint64_t t218 = gm_l6;
        uint64_t t219 = gm_l4;
        uint64_t r220; bool o221 = __builtin_mul_overflow(t218, t219, &r220);
        if (o221) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 22);
        uint64_t t222 = r220;
        uint64_t t223 = ((uintptr_t)t222) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t224;
        GM_ST(void *, (uint8_t *)&t224, (void *)(((uint8_t *)t217 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t224 + 8, (uintptr_t)(t223));
        void * t225 = gm_l0;
        void * t226 = GM_LD(void *, ((uint8_t *)t225));
        uint64_t t227 = gm_l6;
        uint64_t t228 = gm_l4;
        uint64_t r229; bool o230 = __builtin_mul_overflow(t227, t228, &r229);
        if (o230) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 48);
        uint64_t t231 = r229;
        uint64_t t232 = ((uintptr_t)t231) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t233;
        GM_ST(void *, (uint8_t *)&t233, (void *)(((uint8_t *)t226 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t233 + 8, (uintptr_t)(t232));
        gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&t233));
        if (GM_LD(uintptr_t, ((uint8_t *)&t224) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t224)), GM_LD(void *, ((uint8_t *)&t234)), GM_LD(uintptr_t, ((uint8_t *)&t224) + 8) * 1);
        void * t235 = gm_l12;
        uint64_t t236 = gm_l6;
        uint64_t t237 = gm_l4;
        uint64_t r238; bool o239 = __builtin_mul_overflow(t236, t237, &r238);
        if (o239) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 19);
        uint64_t t240 = r238;
        uint64_t t241 = gm_l6;
        uint64_t t242 = gm_l3;
        uint64_t r243; bool o244 = __builtin_add_overflow(t241, t242, &r243);
        if (o244) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 73, 30);
        uint64_t t245 = r243;
        uint64_t t246 = gm_l4;
        uint64_t r247; bool o248 = __builtin_mul_overflow(t245, t246, &r247);
        if (o248) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 29);
        uint64_t t249 = r247;
        uint64_t t250 = ((uintptr_t)t249) - (uintptr_t)t240;
        gm_b16_8 t251;
        GM_ST(void *, (uint8_t *)&t251, (void *)(((uint8_t *)t235 + (uintptr_t)t240 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t251 + 8, (uintptr_t)(t250));
        void * t252 = gm_l2;
        uint64_t t253 = gm_l3;
        uint64_t t254 = gm_l4;
        uint64_t r255; bool o256 = __builtin_mul_overflow(t253, t254, &r255);
        if (o256) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 61);
        uint64_t t257 = r255;
        uint64_t t258 = ((uintptr_t)t257) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t252 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        if (GM_LD(uintptr_t, ((uint8_t *)&t251) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t251)), GM_LD(void *, ((uint8_t *)&t259)), GM_LD(uintptr_t, ((uint8_t *)&t251) + 8) * 1);
        void * t260 = gm_l0;
        uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)t260) + 16));
        uint8_t t262 = (t261 > ((uint64_t)0ULL));
        if (t262) {
            void * t263 = gm_l0;
            void * t264 = GM_LD(void *, ((((uint8_t *)t263) + 24) + 8));
            void * t265 = GM_LD(void *, (((uint8_t *)t264) + 16));
            void * t266 = gm_l0;
            void * t267 = GM_LD(void *, (((uint8_t *)t266) + 24));
            void * t268 = gm_l0;
            void * t269 = GM_LD(void *, ((uint8_t *)t268));
            uint64_t t270 = gm_l4;
            void * t271 = gm_l0;
            uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)t271) + 16));
            uint64_t r273; bool o274 = __builtin_mul_overflow(t270, t272, &r273);
            if (o274) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 74, 63);
            uint64_t t275 = r273;
            uint64_t t276 = gm_l5;
            void * t277 = t265;
            gm_b0_1 t278;
            ((void (*)(void *, void *, uint64_t, uint64_t))t277)(t267, t269, t275, t276);
        }
    }
    {
        void * t279 = gm_l0;
        void * t280 = gm_l12;
        uint64_t t281 = gm_l6;
        uint64_t t282 = ((uintptr_t)t281) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t283;
        GM_ST(void *, (uint8_t *)&t283, (void *)(((uint8_t *)t280 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(t282));
        GM_ST(gm_b16_8, ((uint8_t *)t279), t283);
        void * t284 = gm_l0;
        uint64_t t285 = gm_l7;
        GM_ST(uint64_t, (((uint8_t *)t284) + 16), t285);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    struct gm_fr_regrow_raw_4ag1s1i F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    void * gm_l2; /* tail */
    uint64_t gm_l3; /* tail_len */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* align */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* new_cap */
    uint8_t gm_l8; /* in_block */
    void * gm_l9; /* remap */
    void * gm_l10; /* p */
    void * gm_l11; /* raw */
    void * gm_l12; /* p */
    GM_STACK_CHECK(&F, 1781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
        gm_l6 = t15;
        uint64_t t16 = gm_l1;
        uint64_t t17 = gm_l6;
        uint64_t r18; bool o19 = __builtin_sub_overflow(((uint64_t)18446744073709551615ULL), t17, &r18);
        if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 47, 16);
        uint64_t t20 = r18;
        uint8_t t21 = (t16 > t20);
        if (t21) {
            uint64_t t22 = gm_l5;
            gm_f_exhausted_390002a_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), ((uint64_t)18446744073709551615ULL), t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        uint64_t t23 = gm_l6;
        uint64_t t24 = gm_l1;
        uint64_t r25; bool o26 = __builtin_add_overflow(t23, t24, &r25);
        if (o26) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 48, 16);
        uint64_t t27 = r25;
        gm_l7 = t27;
        {
            {
                void * t28 = gm_l0;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 16));
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 49, 17);
                uint64_t t30 = (uint64_t)(((uint64_t)18446744073709551615ULL) / ((uint64_t)2ULL));
                uint8_t t31 = (t29 <= t30);
                if (!t31) {
                    goto gm_lb2;
                }
                void * t32 = gm_l0;
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 16));
                uint64_t r34; bool o35 = __builtin_mul_overflow(t33, ((uint64_t)2ULL), &r34);
                if (o35) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 43);
                uint64_t t36 = r34;
                uint64_t t37 = gm_l7;
                uint8_t t38 = (t36 > t37);
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                uint64_t r41; bool o42 = __builtin_mul_overflow(t40, ((uint64_t)2ULL), &r41);
                if (o42) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 75);
                uint64_t t43 = r41;
                gm_l7 = t43;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t44 = gm_l0;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 16));
                uint8_t t46 = ((t45 == ((uint64_t)0ULL)));
                if (!t46) {
                    goto gm_lb4;
                }
                uint64_t t47 = gm_l7;
                uint8_t t48 = (t47 < ((uint64_t)4ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                gm_l7 = ((uint64_t)4ULL);
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint64_t t49 = gm_l4;
                uint8_t t50 = (t49 > ((uint64_t)0ULL));
                if (!t50) {
                    goto gm_lb6;
                }
                uint64_t t51 = gm_l7;
                uint64_t t52 = gm_l4;
                if (t52 == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 51, 31);
                uint64_t t53 = (uint64_t)(((uint64_t)18446744073709551615ULL) / t52);
                uint8_t t54 = (t51 > t53);
                if (!t54) {
                    goto gm_lb6;
                }
                uint64_t t55 = gm_l5;
                gm_f_exhausted_390002a_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), ((uint64_t)18446744073709551615ULL), t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
gm_lb6:;
        }
gm_lb5:;
        {
            {
                void * t56 = gm_l0;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 16));
                uint8_t t58 = (t57 > ((uint64_t)0ULL));
                if (!t58) {
                    goto gm_lb8;
                }
                void * t59 = gm_l0;
                void * t60 = GM_LD(void *, ((((uint8_t *)t59) + 24) + 8));
                void * t61 = GM_LD(void *, (((uint8_t *)t60) + 8));
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 24));
                void * t64 = gm_l0;
                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                uint64_t t66 = gm_l4;
                void * t67 = gm_l0;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 16));
                uint64_t r69; bool o70 = __builtin_mul_overflow(t66, t68, &r69);
                if (o70) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 67);
                uint64_t t71 = r69;
                uint64_t t72 = gm_l4;
                uint64_t t73 = gm_l7;
                uint64_t r74; bool o75 = __builtin_mul_overflow(t72, t73, &r74);
                if (o75) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 81);
                uint64_t t76 = r74;
                uint64_t t77 = gm_l5;
                void * t78 = t61;
                uint8_t t79;
                t79 = ((uint8_t (*)(void *, void *, uint64_t, uint64_t, uint64_t))t78)(t63, t65, t71, t76, t77);
                if (!t79) {
                    goto gm_lb8;
                }
                void * t80 = gm_l0;
                void * t81 = GM_LD(void *, ((uint8_t *)t80));
                uint64_t t82 = gm_l6;
                uint64_t t83 = gm_l4;
                uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                if (o85) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 33);
                uint64_t t86 = r84;
                uint64_t t87 = gm_l6;
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t87, t88, &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 55, 44);
                uint64_t t91 = r89;
                uint64_t t92 = gm_l4;
                uint64_t r93; bool o94 = __builtin_mul_overflow(t91, t92, &r93);
                if (o94) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 43);
                uint64_t t95 = r93;
                uint64_t t96 = ((uintptr_t)t95) - (uintptr_t)t86;
                gm_b16_8 t97;
                GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t81 + (uintptr_t)t86 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
                void * t98 = gm_l2;
                uint64_t t99 = gm_l3;
                uint64_t t100 = gm_l4;
                uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                if (o102) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 75);
                uint64_t t103 = r101;
                uint64_t t104 = ((uintptr_t)t103) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t105;
                GM_ST(void *, (uint8_t *)&t105, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(t104));
                if (GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t97)), GM_LD(void *, ((uint8_t *)&t105)), GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) * 1);
                void * t106 = gm_l0;
                uint64_t t107 = gm_l7;
                GM_ST(uint64_t, (((uint8_t *)t106) + 16), t107);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        void * t108 = gm_l2;
        uint64_t t109 = (uintptr_t)t108;
        void * t110 = gm_l0;
        void * t111 = GM_LD(void *, ((uint8_t *)t110));
        uint64_t t112 = (uintptr_t)t111;
        uint8_t t113 = (t109 >= t112);
        if (t113) {
            void * t114 = gm_l2;
            uint64_t t115 = (uintptr_t)t114;
            void * t116 = gm_l0;
            void * t117 = GM_LD(void *, ((uint8_t *)t116));
            uint64_t t118 = (uintptr_t)t117;
            uint64_t t119 = gm_l4;
            void * t120 = gm_l0;
            uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 16));
            uint64_t r122; bool o123 = __builtin_mul_overflow(t119, t121, &r122);
            if (o123) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 61, 90);
            uint64_t t124 = r122;
            uint64_t r125; bool o126 = __builtin_add_overflow(t118, t124, &r125);
            if (o126) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 61, 69);
            uint64_t t127 = r125;
            uint8_t t128 = (t115 < t127);
            gm_l13 = t128;
        } else {
            gm_l13 = ((uint8_t)0);
        }
        uint8_t t129 = gm_l13;
        gm_l8 = t129;
        {
            {
                void * t130 = gm_l0;
                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 16));
                uint8_t t132 = (t131 > ((uint64_t)0ULL));
                if (!t132) {
                    goto gm_lb10;
                }
                uint8_t t133 = gm_l8;
                uint8_t t134 = (uint8_t)!t133;
                if (!t134) {
                    goto gm_lb10;
                }
                void * t135 = gm_l0;
                void * t136 = GM_LD(void *, ((((uint8_t *)t135) + 24) + 8));
                uint8_t t137 = (uint8_t)(GM_LD(void *, (((uint8_t *)t136) + 24)) != 0);
                if (!t137) {
                    goto gm_lb10;
                }
                void * t138 = GM_LD(void *, (((uint8_t *)t136) + 24));
                gm_l9 = t138;
                {
                    {
                        void * t139 = gm_l9;
                        void * t140 = gm_l0;
                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 24));
                        void * t142 = gm_l0;
                        void * t143 = GM_LD(void *, ((uint8_t *)t142));
                        uint64_t t144 = gm_l4;
                        void * t145 = gm_l0;
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)t145) + 16));
                        uint64_t r147; bool o148 = __builtin_mul_overflow(t144, t146, &r147);
                        if (o148) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 51);
                        uint64_t t149 = r147;
                        uint64_t t150 = gm_l4;
                        uint64_t t151 = gm_l7;
                        uint64_t r152; bool o153 = __builtin_mul_overflow(t150, t151, &r152);
                        if (o153) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 65);
                        uint64_t t154 = r152;
                        uint64_t t155 = gm_l5;
                        void * t156 = t139;
                        void * t157;
                        t157 = ((void * (*)(void *, void *, uint64_t, uint64_t, uint64_t))t156)(t141, t143, t149, t154, t155);
                        gm_l14 = t157;
                        uint8_t t158 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (!t158) {
                            goto gm_lb12;
                        }
                        void * t159 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l10 = t159;
                        void * t160 = gm_l10;
                        uint64_t t161 = gm_l6;
                        uint64_t t162 = gm_l4;
                        uint64_t r163; bool o164 = __builtin_mul_overflow(t161, t162, &r163);
                        if (o164) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 27);
                        uint64_t t165 = r163;
                        uint64_t t166 = gm_l6;
                        uint64_t t167 = gm_l3;
                        uint64_t r168; bool o169 = __builtin_add_overflow(t166, t167, &r168);
                        if (o169) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 64, 38);
                        uint64_t t170 = r168;
                        uint64_t t171 = gm_l4;
                        uint64_t r172; bool o173 = __builtin_mul_overflow(t170, t171, &r172);
                        if (o173) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 37);
                        uint64_t t174 = r172;
                        uint64_t t175 = ((uintptr_t)t174) - (uintptr_t)t165;
                        gm_b16_8 t176;
                        GM_ST(void *, (uint8_t *)&t176, (void *)(((uint8_t *)t160 + (uintptr_t)t165 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(t175));
                        void * t177 = gm_l2;
                        uint64_t t178 = gm_l3;
                        uint64_t t179 = gm_l4;
                        uint64_t r180; bool o181 = __builtin_mul_overflow(t178, t179, &r180);
                        if (o181) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 69);
                        uint64_t t182 = r180;
                        uint64_t t183 = ((uintptr_t)t182) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t184;
                        GM_ST(void *, (uint8_t *)&t184, (void *)(((uint8_t *)t177 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t184 + 8, (uintptr_t)(t183));
                        if (GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t176)), GM_LD(void *, ((uint8_t *)&t184)), GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) * 1);
                        void * t185 = gm_l0;
                        void * t186 = gm_l10;
                        uint64_t t187 = gm_l6;
                        uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t189;
                        GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t186 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                        GM_ST(gm_b16_8, ((uint8_t *)t185), t189);
                        void * t190 = gm_l0;
                        uint64_t t191 = gm_l7;
                        GM_ST(uint64_t, (((uint8_t *)t190) + 16), t191);
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, ((((uint8_t *)t192) + 24) + 8));
        void * t194 = GM_LD(void *, ((uint8_t *)t193));
        void * t195 = gm_l0;
        void * t196 = GM_LD(void *, (((uint8_t *)t195) + 24));
        uint64_t t197 = gm_l4;
        uint64_t t198 = gm_l7;
        uint64_t r199; bool o200 = __builtin_mul_overflow(t197, t198, &r199);
        if (o200) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 43);
        uint64_t t201 = r199;
        uint64_t t202 = gm_l5;
        void * t203 = t194;
        void * t204;
        t204 = ((void * (*)(void *, uint64_t, uint64_t))t203)(t196, t201, t202);
        gm_l15 = t204;
        uint8_t t205 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
        if (t205) {
            void * t206 = GM_LD(void *, ((uint8_t *)&gm_l15));
            gm_l11 = t206;
        } else {
            uint64_t t207 = gm_l4;
            uint64_t t208 = gm_l7;
            uint64_t r209; bool o210 = __builtin_mul_overflow(t207, t208, &r209);
            if (o210) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 85);
            uint64_t t211 = r209;
            uint64_t t212 = gm_l5;
            gm_f_exhausted_390002a_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t211, t212);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t213 = gm_l11;
        gm_l12 = t213;
        void * t214 = gm_l12;
        uint64_t t215 = gm_l6;
        uint64_t t216 = gm_l4;
        uint64_t r217; bool o218 = __builtin_mul_overflow(t215, t216, &r217);
        if (o218) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 22);
        uint64_t t219 = r217;
        uint64_t t220 = ((uintptr_t)t219) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t221;
        GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t214 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
        void * t222 = gm_l0;
        void * t223 = GM_LD(void *, ((uint8_t *)t222));
        uint64_t t224 = gm_l6;
        uint64_t t225 = gm_l4;
        uint64_t r226; bool o227 = __builtin_mul_overflow(t224, t225, &r226);
        if (o227) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 48);
        uint64_t t228 = r226;
        uint64_t t229 = ((uintptr_t)t228) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t230;
        GM_ST(void *, (uint8_t *)&t230, (void *)(((uint8_t *)t223 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(t229));
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
        if (GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t221)), GM_LD(void *, ((uint8_t *)&t231)), GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) * 1);
        void * t232 = gm_l12;
        uint64_t t233 = gm_l6;
        uint64_t t234 = gm_l4;
        uint64_t r235; bool o236 = __builtin_mul_overflow(t233, t234, &r235);
        if (o236) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 19);
        uint64_t t237 = r235;
        uint64_t t238 = gm_l6;
        uint64_t t239 = gm_l3;
        uint64_t r240; bool o241 = __builtin_add_overflow(t238, t239, &r240);
        if (o241) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 73, 30);
        uint64_t t242 = r240;
        uint64_t t243 = gm_l4;
        uint64_t r244; bool o245 = __builtin_mul_overflow(t242, t243, &r244);
        if (o245) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 29);
        uint64_t t246 = r244;
        uint64_t t247 = ((uintptr_t)t246) - (uintptr_t)t237;
        gm_b16_8 t248;
        GM_ST(void *, (uint8_t *)&t248, (void *)(((uint8_t *)t232 + (uintptr_t)t237 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(t247));
        void * t249 = gm_l2;
        uint64_t t250 = gm_l3;
        uint64_t t251 = gm_l4;
        uint64_t r252; bool o253 = __builtin_mul_overflow(t250, t251, &r252);
        if (o253) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 61);
        uint64_t t254 = r252;
        uint64_t t255 = ((uintptr_t)t254) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t256;
        GM_ST(void *, (uint8_t *)&t256, (void *)(((uint8_t *)t249 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(t255));
        if (GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t248)), GM_LD(void *, ((uint8_t *)&t256)), GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) * 1);
        void * t257 = gm_l0;
        uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 16));
        uint8_t t259 = (t258 > ((uint64_t)0ULL));
        if (t259) {
            void * t260 = gm_l0;
            void * t261 = GM_LD(void *, ((((uint8_t *)t260) + 24) + 8));
            void * t262 = GM_LD(void *, (((uint8_t *)t261) + 16));
            void * t263 = gm_l0;
            void * t264 = GM_LD(void *, (((uint8_t *)t263) + 24));
            void * t265 = gm_l0;
            void * t266 = GM_LD(void *, ((uint8_t *)t265));
            uint64_t t267 = gm_l4;
            void * t268 = gm_l0;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)t268) + 16));
            uint64_t r270; bool o271 = __builtin_mul_overflow(t267, t269, &r270);
            if (o271) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 74, 63);
            uint64_t t272 = r270;
            uint64_t t273 = gm_l5;
            void * t274 = t262;
            gm_b0_1 t275;
            ((void (*)(void *, void *, uint64_t, uint64_t))t274)(t264, t266, t272, t273);
        }
    }
    {
        void * t276 = gm_l0;
        void * t277 = gm_l12;
        uint64_t t278 = gm_l6;
        uint64_t t279 = ((uintptr_t)t278) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t280;
        GM_ST(void *, (uint8_t *)&t280, (void *)(((uint8_t *)t277 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(t279));
        GM_ST(gm_b16_8, ((uint8_t *)t276), t280);
        void * t281 = gm_l0;
        uint64_t t282 = gm_l7;
        GM_ST(uint64_t, (((uint8_t *)t281) + 16), t282);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    struct gm_fr_regrow_raw_4ag1s1i F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    void * gm_l2; /* tail */
    uint64_t gm_l3; /* tail_len */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* align */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* new_cap */
    uint8_t gm_l8; /* in_block */
    void * gm_l9; /* remap */
    void * gm_l10; /* p */
    void * gm_l11; /* raw */
    void * gm_l12; /* p */
    GM_STACK_CHECK(&F, 1781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
        gm_l6 = t15;
        uint64_t t16 = gm_l1;
        uint64_t t17 = gm_l6;
        uint64_t r18; bool o19 = __builtin_sub_overflow(((uint64_t)18446744073709551615ULL), t17, &r18);
        if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 47, 16);
        uint64_t t20 = r18;
        uint8_t t21 = (t16 > t20);
        if (t21) {
            uint64_t t22 = gm_l5;
            gm_f_exhausted_390002a_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), ((uint64_t)18446744073709551615ULL), t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        uint64_t t23 = gm_l6;
        uint64_t t24 = gm_l1;
        uint64_t r25; bool o26 = __builtin_add_overflow(t23, t24, &r25);
        if (o26) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 48, 16);
        uint64_t t27 = r25;
        gm_l7 = t27;
        {
            {
                void * t28 = gm_l0;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 16));
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 49, 17);
                uint64_t t30 = (uint64_t)(((uint64_t)18446744073709551615ULL) / ((uint64_t)2ULL));
                uint8_t t31 = (t29 <= t30);
                if (!t31) {
                    goto gm_lb2;
                }
                void * t32 = gm_l0;
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 16));
                uint64_t r34; bool o35 = __builtin_mul_overflow(t33, ((uint64_t)2ULL), &r34);
                if (o35) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 43);
                uint64_t t36 = r34;
                uint64_t t37 = gm_l7;
                uint8_t t38 = (t36 > t37);
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                uint64_t r41; bool o42 = __builtin_mul_overflow(t40, ((uint64_t)2ULL), &r41);
                if (o42) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 75);
                uint64_t t43 = r41;
                gm_l7 = t43;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t44 = gm_l0;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 16));
                uint8_t t46 = ((t45 == ((uint64_t)0ULL)));
                if (!t46) {
                    goto gm_lb4;
                }
                uint64_t t47 = gm_l7;
                uint8_t t48 = (t47 < ((uint64_t)4ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                gm_l7 = ((uint64_t)4ULL);
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint64_t t49 = gm_l4;
                uint8_t t50 = (t49 > ((uint64_t)0ULL));
                if (!t50) {
                    goto gm_lb6;
                }
                uint64_t t51 = gm_l7;
                uint64_t t52 = gm_l4;
                if (t52 == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 51, 31);
                uint64_t t53 = (uint64_t)(((uint64_t)18446744073709551615ULL) / t52);
                uint8_t t54 = (t51 > t53);
                if (!t54) {
                    goto gm_lb6;
                }
                uint64_t t55 = gm_l5;
                gm_f_exhausted_390002a_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), ((uint64_t)18446744073709551615ULL), t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
gm_lb6:;
        }
gm_lb5:;
        {
            {
                void * t56 = gm_l0;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 16));
                uint8_t t58 = (t57 > ((uint64_t)0ULL));
                if (!t58) {
                    goto gm_lb8;
                }
                void * t59 = gm_l0;
                void * t60 = GM_LD(void *, ((((uint8_t *)t59) + 24) + 8));
                void * t61 = GM_LD(void *, (((uint8_t *)t60) + 8));
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 24));
                void * t64 = gm_l0;
                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                uint64_t t66 = gm_l4;
                void * t67 = gm_l0;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 16));
                uint64_t r69; bool o70 = __builtin_mul_overflow(t66, t68, &r69);
                if (o70) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 67);
                uint64_t t71 = r69;
                uint64_t t72 = gm_l4;
                uint64_t t73 = gm_l7;
                uint64_t r74; bool o75 = __builtin_mul_overflow(t72, t73, &r74);
                if (o75) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 81);
                uint64_t t76 = r74;
                uint64_t t77 = gm_l5;
                void * t78 = t61;
                uint8_t t79;
                t79 = ((uint8_t (*)(void *, void *, uint64_t, uint64_t, uint64_t))t78)(t63, t65, t71, t76, t77);
                if (!t79) {
                    goto gm_lb8;
                }
                void * t80 = gm_l0;
                void * t81 = GM_LD(void *, ((uint8_t *)t80));
                uint64_t t82 = gm_l6;
                uint64_t t83 = gm_l4;
                uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                if (o85) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 33);
                uint64_t t86 = r84;
                uint64_t t87 = gm_l6;
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t87, t88, &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 55, 44);
                uint64_t t91 = r89;
                uint64_t t92 = gm_l4;
                uint64_t r93; bool o94 = __builtin_mul_overflow(t91, t92, &r93);
                if (o94) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 43);
                uint64_t t95 = r93;
                uint64_t t96 = ((uintptr_t)t95) - (uintptr_t)t86;
                gm_b16_8 t97;
                GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t81 + (uintptr_t)t86 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
                void * t98 = gm_l2;
                uint64_t t99 = gm_l3;
                uint64_t t100 = gm_l4;
                uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                if (o102) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 75);
                uint64_t t103 = r101;
                uint64_t t104 = ((uintptr_t)t103) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t105;
                GM_ST(void *, (uint8_t *)&t105, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(t104));
                if (GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t97)), GM_LD(void *, ((uint8_t *)&t105)), GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) * 1);
                void * t106 = gm_l0;
                uint64_t t107 = gm_l7;
                GM_ST(uint64_t, (((uint8_t *)t106) + 16), t107);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        void * t108 = gm_l2;
        uint64_t t109 = (uintptr_t)t108;
        void * t110 = gm_l0;
        void * t111 = GM_LD(void *, ((uint8_t *)t110));
        uint64_t t112 = (uintptr_t)t111;
        uint8_t t113 = (t109 >= t112);
        if (t113) {
            void * t114 = gm_l2;
            uint64_t t115 = (uintptr_t)t114;
            void * t116 = gm_l0;
            void * t117 = GM_LD(void *, ((uint8_t *)t116));
            uint64_t t118 = (uintptr_t)t117;
            uint64_t t119 = gm_l4;
            void * t120 = gm_l0;
            uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 16));
            uint64_t r122; bool o123 = __builtin_mul_overflow(t119, t121, &r122);
            if (o123) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 61, 90);
            uint64_t t124 = r122;
            uint64_t r125; bool o126 = __builtin_add_overflow(t118, t124, &r125);
            if (o126) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 61, 69);
            uint64_t t127 = r125;
            uint8_t t128 = (t115 < t127);
            gm_l13 = t128;
        } else {
            gm_l13 = ((uint8_t)0);
        }
        uint8_t t129 = gm_l13;
        gm_l8 = t129;
        {
            {
                void * t130 = gm_l0;
                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 16));
                uint8_t t132 = (t131 > ((uint64_t)0ULL));
                if (!t132) {
                    goto gm_lb10;
                }
                uint8_t t133 = gm_l8;
                uint8_t t134 = (uint8_t)!t133;
                if (!t134) {
                    goto gm_lb10;
                }
                void * t135 = gm_l0;
                void * t136 = GM_LD(void *, ((((uint8_t *)t135) + 24) + 8));
                uint8_t t137 = (uint8_t)(GM_LD(void *, (((uint8_t *)t136) + 24)) != 0);
                if (!t137) {
                    goto gm_lb10;
                }
                void * t138 = GM_LD(void *, (((uint8_t *)t136) + 24));
                gm_l9 = t138;
                {
                    {
                        void * t139 = gm_l9;
                        void * t140 = gm_l0;
                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 24));
                        void * t142 = gm_l0;
                        void * t143 = GM_LD(void *, ((uint8_t *)t142));
                        uint64_t t144 = gm_l4;
                        void * t145 = gm_l0;
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)t145) + 16));
                        uint64_t r147; bool o148 = __builtin_mul_overflow(t144, t146, &r147);
                        if (o148) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 51);
                        uint64_t t149 = r147;
                        uint64_t t150 = gm_l4;
                        uint64_t t151 = gm_l7;
                        uint64_t r152; bool o153 = __builtin_mul_overflow(t150, t151, &r152);
                        if (o153) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 65);
                        uint64_t t154 = r152;
                        uint64_t t155 = gm_l5;
                        void * t156 = t139;
                        void * t157;
                        t157 = ((void * (*)(void *, void *, uint64_t, uint64_t, uint64_t))t156)(t141, t143, t149, t154, t155);
                        gm_l14 = t157;
                        uint8_t t158 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (!t158) {
                            goto gm_lb12;
                        }
                        void * t159 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l10 = t159;
                        void * t160 = gm_l10;
                        uint64_t t161 = gm_l6;
                        uint64_t t162 = gm_l4;
                        uint64_t r163; bool o164 = __builtin_mul_overflow(t161, t162, &r163);
                        if (o164) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 27);
                        uint64_t t165 = r163;
                        uint64_t t166 = gm_l6;
                        uint64_t t167 = gm_l3;
                        uint64_t r168; bool o169 = __builtin_add_overflow(t166, t167, &r168);
                        if (o169) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 64, 38);
                        uint64_t t170 = r168;
                        uint64_t t171 = gm_l4;
                        uint64_t r172; bool o173 = __builtin_mul_overflow(t170, t171, &r172);
                        if (o173) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 37);
                        uint64_t t174 = r172;
                        uint64_t t175 = ((uintptr_t)t174) - (uintptr_t)t165;
                        gm_b16_8 t176;
                        GM_ST(void *, (uint8_t *)&t176, (void *)(((uint8_t *)t160 + (uintptr_t)t165 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(t175));
                        void * t177 = gm_l2;
                        uint64_t t178 = gm_l3;
                        uint64_t t179 = gm_l4;
                        uint64_t r180; bool o181 = __builtin_mul_overflow(t178, t179, &r180);
                        if (o181) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 69);
                        uint64_t t182 = r180;
                        uint64_t t183 = ((uintptr_t)t182) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t184;
                        GM_ST(void *, (uint8_t *)&t184, (void *)(((uint8_t *)t177 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t184 + 8, (uintptr_t)(t183));
                        if (GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t176)), GM_LD(void *, ((uint8_t *)&t184)), GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) * 1);
                        void * t185 = gm_l0;
                        void * t186 = gm_l10;
                        uint64_t t187 = gm_l6;
                        uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t189;
                        GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t186 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                        GM_ST(gm_b16_8, ((uint8_t *)t185), t189);
                        void * t190 = gm_l0;
                        uint64_t t191 = gm_l7;
                        GM_ST(uint64_t, (((uint8_t *)t190) + 16), t191);
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, ((((uint8_t *)t192) + 24) + 8));
        void * t194 = GM_LD(void *, ((uint8_t *)t193));
        void * t195 = gm_l0;
        void * t196 = GM_LD(void *, (((uint8_t *)t195) + 24));
        uint64_t t197 = gm_l4;
        uint64_t t198 = gm_l7;
        uint64_t r199; bool o200 = __builtin_mul_overflow(t197, t198, &r199);
        if (o200) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 43);
        uint64_t t201 = r199;
        uint64_t t202 = gm_l5;
        void * t203 = t194;
        void * t204;
        t204 = ((void * (*)(void *, uint64_t, uint64_t))t203)(t196, t201, t202);
        gm_l15 = t204;
        uint8_t t205 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
        if (t205) {
            void * t206 = GM_LD(void *, ((uint8_t *)&gm_l15));
            gm_l11 = t206;
        } else {
            uint64_t t207 = gm_l4;
            uint64_t t208 = gm_l7;
            uint64_t r209; bool o210 = __builtin_mul_overflow(t207, t208, &r209);
            if (o210) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 85);
            uint64_t t211 = r209;
            uint64_t t212 = gm_l5;
            gm_f_exhausted_390002a_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t211, t212);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t213 = gm_l11;
        gm_l12 = t213;
        void * t214 = gm_l12;
        uint64_t t215 = gm_l6;
        uint64_t t216 = gm_l4;
        uint64_t r217; bool o218 = __builtin_mul_overflow(t215, t216, &r217);
        if (o218) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 22);
        uint64_t t219 = r217;
        uint64_t t220 = ((uintptr_t)t219) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t221;
        GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t214 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
        void * t222 = gm_l0;
        void * t223 = GM_LD(void *, ((uint8_t *)t222));
        uint64_t t224 = gm_l6;
        uint64_t t225 = gm_l4;
        uint64_t r226; bool o227 = __builtin_mul_overflow(t224, t225, &r226);
        if (o227) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 48);
        uint64_t t228 = r226;
        uint64_t t229 = ((uintptr_t)t228) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t230;
        GM_ST(void *, (uint8_t *)&t230, (void *)(((uint8_t *)t223 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(t229));
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
        if (GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t221)), GM_LD(void *, ((uint8_t *)&t231)), GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) * 1);
        void * t232 = gm_l12;
        uint64_t t233 = gm_l6;
        uint64_t t234 = gm_l4;
        uint64_t r235; bool o236 = __builtin_mul_overflow(t233, t234, &r235);
        if (o236) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 19);
        uint64_t t237 = r235;
        uint64_t t238 = gm_l6;
        uint64_t t239 = gm_l3;
        uint64_t r240; bool o241 = __builtin_add_overflow(t238, t239, &r240);
        if (o241) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 73, 30);
        uint64_t t242 = r240;
        uint64_t t243 = gm_l4;
        uint64_t r244; bool o245 = __builtin_mul_overflow(t242, t243, &r244);
        if (o245) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 29);
        uint64_t t246 = r244;
        uint64_t t247 = ((uintptr_t)t246) - (uintptr_t)t237;
        gm_b16_8 t248;
        GM_ST(void *, (uint8_t *)&t248, (void *)(((uint8_t *)t232 + (uintptr_t)t237 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(t247));
        void * t249 = gm_l2;
        uint64_t t250 = gm_l3;
        uint64_t t251 = gm_l4;
        uint64_t r252; bool o253 = __builtin_mul_overflow(t250, t251, &r252);
        if (o253) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 61);
        uint64_t t254 = r252;
        uint64_t t255 = ((uintptr_t)t254) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t256;
        GM_ST(void *, (uint8_t *)&t256, (void *)(((uint8_t *)t249 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(t255));
        if (GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t248)), GM_LD(void *, ((uint8_t *)&t256)), GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) * 1);
        void * t257 = gm_l0;
        uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 16));
        uint8_t t259 = (t258 > ((uint64_t)0ULL));
        if (t259) {
            void * t260 = gm_l0;
            void * t261 = GM_LD(void *, ((((uint8_t *)t260) + 24) + 8));
            void * t262 = GM_LD(void *, (((uint8_t *)t261) + 16));
            void * t263 = gm_l0;
            void * t264 = GM_LD(void *, (((uint8_t *)t263) + 24));
            void * t265 = gm_l0;
            void * t266 = GM_LD(void *, ((uint8_t *)t265));
            uint64_t t267 = gm_l4;
            void * t268 = gm_l0;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)t268) + 16));
            uint64_t r270; bool o271 = __builtin_mul_overflow(t267, t269, &r270);
            if (o271) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 74, 63);
            uint64_t t272 = r270;
            uint64_t t273 = gm_l5;
            void * t274 = t262;
            gm_b0_1 t275;
            ((void (*)(void *, void *, uint64_t, uint64_t))t274)(t264, t266, t272, t273);
        }
    }
    {
        void * t276 = gm_l0;
        void * t277 = gm_l12;
        uint64_t t278 = gm_l6;
        uint64_t t279 = ((uintptr_t)t278) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t280;
        GM_ST(void *, (uint8_t *)&t280, (void *)(((uint8_t *)t277 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(t279));
        GM_ST(gm_b16_8, ((uint8_t *)t276), t280);
        void * t281 = gm_l0;
        uint64_t t282 = gm_l7;
        GM_ST(uint64_t, (((uint8_t *)t281) + 16), t282);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sb9n84p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    struct gm_fr_regrow_raw_4ag1s1i F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    void * gm_l2; /* tail */
    uint64_t gm_l3; /* tail_len */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* align */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* new_cap */
    uint8_t gm_l8; /* in_block */
    void * gm_l9; /* remap */
    void * gm_l10; /* p */
    void * gm_l11; /* raw */
    void * gm_l12; /* p */
    GM_STACK_CHECK(&F, 1781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
        gm_l6 = t15;
        uint64_t t16 = gm_l1;
        uint64_t t17 = gm_l6;
        uint64_t r18; bool o19 = __builtin_sub_overflow(((uint64_t)18446744073709551615ULL), t17, &r18);
        if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 47, 16);
        uint64_t t20 = r18;
        uint8_t t21 = (t16 > t20);
        if (t21) {
            uint64_t t22 = gm_l5;
            gm_f_exhausted_r9r5644(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env), ((uint64_t)18446744073709551615ULL), t22);
            __builtin_unreachable();
        }
        uint64_t t23 = gm_l6;
        uint64_t t24 = gm_l1;
        uint64_t r25; bool o26 = __builtin_add_overflow(t23, t24, &r25);
        if (o26) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 48, 16);
        uint64_t t27 = r25;
        gm_l7 = t27;
        {
            {
                void * t28 = gm_l0;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 16));
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 49, 17);
                uint64_t t30 = (uint64_t)(((uint64_t)18446744073709551615ULL) / ((uint64_t)2ULL));
                uint8_t t31 = (t29 <= t30);
                if (!t31) {
                    goto gm_lb2;
                }
                void * t32 = gm_l0;
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 16));
                uint64_t r34; bool o35 = __builtin_mul_overflow(t33, ((uint64_t)2ULL), &r34);
                if (o35) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 43);
                uint64_t t36 = r34;
                uint64_t t37 = gm_l7;
                uint8_t t38 = (t36 > t37);
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                uint64_t r41; bool o42 = __builtin_mul_overflow(t40, ((uint64_t)2ULL), &r41);
                if (o42) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 75);
                uint64_t t43 = r41;
                gm_l7 = t43;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t44 = gm_l0;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 16));
                uint8_t t46 = ((t45 == ((uint64_t)0ULL)));
                if (!t46) {
                    goto gm_lb4;
                }
                uint64_t t47 = gm_l7;
                uint8_t t48 = (t47 < ((uint64_t)4ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                gm_l7 = ((uint64_t)4ULL);
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint64_t t49 = gm_l4;
                uint8_t t50 = (t49 > ((uint64_t)0ULL));
                if (!t50) {
                    goto gm_lb6;
                }
                uint64_t t51 = gm_l7;
                uint64_t t52 = gm_l4;
                if (t52 == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 51, 31);
                uint64_t t53 = (uint64_t)(((uint64_t)18446744073709551615ULL) / t52);
                uint8_t t54 = (t51 > t53);
                if (!t54) {
                    goto gm_lb6;
                }
                uint64_t t55 = gm_l5;
                gm_f_exhausted_r9r5644(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env), ((uint64_t)18446744073709551615ULL), t55);
                __builtin_unreachable();
            }
gm_lb6:;
        }
gm_lb5:;
        {
            {
                void * t56 = gm_l0;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 16));
                uint8_t t58 = (t57 > ((uint64_t)0ULL));
                if (!t58) {
                    goto gm_lb8;
                }
                void * t59 = gm_l0;
                void * t60 = GM_LD(void *, ((((uint8_t *)t59) + 24) + 8));
                void * t61 = GM_LD(void *, (((uint8_t *)t60) + 8));
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 24));
                void * t64 = gm_l0;
                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                uint64_t t66 = gm_l4;
                void * t67 = gm_l0;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 16));
                uint64_t r69; bool o70 = __builtin_mul_overflow(t66, t68, &r69);
                if (o70) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 67);
                uint64_t t71 = r69;
                uint64_t t72 = gm_l4;
                uint64_t t73 = gm_l7;
                uint64_t r74; bool o75 = __builtin_mul_overflow(t72, t73, &r74);
                if (o75) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 81);
                uint64_t t76 = r74;
                uint64_t t77 = gm_l5;
                void * t78 = t61;
                uint8_t t79;
                t79 = ((uint8_t (*)(void *, void *, uint64_t, uint64_t, uint64_t))t78)(t63, t65, t71, t76, t77);
                if (!t79) {
                    goto gm_lb8;
                }
                void * t80 = gm_l0;
                void * t81 = GM_LD(void *, ((uint8_t *)t80));
                uint64_t t82 = gm_l6;
                uint64_t t83 = gm_l4;
                uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                if (o85) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 33);
                uint64_t t86 = r84;
                uint64_t t87 = gm_l6;
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t87, t88, &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 55, 44);
                uint64_t t91 = r89;
                uint64_t t92 = gm_l4;
                uint64_t r93; bool o94 = __builtin_mul_overflow(t91, t92, &r93);
                if (o94) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 43);
                uint64_t t95 = r93;
                uint64_t t96 = ((uintptr_t)t95) - (uintptr_t)t86;
                gm_b16_8 t97;
                GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t81 + (uintptr_t)t86 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
                void * t98 = gm_l2;
                uint64_t t99 = gm_l3;
                uint64_t t100 = gm_l4;
                uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                if (o102) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 75);
                uint64_t t103 = r101;
                uint64_t t104 = ((uintptr_t)t103) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t105;
                GM_ST(void *, (uint8_t *)&t105, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(t104));
                if (GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t97)), GM_LD(void *, ((uint8_t *)&t105)), GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) * 1);
                void * t106 = gm_l0;
                uint64_t t107 = gm_l7;
                GM_ST(uint64_t, (((uint8_t *)t106) + 16), t107);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        void * t108 = gm_l2;
        uint64_t t109 = (uintptr_t)t108;
        void * t110 = gm_l0;
        void * t111 = GM_LD(void *, ((uint8_t *)t110));
        uint64_t t112 = (uintptr_t)t111;
        uint8_t t113 = (t109 >= t112);
        if (t113) {
            void * t114 = gm_l2;
            uint64_t t115 = (uintptr_t)t114;
            void * t116 = gm_l0;
            void * t117 = GM_LD(void *, ((uint8_t *)t116));
            uint64_t t118 = (uintptr_t)t117;
            uint64_t t119 = gm_l4;
            void * t120 = gm_l0;
            uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 16));
            uint64_t r122; bool o123 = __builtin_mul_overflow(t119, t121, &r122);
            if (o123) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 61, 90);
            uint64_t t124 = r122;
            uint64_t r125; bool o126 = __builtin_add_overflow(t118, t124, &r125);
            if (o126) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 61, 69);
            uint64_t t127 = r125;
            uint8_t t128 = (t115 < t127);
            gm_l13 = t128;
        } else {
            gm_l13 = ((uint8_t)0);
        }
        uint8_t t129 = gm_l13;
        gm_l8 = t129;
        {
            {
                void * t130 = gm_l0;
                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 16));
                uint8_t t132 = (t131 > ((uint64_t)0ULL));
                if (!t132) {
                    goto gm_lb10;
                }
                uint8_t t133 = gm_l8;
                uint8_t t134 = (uint8_t)!t133;
                if (!t134) {
                    goto gm_lb10;
                }
                void * t135 = gm_l0;
                void * t136 = GM_LD(void *, ((((uint8_t *)t135) + 24) + 8));
                uint8_t t137 = (uint8_t)(GM_LD(void *, (((uint8_t *)t136) + 24)) != 0);
                if (!t137) {
                    goto gm_lb10;
                }
                void * t138 = GM_LD(void *, (((uint8_t *)t136) + 24));
                gm_l9 = t138;
                {
                    {
                        void * t139 = gm_l9;
                        void * t140 = gm_l0;
                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 24));
                        void * t142 = gm_l0;
                        void * t143 = GM_LD(void *, ((uint8_t *)t142));
                        uint64_t t144 = gm_l4;
                        void * t145 = gm_l0;
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)t145) + 16));
                        uint64_t r147; bool o148 = __builtin_mul_overflow(t144, t146, &r147);
                        if (o148) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 51);
                        uint64_t t149 = r147;
                        uint64_t t150 = gm_l4;
                        uint64_t t151 = gm_l7;
                        uint64_t r152; bool o153 = __builtin_mul_overflow(t150, t151, &r152);
                        if (o153) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 65);
                        uint64_t t154 = r152;
                        uint64_t t155 = gm_l5;
                        void * t156 = t139;
                        void * t157;
                        t157 = ((void * (*)(void *, void *, uint64_t, uint64_t, uint64_t))t156)(t141, t143, t149, t154, t155);
                        gm_l14 = t157;
                        uint8_t t158 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (!t158) {
                            goto gm_lb12;
                        }
                        void * t159 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l10 = t159;
                        void * t160 = gm_l10;
                        uint64_t t161 = gm_l6;
                        uint64_t t162 = gm_l4;
                        uint64_t r163; bool o164 = __builtin_mul_overflow(t161, t162, &r163);
                        if (o164) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 27);
                        uint64_t t165 = r163;
                        uint64_t t166 = gm_l6;
                        uint64_t t167 = gm_l3;
                        uint64_t r168; bool o169 = __builtin_add_overflow(t166, t167, &r168);
                        if (o169) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 64, 38);
                        uint64_t t170 = r168;
                        uint64_t t171 = gm_l4;
                        uint64_t r172; bool o173 = __builtin_mul_overflow(t170, t171, &r172);
                        if (o173) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 37);
                        uint64_t t174 = r172;
                        uint64_t t175 = ((uintptr_t)t174) - (uintptr_t)t165;
                        gm_b16_8 t176;
                        GM_ST(void *, (uint8_t *)&t176, (void *)(((uint8_t *)t160 + (uintptr_t)t165 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(t175));
                        void * t177 = gm_l2;
                        uint64_t t178 = gm_l3;
                        uint64_t t179 = gm_l4;
                        uint64_t r180; bool o181 = __builtin_mul_overflow(t178, t179, &r180);
                        if (o181) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 69);
                        uint64_t t182 = r180;
                        uint64_t t183 = ((uintptr_t)t182) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t184;
                        GM_ST(void *, (uint8_t *)&t184, (void *)(((uint8_t *)t177 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t184 + 8, (uintptr_t)(t183));
                        if (GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t176)), GM_LD(void *, ((uint8_t *)&t184)), GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) * 1);
                        void * t185 = gm_l0;
                        void * t186 = gm_l10;
                        uint64_t t187 = gm_l6;
                        uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t189;
                        GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t186 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                        GM_ST(gm_b16_8, ((uint8_t *)t185), t189);
                        void * t190 = gm_l0;
                        uint64_t t191 = gm_l7;
                        GM_ST(uint64_t, (((uint8_t *)t190) + 16), t191);
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, ((((uint8_t *)t192) + 24) + 8));
        void * t194 = GM_LD(void *, ((uint8_t *)t193));
        void * t195 = gm_l0;
        void * t196 = GM_LD(void *, (((uint8_t *)t195) + 24));
        uint64_t t197 = gm_l4;
        uint64_t t198 = gm_l7;
        uint64_t r199; bool o200 = __builtin_mul_overflow(t197, t198, &r199);
        if (o200) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 43);
        uint64_t t201 = r199;
        uint64_t t202 = gm_l5;
        void * t203 = t194;
        void * t204;
        t204 = ((void * (*)(void *, uint64_t, uint64_t))t203)(t196, t201, t202);
        gm_l15 = t204;
        uint8_t t205 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
        if (t205) {
            void * t206 = GM_LD(void *, ((uint8_t *)&gm_l15));
            gm_l11 = t206;
        } else {
            uint64_t t207 = gm_l4;
            uint64_t t208 = gm_l7;
            uint64_t r209; bool o210 = __builtin_mul_overflow(t207, t208, &r209);
            if (o210) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 85);
            uint64_t t211 = r209;
            uint64_t t212 = gm_l5;
            gm_f_exhausted_r9r5644(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env), t211, t212);
            __builtin_unreachable();
        }
        void * t213 = gm_l11;
        gm_l12 = t213;
        void * t214 = gm_l12;
        uint64_t t215 = gm_l6;
        uint64_t t216 = gm_l4;
        uint64_t r217; bool o218 = __builtin_mul_overflow(t215, t216, &r217);
        if (o218) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 22);
        uint64_t t219 = r217;
        uint64_t t220 = ((uintptr_t)t219) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t221;
        GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t214 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
        void * t222 = gm_l0;
        void * t223 = GM_LD(void *, ((uint8_t *)t222));
        uint64_t t224 = gm_l6;
        uint64_t t225 = gm_l4;
        uint64_t r226; bool o227 = __builtin_mul_overflow(t224, t225, &r226);
        if (o227) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 48);
        uint64_t t228 = r226;
        uint64_t t229 = ((uintptr_t)t228) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t230;
        GM_ST(void *, (uint8_t *)&t230, (void *)(((uint8_t *)t223 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(t229));
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
        if (GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t221)), GM_LD(void *, ((uint8_t *)&t231)), GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) * 1);
        void * t232 = gm_l12;
        uint64_t t233 = gm_l6;
        uint64_t t234 = gm_l4;
        uint64_t r235; bool o236 = __builtin_mul_overflow(t233, t234, &r235);
        if (o236) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 19);
        uint64_t t237 = r235;
        uint64_t t238 = gm_l6;
        uint64_t t239 = gm_l3;
        uint64_t r240; bool o241 = __builtin_add_overflow(t238, t239, &r240);
        if (o241) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 73, 30);
        uint64_t t242 = r240;
        uint64_t t243 = gm_l4;
        uint64_t r244; bool o245 = __builtin_mul_overflow(t242, t243, &r244);
        if (o245) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 29);
        uint64_t t246 = r244;
        uint64_t t247 = ((uintptr_t)t246) - (uintptr_t)t237;
        gm_b16_8 t248;
        GM_ST(void *, (uint8_t *)&t248, (void *)(((uint8_t *)t232 + (uintptr_t)t237 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(t247));
        void * t249 = gm_l2;
        uint64_t t250 = gm_l3;
        uint64_t t251 = gm_l4;
        uint64_t r252; bool o253 = __builtin_mul_overflow(t250, t251, &r252);
        if (o253) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 61);
        uint64_t t254 = r252;
        uint64_t t255 = ((uintptr_t)t254) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t256;
        GM_ST(void *, (uint8_t *)&t256, (void *)(((uint8_t *)t249 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(t255));
        if (GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t248)), GM_LD(void *, ((uint8_t *)&t256)), GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) * 1);
        void * t257 = gm_l0;
        uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 16));
        uint8_t t259 = (t258 > ((uint64_t)0ULL));
        if (t259) {
            void * t260 = gm_l0;
            void * t261 = GM_LD(void *, ((((uint8_t *)t260) + 24) + 8));
            void * t262 = GM_LD(void *, (((uint8_t *)t261) + 16));
            void * t263 = gm_l0;
            void * t264 = GM_LD(void *, (((uint8_t *)t263) + 24));
            void * t265 = gm_l0;
            void * t266 = GM_LD(void *, ((uint8_t *)t265));
            uint64_t t267 = gm_l4;
            void * t268 = gm_l0;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)t268) + 16));
            uint64_t r270; bool o271 = __builtin_mul_overflow(t267, t269, &r270);
            if (o271) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 74, 63);
            uint64_t t272 = r270;
            uint64_t t273 = gm_l5;
            void * t274 = t262;
            gm_b0_1 t275;
            ((void (*)(void *, void *, uint64_t, uint64_t))t274)(t264, t266, t272, t273);
        }
    }
    {
        void * t276 = gm_l0;
        void * t277 = gm_l12;
        uint64_t t278 = gm_l6;
        uint64_t t279 = ((uintptr_t)t278) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t280;
        GM_ST(void *, (uint8_t *)&t280, (void *)(((uint8_t *)t277 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(t279));
        GM_ST(gm_b16_8, ((uint8_t *)t276), t280);
        void * t281 = gm_l0;
        uint64_t t282 = gm_l7;
        GM_ST(uint64_t, (((uint8_t *)t281) + 16), t282);
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sj8os3n(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    struct gm_fr_regrow_raw_4ag1s1i F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    void * gm_l2; /* tail */
    uint64_t gm_l3; /* tail_len */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* align */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* new_cap */
    uint8_t gm_l8; /* in_block */
    void * gm_l9; /* remap */
    void * gm_l10; /* p */
    void * gm_l11; /* raw */
    void * gm_l12; /* p */
    GM_STACK_CHECK(&F, 1781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
        gm_l6 = t15;
        uint64_t t16 = gm_l1;
        uint64_t t17 = gm_l6;
        uint64_t r18; bool o19 = __builtin_sub_overflow(((uint64_t)18446744073709551615ULL), t17, &r18);
        if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 47, 16);
        uint64_t t20 = r18;
        uint8_t t21 = (t16 > t20);
        if (t21) {
            uint64_t t22 = gm_l5;
            gm_f_exhausted_crckf8e(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env), ((uint64_t)18446744073709551615ULL), t22);
            __builtin_unreachable();
        }
        uint64_t t23 = gm_l6;
        uint64_t t24 = gm_l1;
        uint64_t r25; bool o26 = __builtin_add_overflow(t23, t24, &r25);
        if (o26) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 48, 16);
        uint64_t t27 = r25;
        gm_l7 = t27;
        {
            {
                void * t28 = gm_l0;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 16));
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 49, 17);
                uint64_t t30 = (uint64_t)(((uint64_t)18446744073709551615ULL) / ((uint64_t)2ULL));
                uint8_t t31 = (t29 <= t30);
                if (!t31) {
                    goto gm_lb2;
                }
                void * t32 = gm_l0;
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 16));
                uint64_t r34; bool o35 = __builtin_mul_overflow(t33, ((uint64_t)2ULL), &r34);
                if (o35) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 43);
                uint64_t t36 = r34;
                uint64_t t37 = gm_l7;
                uint8_t t38 = (t36 > t37);
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                uint64_t r41; bool o42 = __builtin_mul_overflow(t40, ((uint64_t)2ULL), &r41);
                if (o42) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 75);
                uint64_t t43 = r41;
                gm_l7 = t43;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t44 = gm_l0;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 16));
                uint8_t t46 = ((t45 == ((uint64_t)0ULL)));
                if (!t46) {
                    goto gm_lb4;
                }
                uint64_t t47 = gm_l7;
                uint8_t t48 = (t47 < ((uint64_t)4ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                gm_l7 = ((uint64_t)4ULL);
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint64_t t49 = gm_l4;
                uint8_t t50 = (t49 > ((uint64_t)0ULL));
                if (!t50) {
                    goto gm_lb6;
                }
                uint64_t t51 = gm_l7;
                uint64_t t52 = gm_l4;
                if (t52 == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 51, 31);
                uint64_t t53 = (uint64_t)(((uint64_t)18446744073709551615ULL) / t52);
                uint8_t t54 = (t51 > t53);
                if (!t54) {
                    goto gm_lb6;
                }
                uint64_t t55 = gm_l5;
                gm_f_exhausted_crckf8e(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env), ((uint64_t)18446744073709551615ULL), t55);
                __builtin_unreachable();
            }
gm_lb6:;
        }
gm_lb5:;
        {
            {
                void * t56 = gm_l0;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 16));
                uint8_t t58 = (t57 > ((uint64_t)0ULL));
                if (!t58) {
                    goto gm_lb8;
                }
                void * t59 = gm_l0;
                void * t60 = GM_LD(void *, ((((uint8_t *)t59) + 24) + 8));
                void * t61 = GM_LD(void *, (((uint8_t *)t60) + 8));
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 24));
                void * t64 = gm_l0;
                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                uint64_t t66 = gm_l4;
                void * t67 = gm_l0;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 16));
                uint64_t r69; bool o70 = __builtin_mul_overflow(t66, t68, &r69);
                if (o70) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 67);
                uint64_t t71 = r69;
                uint64_t t72 = gm_l4;
                uint64_t t73 = gm_l7;
                uint64_t r74; bool o75 = __builtin_mul_overflow(t72, t73, &r74);
                if (o75) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 81);
                uint64_t t76 = r74;
                uint64_t t77 = gm_l5;
                void * t78 = t61;
                uint8_t t79;
                t79 = ((uint8_t (*)(void *, void *, uint64_t, uint64_t, uint64_t))t78)(t63, t65, t71, t76, t77);
                if (!t79) {
                    goto gm_lb8;
                }
                void * t80 = gm_l0;
                void * t81 = GM_LD(void *, ((uint8_t *)t80));
                uint64_t t82 = gm_l6;
                uint64_t t83 = gm_l4;
                uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                if (o85) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 33);
                uint64_t t86 = r84;
                uint64_t t87 = gm_l6;
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t87, t88, &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 55, 44);
                uint64_t t91 = r89;
                uint64_t t92 = gm_l4;
                uint64_t r93; bool o94 = __builtin_mul_overflow(t91, t92, &r93);
                if (o94) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 43);
                uint64_t t95 = r93;
                uint64_t t96 = ((uintptr_t)t95) - (uintptr_t)t86;
                gm_b16_8 t97;
                GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t81 + (uintptr_t)t86 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
                void * t98 = gm_l2;
                uint64_t t99 = gm_l3;
                uint64_t t100 = gm_l4;
                uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                if (o102) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 75);
                uint64_t t103 = r101;
                uint64_t t104 = ((uintptr_t)t103) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t105;
                GM_ST(void *, (uint8_t *)&t105, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(t104));
                if (GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t97)), GM_LD(void *, ((uint8_t *)&t105)), GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) * 1);
                void * t106 = gm_l0;
                uint64_t t107 = gm_l7;
                GM_ST(uint64_t, (((uint8_t *)t106) + 16), t107);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        void * t108 = gm_l2;
        uint64_t t109 = (uintptr_t)t108;
        void * t110 = gm_l0;
        void * t111 = GM_LD(void *, ((uint8_t *)t110));
        uint64_t t112 = (uintptr_t)t111;
        uint8_t t113 = (t109 >= t112);
        if (t113) {
            void * t114 = gm_l2;
            uint64_t t115 = (uintptr_t)t114;
            void * t116 = gm_l0;
            void * t117 = GM_LD(void *, ((uint8_t *)t116));
            uint64_t t118 = (uintptr_t)t117;
            uint64_t t119 = gm_l4;
            void * t120 = gm_l0;
            uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 16));
            uint64_t r122; bool o123 = __builtin_mul_overflow(t119, t121, &r122);
            if (o123) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 61, 90);
            uint64_t t124 = r122;
            uint64_t r125; bool o126 = __builtin_add_overflow(t118, t124, &r125);
            if (o126) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 61, 69);
            uint64_t t127 = r125;
            uint8_t t128 = (t115 < t127);
            gm_l13 = t128;
        } else {
            gm_l13 = ((uint8_t)0);
        }
        uint8_t t129 = gm_l13;
        gm_l8 = t129;
        {
            {
                void * t130 = gm_l0;
                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 16));
                uint8_t t132 = (t131 > ((uint64_t)0ULL));
                if (!t132) {
                    goto gm_lb10;
                }
                uint8_t t133 = gm_l8;
                uint8_t t134 = (uint8_t)!t133;
                if (!t134) {
                    goto gm_lb10;
                }
                void * t135 = gm_l0;
                void * t136 = GM_LD(void *, ((((uint8_t *)t135) + 24) + 8));
                uint8_t t137 = (uint8_t)(GM_LD(void *, (((uint8_t *)t136) + 24)) != 0);
                if (!t137) {
                    goto gm_lb10;
                }
                void * t138 = GM_LD(void *, (((uint8_t *)t136) + 24));
                gm_l9 = t138;
                {
                    {
                        void * t139 = gm_l9;
                        void * t140 = gm_l0;
                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 24));
                        void * t142 = gm_l0;
                        void * t143 = GM_LD(void *, ((uint8_t *)t142));
                        uint64_t t144 = gm_l4;
                        void * t145 = gm_l0;
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)t145) + 16));
                        uint64_t r147; bool o148 = __builtin_mul_overflow(t144, t146, &r147);
                        if (o148) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 51);
                        uint64_t t149 = r147;
                        uint64_t t150 = gm_l4;
                        uint64_t t151 = gm_l7;
                        uint64_t r152; bool o153 = __builtin_mul_overflow(t150, t151, &r152);
                        if (o153) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 65);
                        uint64_t t154 = r152;
                        uint64_t t155 = gm_l5;
                        void * t156 = t139;
                        void * t157;
                        t157 = ((void * (*)(void *, void *, uint64_t, uint64_t, uint64_t))t156)(t141, t143, t149, t154, t155);
                        gm_l14 = t157;
                        uint8_t t158 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (!t158) {
                            goto gm_lb12;
                        }
                        void * t159 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l10 = t159;
                        void * t160 = gm_l10;
                        uint64_t t161 = gm_l6;
                        uint64_t t162 = gm_l4;
                        uint64_t r163; bool o164 = __builtin_mul_overflow(t161, t162, &r163);
                        if (o164) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 27);
                        uint64_t t165 = r163;
                        uint64_t t166 = gm_l6;
                        uint64_t t167 = gm_l3;
                        uint64_t r168; bool o169 = __builtin_add_overflow(t166, t167, &r168);
                        if (o169) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 64, 38);
                        uint64_t t170 = r168;
                        uint64_t t171 = gm_l4;
                        uint64_t r172; bool o173 = __builtin_mul_overflow(t170, t171, &r172);
                        if (o173) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 37);
                        uint64_t t174 = r172;
                        uint64_t t175 = ((uintptr_t)t174) - (uintptr_t)t165;
                        gm_b16_8 t176;
                        GM_ST(void *, (uint8_t *)&t176, (void *)(((uint8_t *)t160 + (uintptr_t)t165 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(t175));
                        void * t177 = gm_l2;
                        uint64_t t178 = gm_l3;
                        uint64_t t179 = gm_l4;
                        uint64_t r180; bool o181 = __builtin_mul_overflow(t178, t179, &r180);
                        if (o181) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 69);
                        uint64_t t182 = r180;
                        uint64_t t183 = ((uintptr_t)t182) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t184;
                        GM_ST(void *, (uint8_t *)&t184, (void *)(((uint8_t *)t177 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t184 + 8, (uintptr_t)(t183));
                        if (GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t176)), GM_LD(void *, ((uint8_t *)&t184)), GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) * 1);
                        void * t185 = gm_l0;
                        void * t186 = gm_l10;
                        uint64_t t187 = gm_l6;
                        uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t189;
                        GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t186 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                        GM_ST(gm_b16_8, ((uint8_t *)t185), t189);
                        void * t190 = gm_l0;
                        uint64_t t191 = gm_l7;
                        GM_ST(uint64_t, (((uint8_t *)t190) + 16), t191);
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, ((((uint8_t *)t192) + 24) + 8));
        void * t194 = GM_LD(void *, ((uint8_t *)t193));
        void * t195 = gm_l0;
        void * t196 = GM_LD(void *, (((uint8_t *)t195) + 24));
        uint64_t t197 = gm_l4;
        uint64_t t198 = gm_l7;
        uint64_t r199; bool o200 = __builtin_mul_overflow(t197, t198, &r199);
        if (o200) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 43);
        uint64_t t201 = r199;
        uint64_t t202 = gm_l5;
        void * t203 = t194;
        void * t204;
        t204 = ((void * (*)(void *, uint64_t, uint64_t))t203)(t196, t201, t202);
        gm_l15 = t204;
        uint8_t t205 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
        if (t205) {
            void * t206 = GM_LD(void *, ((uint8_t *)&gm_l15));
            gm_l11 = t206;
        } else {
            uint64_t t207 = gm_l4;
            uint64_t t208 = gm_l7;
            uint64_t r209; bool o210 = __builtin_mul_overflow(t207, t208, &r209);
            if (o210) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 85);
            uint64_t t211 = r209;
            uint64_t t212 = gm_l5;
            gm_f_exhausted_crckf8e(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env), t211, t212);
            __builtin_unreachable();
        }
        void * t213 = gm_l11;
        gm_l12 = t213;
        void * t214 = gm_l12;
        uint64_t t215 = gm_l6;
        uint64_t t216 = gm_l4;
        uint64_t r217; bool o218 = __builtin_mul_overflow(t215, t216, &r217);
        if (o218) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 22);
        uint64_t t219 = r217;
        uint64_t t220 = ((uintptr_t)t219) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t221;
        GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t214 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
        void * t222 = gm_l0;
        void * t223 = GM_LD(void *, ((uint8_t *)t222));
        uint64_t t224 = gm_l6;
        uint64_t t225 = gm_l4;
        uint64_t r226; bool o227 = __builtin_mul_overflow(t224, t225, &r226);
        if (o227) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 48);
        uint64_t t228 = r226;
        uint64_t t229 = ((uintptr_t)t228) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t230;
        GM_ST(void *, (uint8_t *)&t230, (void *)(((uint8_t *)t223 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(t229));
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
        if (GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t221)), GM_LD(void *, ((uint8_t *)&t231)), GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) * 1);
        void * t232 = gm_l12;
        uint64_t t233 = gm_l6;
        uint64_t t234 = gm_l4;
        uint64_t r235; bool o236 = __builtin_mul_overflow(t233, t234, &r235);
        if (o236) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 19);
        uint64_t t237 = r235;
        uint64_t t238 = gm_l6;
        uint64_t t239 = gm_l3;
        uint64_t r240; bool o241 = __builtin_add_overflow(t238, t239, &r240);
        if (o241) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 73, 30);
        uint64_t t242 = r240;
        uint64_t t243 = gm_l4;
        uint64_t r244; bool o245 = __builtin_mul_overflow(t242, t243, &r244);
        if (o245) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 29);
        uint64_t t246 = r244;
        uint64_t t247 = ((uintptr_t)t246) - (uintptr_t)t237;
        gm_b16_8 t248;
        GM_ST(void *, (uint8_t *)&t248, (void *)(((uint8_t *)t232 + (uintptr_t)t237 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(t247));
        void * t249 = gm_l2;
        uint64_t t250 = gm_l3;
        uint64_t t251 = gm_l4;
        uint64_t r252; bool o253 = __builtin_mul_overflow(t250, t251, &r252);
        if (o253) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 61);
        uint64_t t254 = r252;
        uint64_t t255 = ((uintptr_t)t254) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t256;
        GM_ST(void *, (uint8_t *)&t256, (void *)(((uint8_t *)t249 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(t255));
        if (GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t248)), GM_LD(void *, ((uint8_t *)&t256)), GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) * 1);
        void * t257 = gm_l0;
        uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 16));
        uint8_t t259 = (t258 > ((uint64_t)0ULL));
        if (t259) {
            void * t260 = gm_l0;
            void * t261 = GM_LD(void *, ((((uint8_t *)t260) + 24) + 8));
            void * t262 = GM_LD(void *, (((uint8_t *)t261) + 16));
            void * t263 = gm_l0;
            void * t264 = GM_LD(void *, (((uint8_t *)t263) + 24));
            void * t265 = gm_l0;
            void * t266 = GM_LD(void *, ((uint8_t *)t265));
            uint64_t t267 = gm_l4;
            void * t268 = gm_l0;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)t268) + 16));
            uint64_t r270; bool o271 = __builtin_mul_overflow(t267, t269, &r270);
            if (o271) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 74, 63);
            uint64_t t272 = r270;
            uint64_t t273 = gm_l5;
            void * t274 = t262;
            gm_b0_1 t275;
            ((void (*)(void *, void *, uint64_t, uint64_t))t274)(t264, t266, t272, t273);
        }
    }
    {
        void * t276 = gm_l0;
        void * t277 = gm_l12;
        uint64_t t278 = gm_l6;
        uint64_t t279 = ((uintptr_t)t278) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t280;
        GM_ST(void *, (uint8_t *)&t280, (void *)(((uint8_t *)t277 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(t279));
        GM_ST(gm_b16_8, ((uint8_t *)t276), t280);
        void * t281 = gm_l0;
        uint64_t t282 = gm_l7;
        GM_ST(uint64_t, (((uint8_t *)t281) + 16), t282);
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    struct gm_fr_regrow_raw_4ag1s1i F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    void * gm_l2; /* tail */
    uint64_t gm_l3; /* tail_len */
    uint64_t gm_l4; /* size */
    uint64_t gm_l5; /* align */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* new_cap */
    uint8_t gm_l8; /* in_block */
    void * gm_l9; /* remap */
    void * gm_l10; /* p */
    void * gm_l11; /* raw */
    void * gm_l12; /* p */
    GM_STACK_CHECK(&F, 1781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
        gm_l6 = t15;
        uint64_t t16 = gm_l1;
        uint64_t t17 = gm_l6;
        uint64_t r18; bool o19 = __builtin_sub_overflow(((uint64_t)18446744073709551615ULL), t17, &r18);
        if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 47, 16);
        uint64_t t20 = r18;
        uint8_t t21 = (t16 > t20);
        if (t21) {
            uint64_t t22 = gm_l5;
            gm_f_exhausted_390002a(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), ((uint64_t)18446744073709551615ULL), t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        uint64_t t23 = gm_l6;
        uint64_t t24 = gm_l1;
        uint64_t r25; bool o26 = __builtin_add_overflow(t23, t24, &r25);
        if (o26) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 48, 16);
        uint64_t t27 = r25;
        gm_l7 = t27;
        {
            {
                void * t28 = gm_l0;
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 16));
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 49, 17);
                uint64_t t30 = (uint64_t)(((uint64_t)18446744073709551615ULL) / ((uint64_t)2ULL));
                uint8_t t31 = (t29 <= t30);
                if (!t31) {
                    goto gm_lb2;
                }
                void * t32 = gm_l0;
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 16));
                uint64_t r34; bool o35 = __builtin_mul_overflow(t33, ((uint64_t)2ULL), &r34);
                if (o35) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 43);
                uint64_t t36 = r34;
                uint64_t t37 = gm_l7;
                uint8_t t38 = (t36 > t37);
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
                uint64_t r41; bool o42 = __builtin_mul_overflow(t40, ((uint64_t)2ULL), &r41);
                if (o42) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 49, 75);
                uint64_t t43 = r41;
                gm_l7 = t43;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t44 = gm_l0;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 16));
                uint8_t t46 = ((t45 == ((uint64_t)0ULL)));
                if (!t46) {
                    goto gm_lb4;
                }
                uint64_t t47 = gm_l7;
                uint8_t t48 = (t47 < ((uint64_t)4ULL));
                if (!t48) {
                    goto gm_lb4;
                }
                gm_l7 = ((uint64_t)4ULL);
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint64_t t49 = gm_l4;
                uint8_t t50 = (t49 > ((uint64_t)0ULL));
                if (!t50) {
                    goto gm_lb6;
                }
                uint64_t t51 = gm_l7;
                uint64_t t52 = gm_l4;
                if (t52 == 0) gm_trap("division by zero", gm_srcrgc9bkquf6nr, 51, 31);
                uint64_t t53 = (uint64_t)(((uint64_t)18446744073709551615ULL) / t52);
                uint8_t t54 = (t51 > t53);
                if (!t54) {
                    goto gm_lb6;
                }
                uint64_t t55 = gm_l5;
                gm_f_exhausted_390002a(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), ((uint64_t)18446744073709551615ULL), t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                __builtin_unreachable();
            }
gm_lb6:;
        }
gm_lb5:;
        {
            {
                void * t56 = gm_l0;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 16));
                uint8_t t58 = (t57 > ((uint64_t)0ULL));
                if (!t58) {
                    goto gm_lb8;
                }
                void * t59 = gm_l0;
                void * t60 = GM_LD(void *, ((((uint8_t *)t59) + 24) + 8));
                void * t61 = GM_LD(void *, (((uint8_t *)t60) + 8));
                void * t62 = gm_l0;
                void * t63 = GM_LD(void *, (((uint8_t *)t62) + 24));
                void * t64 = gm_l0;
                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                uint64_t t66 = gm_l4;
                void * t67 = gm_l0;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 16));
                uint64_t r69; bool o70 = __builtin_mul_overflow(t66, t68, &r69);
                if (o70) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 67);
                uint64_t t71 = r69;
                uint64_t t72 = gm_l4;
                uint64_t t73 = gm_l7;
                uint64_t r74; bool o75 = __builtin_mul_overflow(t72, t73, &r74);
                if (o75) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 54, 81);
                uint64_t t76 = r74;
                uint64_t t77 = gm_l5;
                void * t78 = t61;
                uint8_t t79;
                t79 = ((uint8_t (*)(void *, void *, uint64_t, uint64_t, uint64_t))t78)(t63, t65, t71, t76, t77);
                if (!t79) {
                    goto gm_lb8;
                }
                void * t80 = gm_l0;
                void * t81 = GM_LD(void *, ((uint8_t *)t80));
                uint64_t t82 = gm_l6;
                uint64_t t83 = gm_l4;
                uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                if (o85) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 33);
                uint64_t t86 = r84;
                uint64_t t87 = gm_l6;
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t87, t88, &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 55, 44);
                uint64_t t91 = r89;
                uint64_t t92 = gm_l4;
                uint64_t r93; bool o94 = __builtin_mul_overflow(t91, t92, &r93);
                if (o94) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 43);
                uint64_t t95 = r93;
                uint64_t t96 = ((uintptr_t)t95) - (uintptr_t)t86;
                gm_b16_8 t97;
                GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t81 + (uintptr_t)t86 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
                void * t98 = gm_l2;
                uint64_t t99 = gm_l3;
                uint64_t t100 = gm_l4;
                uint64_t r101; bool o102 = __builtin_mul_overflow(t99, t100, &r101);
                if (o102) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 55, 75);
                uint64_t t103 = r101;
                uint64_t t104 = ((uintptr_t)t103) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t105;
                GM_ST(void *, (uint8_t *)&t105, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(t104));
                if (GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t97)), GM_LD(void *, ((uint8_t *)&t105)), GM_LD(uintptr_t, ((uint8_t *)&t97) + 8) * 1);
                void * t106 = gm_l0;
                uint64_t t107 = gm_l7;
                GM_ST(uint64_t, (((uint8_t *)t106) + 16), t107);
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb8:;
        }
gm_lb7:;
    }
    {
        void * t108 = gm_l2;
        uint64_t t109 = (uintptr_t)t108;
        void * t110 = gm_l0;
        void * t111 = GM_LD(void *, ((uint8_t *)t110));
        uint64_t t112 = (uintptr_t)t111;
        uint8_t t113 = (t109 >= t112);
        if (t113) {
            void * t114 = gm_l2;
            uint64_t t115 = (uintptr_t)t114;
            void * t116 = gm_l0;
            void * t117 = GM_LD(void *, ((uint8_t *)t116));
            uint64_t t118 = (uintptr_t)t117;
            uint64_t t119 = gm_l4;
            void * t120 = gm_l0;
            uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 16));
            uint64_t r122; bool o123 = __builtin_mul_overflow(t119, t121, &r122);
            if (o123) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 61, 90);
            uint64_t t124 = r122;
            uint64_t r125; bool o126 = __builtin_add_overflow(t118, t124, &r125);
            if (o126) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 61, 69);
            uint64_t t127 = r125;
            uint8_t t128 = (t115 < t127);
            gm_l13 = t128;
        } else {
            gm_l13 = ((uint8_t)0);
        }
        uint8_t t129 = gm_l13;
        gm_l8 = t129;
        {
            {
                void * t130 = gm_l0;
                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 16));
                uint8_t t132 = (t131 > ((uint64_t)0ULL));
                if (!t132) {
                    goto gm_lb10;
                }
                uint8_t t133 = gm_l8;
                uint8_t t134 = (uint8_t)!t133;
                if (!t134) {
                    goto gm_lb10;
                }
                void * t135 = gm_l0;
                void * t136 = GM_LD(void *, ((((uint8_t *)t135) + 24) + 8));
                uint8_t t137 = (uint8_t)(GM_LD(void *, (((uint8_t *)t136) + 24)) != 0);
                if (!t137) {
                    goto gm_lb10;
                }
                void * t138 = GM_LD(void *, (((uint8_t *)t136) + 24));
                gm_l9 = t138;
                {
                    {
                        void * t139 = gm_l9;
                        void * t140 = gm_l0;
                        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 24));
                        void * t142 = gm_l0;
                        void * t143 = GM_LD(void *, ((uint8_t *)t142));
                        uint64_t t144 = gm_l4;
                        void * t145 = gm_l0;
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)t145) + 16));
                        uint64_t r147; bool o148 = __builtin_mul_overflow(t144, t146, &r147);
                        if (o148) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 51);
                        uint64_t t149 = r147;
                        uint64_t t150 = gm_l4;
                        uint64_t t151 = gm_l7;
                        uint64_t r152; bool o153 = __builtin_mul_overflow(t150, t151, &r152);
                        if (o153) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 63, 65);
                        uint64_t t154 = r152;
                        uint64_t t155 = gm_l5;
                        void * t156 = t139;
                        void * t157;
                        t157 = ((void * (*)(void *, void *, uint64_t, uint64_t, uint64_t))t156)(t141, t143, t149, t154, t155);
                        gm_l14 = t157;
                        uint8_t t158 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                        if (!t158) {
                            goto gm_lb12;
                        }
                        void * t159 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l10 = t159;
                        void * t160 = gm_l10;
                        uint64_t t161 = gm_l6;
                        uint64_t t162 = gm_l4;
                        uint64_t r163; bool o164 = __builtin_mul_overflow(t161, t162, &r163);
                        if (o164) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 27);
                        uint64_t t165 = r163;
                        uint64_t t166 = gm_l6;
                        uint64_t t167 = gm_l3;
                        uint64_t r168; bool o169 = __builtin_add_overflow(t166, t167, &r168);
                        if (o169) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 64, 38);
                        uint64_t t170 = r168;
                        uint64_t t171 = gm_l4;
                        uint64_t r172; bool o173 = __builtin_mul_overflow(t170, t171, &r172);
                        if (o173) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 37);
                        uint64_t t174 = r172;
                        uint64_t t175 = ((uintptr_t)t174) - (uintptr_t)t165;
                        gm_b16_8 t176;
                        GM_ST(void *, (uint8_t *)&t176, (void *)(((uint8_t *)t160 + (uintptr_t)t165 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(t175));
                        void * t177 = gm_l2;
                        uint64_t t178 = gm_l3;
                        uint64_t t179 = gm_l4;
                        uint64_t r180; bool o181 = __builtin_mul_overflow(t178, t179, &r180);
                        if (o181) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 64, 69);
                        uint64_t t182 = r180;
                        uint64_t t183 = ((uintptr_t)t182) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t184;
                        GM_ST(void *, (uint8_t *)&t184, (void *)(((uint8_t *)t177 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t184 + 8, (uintptr_t)(t183));
                        if (GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t176)), GM_LD(void *, ((uint8_t *)&t184)), GM_LD(uintptr_t, ((uint8_t *)&t176) + 8) * 1);
                        void * t185 = gm_l0;
                        void * t186 = gm_l10;
                        uint64_t t187 = gm_l6;
                        uint64_t t188 = ((uintptr_t)t187) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t189;
                        GM_ST(void *, (uint8_t *)&t189, (void *)(((uint8_t *)t186 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(t188));
                        GM_ST(gm_b16_8, ((uint8_t *)t185), t189);
                        void * t190 = gm_l0;
                        uint64_t t191 = gm_l7;
                        GM_ST(uint64_t, (((uint8_t *)t190) + 16), t191);
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, ((((uint8_t *)t192) + 24) + 8));
        void * t194 = GM_LD(void *, ((uint8_t *)t193));
        void * t195 = gm_l0;
        void * t196 = GM_LD(void *, (((uint8_t *)t195) + 24));
        uint64_t t197 = gm_l4;
        uint64_t t198 = gm_l7;
        uint64_t r199; bool o200 = __builtin_mul_overflow(t197, t198, &r199);
        if (o200) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 43);
        uint64_t t201 = r199;
        uint64_t t202 = gm_l5;
        void * t203 = t194;
        void * t204;
        t204 = ((void * (*)(void *, uint64_t, uint64_t))t203)(t196, t201, t202);
        gm_l15 = t204;
        uint8_t t205 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
        if (t205) {
            void * t206 = GM_LD(void *, ((uint8_t *)&gm_l15));
            gm_l11 = t206;
        } else {
            uint64_t t207 = gm_l4;
            uint64_t t208 = gm_l7;
            uint64_t r209; bool o210 = __builtin_mul_overflow(t207, t208, &r209);
            if (o210) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 70, 85);
            uint64_t t211 = r209;
            uint64_t t212 = gm_l5;
            gm_f_exhausted_390002a(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t211, t212);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            __builtin_unreachable();
        }
        void * t213 = gm_l11;
        gm_l12 = t213;
        void * t214 = gm_l12;
        uint64_t t215 = gm_l6;
        uint64_t t216 = gm_l4;
        uint64_t r217; bool o218 = __builtin_mul_overflow(t215, t216, &r217);
        if (o218) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 22);
        uint64_t t219 = r217;
        uint64_t t220 = ((uintptr_t)t219) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t221;
        GM_ST(void *, (uint8_t *)&t221, (void *)(((uint8_t *)t214 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(t220));
        void * t222 = gm_l0;
        void * t223 = GM_LD(void *, ((uint8_t *)t222));
        uint64_t t224 = gm_l6;
        uint64_t t225 = gm_l4;
        uint64_t r226; bool o227 = __builtin_mul_overflow(t224, t225, &r226);
        if (o227) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 72, 48);
        uint64_t t228 = r226;
        uint64_t t229 = ((uintptr_t)t228) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t230;
        GM_ST(void *, (uint8_t *)&t230, (void *)(((uint8_t *)t223 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(t229));
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&t230));
        if (GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t221)), GM_LD(void *, ((uint8_t *)&t231)), GM_LD(uintptr_t, ((uint8_t *)&t221) + 8) * 1);
        void * t232 = gm_l12;
        uint64_t t233 = gm_l6;
        uint64_t t234 = gm_l4;
        uint64_t r235; bool o236 = __builtin_mul_overflow(t233, t234, &r235);
        if (o236) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 19);
        uint64_t t237 = r235;
        uint64_t t238 = gm_l6;
        uint64_t t239 = gm_l3;
        uint64_t r240; bool o241 = __builtin_add_overflow(t238, t239, &r240);
        if (o241) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 73, 30);
        uint64_t t242 = r240;
        uint64_t t243 = gm_l4;
        uint64_t r244; bool o245 = __builtin_mul_overflow(t242, t243, &r244);
        if (o245) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 29);
        uint64_t t246 = r244;
        uint64_t t247 = ((uintptr_t)t246) - (uintptr_t)t237;
        gm_b16_8 t248;
        GM_ST(void *, (uint8_t *)&t248, (void *)(((uint8_t *)t232 + (uintptr_t)t237 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t248 + 8, (uintptr_t)(t247));
        void * t249 = gm_l2;
        uint64_t t250 = gm_l3;
        uint64_t t251 = gm_l4;
        uint64_t r252; bool o253 = __builtin_mul_overflow(t250, t251, &r252);
        if (o253) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 73, 61);
        uint64_t t254 = r252;
        uint64_t t255 = ((uintptr_t)t254) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t256;
        GM_ST(void *, (uint8_t *)&t256, (void *)(((uint8_t *)t249 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t256 + 8, (uintptr_t)(t255));
        if (GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t248)), GM_LD(void *, ((uint8_t *)&t256)), GM_LD(uintptr_t, ((uint8_t *)&t248) + 8) * 1);
        void * t257 = gm_l0;
        uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t257) + 16));
        uint8_t t259 = (t258 > ((uint64_t)0ULL));
        if (t259) {
            void * t260 = gm_l0;
            void * t261 = GM_LD(void *, ((((uint8_t *)t260) + 24) + 8));
            void * t262 = GM_LD(void *, (((uint8_t *)t261) + 16));
            void * t263 = gm_l0;
            void * t264 = GM_LD(void *, (((uint8_t *)t263) + 24));
            void * t265 = gm_l0;
            void * t266 = GM_LD(void *, ((uint8_t *)t265));
            uint64_t t267 = gm_l4;
            void * t268 = gm_l0;
            uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)t268) + 16));
            uint64_t r270; bool o271 = __builtin_mul_overflow(t267, t269, &r270);
            if (o271) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 74, 63);
            uint64_t t272 = r270;
            uint64_t t273 = gm_l5;
            void * t274 = t262;
            gm_b0_1 t275;
            ((void (*)(void *, void *, uint64_t, uint64_t))t274)(t264, t266, t272, t273);
        }
    }
    {
        void * t276 = gm_l0;
        void * t277 = gm_l12;
        uint64_t t278 = gm_l6;
        uint64_t t279 = ((uintptr_t)t278) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t280;
        GM_ST(void *, (uint8_t *)&t280, (void *)(((uint8_t *)t277 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(t279));
        GM_ST(gm_b16_8, ((uint8_t *)t276), t280);
        void * t281 = gm_l0;
        uint64_t t282 = gm_l7;
        GM_ST(uint64_t, (((uint8_t *)t281) + 16), t282);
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
