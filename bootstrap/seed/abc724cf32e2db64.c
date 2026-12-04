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
typedef struct gm_cs9ufftihtbpo2 { uint32_t f0; uint32_t f1; } gm_cs9ufftihtbpo2;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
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
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct gm_cs7e9ppsd384bj { uint32_t f0; gm_csguankko4lmhd f1; } gm_cs7e9ppsd384bj;
_Static_assert(sizeof(gm_cs9ufftihtbpo2) == 8 && _Alignof(gm_cs9ufftihtbpo2) == 4 && offsetof(gm_cs9ufftihtbpo2, f0) == 0 && offsetof(gm_cs9ufftihtbpo2, f1) == 4, "layout of `LineCol`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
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
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; gm_b16_8 v1; } f1; } gm_tabb710d9mq2e;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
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
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; } f1; } gm_tftb1odc739t5;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(i: usize, x: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; void * v1; } f1; } gm_tq7s98ihonkju;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_cs7e9ppsd384bj) == 8 && _Alignof(gm_cs7e9ppsd384bj) == 4 && offsetof(gm_cs7e9ppsd384bj, f0) == 0 && offsetof(gm_cs7e9ppsd384bj, f1) == 4, "layout of `WithSlot`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
_Static_assert(sizeof(gm_tabb710d9mq2e) == 24 && _Alignof(gm_tabb710d9mq2e) == 8 && offsetof(gm_tabb710d9mq2e, f0) == 0 && offsetof(gm_tabb710d9mq2e, f1) == 8, "layout of `AllocError![]u8`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { uint64_t f0; gm_tf1bjg81u0glv f1; } gm_td38of7a349nj;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; } gm_td7pkamr64l0c;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(i: usize, x: string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftb1odc739t5) == 2 && _Alignof(gm_tftb1odc739t5) == 1 && offsetof(gm_tftb1odc739t5, f0) == 0 && offsetof(gm_tftb1odc739t5, f1) == 1, "layout of `AllocError!()`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(i: usize, x: Ty)`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
_Static_assert(sizeof(gm_tq7s98ihonkju) == 16 && _Alignof(gm_tq7s98ihonkju) == 8 && offsetof(gm_tq7s98ihonkju, f0) == 0 && offsetof(gm_tq7s98ihonkju, f1) == 8, "layout of `AllocError!^HandlerDecl`");
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tbgd14esf0jvi v1; } f1; } gm_ts5t31j0bugq1;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
typedef struct { gm_ts5t31j0bugq1 f0; uint8_t f1; uint8_t pe[7]; } gm_tck5nas0nf5v8;
_Static_assert(sizeof(gm_td38of7a349nj) == 32 && _Alignof(gm_td38of7a349nj) == 8 && offsetof(gm_td38of7a349nj, f0) == 0 && offsetof(gm_td38of7a349nj, f1) == 8, "layout of `(i: usize, x: IterPre)`");
_Static_assert(sizeof(gm_td7pkamr64l0c) == 80 && _Alignof(gm_td7pkamr64l0c) == 8 && offsetof(gm_td7pkamr64l0c, f0) == 0 && offsetof(gm_td7pkamr64l0c, f1) == 40, "layout of `(q: List(u32), r: List(u32))`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(i: usize, x: ParamInfo)`");
typedef struct { gm_tbci5ospk5nnn f0; uint8_t f1; uint8_t pe[7]; } gm_thrdpodrs8pgt;
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; } gm_tioi3jh9v22g5;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t428ue2u3hf5g v1; } f1; } gm_toa2vhe3l4hfr;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t pe[7]; } gm_tqqhoivahirr0;
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts5t31j0bugq1) == 40 && _Alignof(gm_ts5t31j0bugq1) == 8 && offsetof(gm_ts5t31j0bugq1, f0) == 0 && offsetof(gm_ts5t31j0bugq1, f1) == 8, "layout of `Packed`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tck5nas0nf5v8) == 48 && _Alignof(gm_tck5nas0nf5v8) == 8 && offsetof(gm_tck5nas0nf5v8, f0) == 0 && offsetof(gm_tck5nas0nf5v8, f1) == 40, "layout of `?Packed`");
typedef struct { uint64_t f0; gm_toa2vhe3l4hfr f1; } gm_tdr8bh2bm3fc8;
_Static_assert(sizeof(gm_thrdpodrs8pgt) == 56 && _Alignof(gm_thrdpodrs8pgt) == 8 && offsetof(gm_thrdpodrs8pgt, f0) == 0 && offsetof(gm_thrdpodrs8pgt, f1) == 48, "layout of `?Int`");
_Static_assert(sizeof(gm_tioi3jh9v22g5) == 56 && _Alignof(gm_tioi3jh9v22g5) == 8 && offsetof(gm_tioi3jh9v22g5, f0) == 0 && offsetof(gm_tioi3jh9v22g5, f1) == 8 && offsetof(gm_tioi3jh9v22g5, f2) == 48, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_toa2vhe3l4hfr) == 40 && _Alignof(gm_toa2vhe3l4hfr) == 8 && offsetof(gm_toa2vhe3l4hfr, f0) == 0 && offsetof(gm_toa2vhe3l4hfr, f1) == 8, "layout of `GenericArg`");
_Static_assert(sizeof(gm_tqqhoivahirr0) == 136 && _Alignof(gm_tqqhoivahirr0) == 8 && offsetof(gm_tqqhoivahirr0, f0) == 0 && offsetof(gm_tqqhoivahirr0, f1) == 16 && offsetof(gm_tqqhoivahirr0, f2) == 32 && offsetof(gm_tqqhoivahirr0, f3) == 40 && offsetof(gm_tqqhoivahirr0, f4) == 56 && offsetof(gm_tqqhoivahirr0, f5) == 64 && offsetof(gm_tqqhoivahirr0, f6) == 80 && offsetof(gm_tqqhoivahirr0, f7) == 96 && offsetof(gm_tqqhoivahirr0, f8) == 128, "layout of `FnSig`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tioi3jh9v22g5 v11; void * v12; void * v13; void * v14; gm_t3mf58gv9kf3n v15; void * v16; gm_tlljg61a2ctgq v17; gm_t3mf58gv9kf3n v18; gm_tao63pk3r18v5 v19; gm_tioie2ju3q4ul v20; gm_tupk62cr6lbdu v21; void * v22; gm_tgtub0v94d5u5 v23; gm_tgtub0v94d5u5 v24; gm_tgtub0v94d5u5 v25; gm_t3mf58gv9kf3n v26; gm_t3mf58gv9kf3n v27; void * v28; void * v29; void * v30; void * v31; void * v32; gm_tpe1hv3fekn05 v33; void * v34; void * v35; gm_tibupt4dmcqai v36; void * v37; void * v38; void * v39; void * v40; void * v41; gm_t79rbdv4rafe5 v42; void * v43; gm_tchr52g0ema53 v44; gm_t1s75i08qtptd v45; gm_t3mf58gv9kf3n v46; gm_tet9guhev5r4u v47; } f1; } gm_tu7bkdkp87id4;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tu7bkdkp87id4 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tcgeu322d6b2e;
_Static_assert(sizeof(gm_tdr8bh2bm3fc8) == 48 && _Alignof(gm_tdr8bh2bm3fc8) == 8 && offsetof(gm_tdr8bh2bm3fc8, f0) == 0 && offsetof(gm_tdr8bh2bm3fc8, f1) == 8, "layout of `(i: usize, x: GenericArg)`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_tu7bkdkp87id4) == 64 && _Alignof(gm_tu7bkdkp87id4) == 8 && offsetof(gm_tu7bkdkp87id4, f0) == 0 && offsetof(gm_tu7bkdkp87id4, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
typedef struct { uint64_t f0; gm_tcgeu322d6b2e f1; } gm_taj5j5edkl4s4;
typedef struct { gm_tcgeu322d6b2e f0; uint8_t f1; uint8_t pe[7]; } gm_tbiuh1hvlb0td;
_Static_assert(sizeof(gm_tcgeu322d6b2e) == 88 && _Alignof(gm_tcgeu322d6b2e) == 8 && offsetof(gm_tcgeu322d6b2e, f0) == 0 && offsetof(gm_tcgeu322d6b2e, f1) == 8 && offsetof(gm_tcgeu322d6b2e, f2) == 72, "layout of `Expr`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
typedef struct { uint64_t f0; gm_tcgeu322d6b2e f1; uint8_t f2; uint8_t pe[7]; } gm_tlaausfahk3ln;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t08olq97rscn3 f0; gm_tcgeu322d6b2e f1; } gm_tnv8opid9s8jb;
typedef struct { gm_ta6d02vm4prht f0; uint8_t f1; uint8_t pe[7]; } gm_trf21hcupcc4r;
_Static_assert(sizeof(gm_taj5j5edkl4s4) == 96 && _Alignof(gm_taj5j5edkl4s4) == 8 && offsetof(gm_taj5j5edkl4s4, f0) == 0 && offsetof(gm_taj5j5edkl4s4, f1) == 8, "layout of `(i: usize, x: Expr)`");
_Static_assert(sizeof(gm_tbiuh1hvlb0td) == 96 && _Alignof(gm_tbiuh1hvlb0td) == 8 && offsetof(gm_tbiuh1hvlb0td, f0) == 0 && offsetof(gm_tbiuh1hvlb0td, f1) == 88, "layout of `?Expr`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_tlaausfahk3ln) == 104 && _Alignof(gm_tlaausfahk3ln) == 8 && offsetof(gm_tlaausfahk3ln, f0) == 0 && offsetof(gm_tlaausfahk3ln, f1) == 8 && offsetof(gm_tlaausfahk3ln, f2) == 96, "layout of `ArgSource`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcgeu322d6b2e v0; gm_tnv8opid9s8jb v1; gm_tcgeu322d6b2e v2; } f1; } gm_tnt0hbcfpa0qo;
_Static_assert(sizeof(gm_tnv8opid9s8jb) == 120 && _Alignof(gm_tnv8opid9s8jb) == 8 && offsetof(gm_tnv8opid9s8jb, f0) == 0 && offsetof(gm_tnv8opid9s8jb, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_trf21hcupcc4r) == 120 && _Alignof(gm_trf21hcupcc4r) == 8 && offsetof(gm_trf21hcupcc4r, f0) == 0 && offsetof(gm_trf21hcupcc4r, f1) == 112, "layout of `?LocalBinding`");
typedef struct { gm_tnt0hbcfpa0qo f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t3lki7dtjncns;
_Static_assert(sizeof(gm_tnt0hbcfpa0qo) == 128 && _Alignof(gm_tnt0hbcfpa0qo) == 8 && offsetof(gm_tnt0hbcfpa0qo, f0) == 0 && offsetof(gm_tnt0hbcfpa0qo, f1) == 8, "layout of `ArgKind`");
_Static_assert(sizeof(gm_t3lki7dtjncns) == 144 && _Alignof(gm_t3lki7dtjncns) == 8 && offsetof(gm_t3lki7dtjncns, f0) == 0 && offsetof(gm_t3lki7dtjncns, f1) == 128, "layout of `Arg`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bind_available_effects_uav06po {
    gm_frame h;
    gm_toa2vhe3l4hfr l13; /* x */
    gm_b0_1 ret;
};
struct gm_fr_bind_literal_fallbacks_r2021qp {
    gm_frame h;
    void * l0; /* cx */
    void * l1; /* sig */
    void * l2; /* binds */
    uint8_t l11; /* mentions */
    gm_trqfvmjtt4sij l13; /* found */
    gm_b0_1 ret;
};
struct gm_fr_bind_unit_defaults_htn8poj {
    gm_frame h;
    gm_t5v0c8ia6a5mo l8; /* p */
    gm_b0_1 ret;
};
struct gm_fr_check_generic_constraint_6138rrh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_clearly_value_f7icrt5 {
    gm_frame h;
    gm_ta6d02vm4prht l3; /* b */
    uint8_t ret;
};
struct gm_fr_coerce_generic_args_9ald24q {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* out */
    gm_trqfvmjtt4sij l6; /* slot */
    gm_t5v0c8ia6a5mo l10; /* p */
    gm_td7pkamr64l0c ret;
};
struct gm_fr_comptime_arg_vtq6sop {
    gm_frame h;
    gm_ta6d02vm4prht l4; /* b */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_denotes_type_jgfet92 {
    gm_frame h;
    gm_tet9guhev5r4u l4; /* i */
    uint8_t ret;
};
struct gm_fr_effect_args_name_jgklot1 {
    gm_frame h;
    void * l0; /* s */
    uint32_t l2; /* pid */
    uint8_t l3; /* found */
    gm_toa2vhe3l4hfr l6; /* a */
    uint8_t ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_3l1ts9q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_4l4svrs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8fnsr5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8q3kspo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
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
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_v5cv86p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_60fjn21 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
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
struct gm_fr_extend_nkql463 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_fn_6gbbefs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_89in8j9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_bfunt71 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_l5strpr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_n9aglj7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_qtpj77g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_tqlm0ij {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_uualn6s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_3ifsvek {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_41hm2he {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_7u7i1da {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_8tl219j {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_9n2qn66 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_d2d7bae {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_dvcvfgj {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_itam0lj {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_kj30rlk {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_ldnd7h1 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_m4otrtu {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_obibpjh {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_qk20moi {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_qv493su {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_r57fu0b {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_s1gurul {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_vns89mr {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_generic_call_2tlofdi {
    gm_frame h;
    gm_tqqhoivahirr0 l5; /* sig */
    gm_t5v0c8ia6a5mo l10; /* p */
    gm_t5v0c8ia6a5mo l15; /* p */
    gm_trqfvmjtt4sij l16; /* named */
    gm_t3lki7dtjncns l19; /* a */
    gm_trqfvmjtt4sij l21; /* slot */
    gm_t5v0c8ia6a5mo l25; /* p */
    gm_ts5t31j0bugq1 l26; /* packed */
    gm_t3lki7dtjncns l32; /* a */
    gm_trqfvmjtt4sij l33; /* stmts */
    void * ret;
};
struct gm_fr_generic_call_packed_h7ssi9n {
    gm_frame h;
    void * l0; /* cx */
    gm_tqqhoivahirr0 l5; /* sig */
    gm_t5v0c8ia6a5mo l11; /* p */
    gm_trqfvmjtt4sij l12; /* named */
    gm_trqfvmjtt4sij l13; /* positional */
    gm_t3lki7dtjncns l16; /* a */
    gm_tcgeu322d6b2e l18; /* e */
    gm_trqfvmjtt4sij l20; /* targets */
    gm_t5v0c8ia6a5mo l24; /* p */
    gm_t5v0c8ia6a5mo l29; /* p */
    gm_trqfvmjtt4sij l30; /* binds */
    gm_trqfvmjtt4sij l31; /* literal_args */
    gm_trqfvmjtt4sij l33; /* values */
    gm_trqfvmjtt4sij l36; /* sources */
    gm_tcgeu322d6b2e l40; /* e */
    gm_t3lki7dtjncns l43; /* a */
    gm_tcgeu322d6b2e l45; /* e */
    gm_trqfvmjtt4sij l47; /* source_order */
    gm_tlaausfahk3ln l50; /* src */
    gm_trqfvmjtt4sij l51; /* iter_pre */
    gm_trqfvmjtt4sij l59; /* fixed */
    gm_t5v0c8ia6a5mo l68; /* p */
    uint8_t l73; /* unbound */
    gm_t5v0c8ia6a5mo l77; /* q */
    gm_tbiuh1hvlb0td l78; /* lit */
    gm_tcgeu322d6b2e l79; /* l */
    gm_tcgeu322d6b2e l80; /* arg */
    uint8_t l83; /* mentions_free */
    gm_trqfvmjtt4sij l85; /* found */
    gm_trqfvmjtt4sij l91; /* map */
    gm_trqfvmjtt4sij l96; /* written */
    gm_tlaausfahk3ln l100; /* src */
    gm_td7pkamr64l0c l101; /* coerced */
    gm_trqfvmjtt4sij l103; /* slot */
    void * ret;
};
struct gm_fr_generic_fn_from_expected_ok2k7go {
    gm_frame h;
    gm_tddtjfggdat0d l5; /* want */
    gm_tqqhoivahirr0 l6; /* sig */
    gm_trqfvmjtt4sij l7; /* runtime */
    gm_t5v0c8ia6a5mo l10; /* p */
    gm_trqfvmjtt4sij l11; /* binds */
    gm_trqfvmjtt4sij l16; /* targs */
    void * ret;
};
struct gm_fr_generic_type_args_mj9hh1l {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* targs */
    gm_t5v0c8ia6a5mo l19; /* p */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_given_by_name_pd5ma4t {
    gm_frame h;
    gm_t3lki7dtjncns l3; /* a */
    uint8_t ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_inferable_param_f80lrdi {
    gm_frame h;
    void * l0; /* s */
    uint32_t l3; /* pid */
    gm_t5v0c8ia6a5mo l10; /* q */
    uint32_t l11; /* all */
    uint32_t l12; /* computed */
    uint8_t ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_instantiation_vgsqc8f {
    gm_frame h;
    gm_b16_8 l2; /* args */
    gm_t5v0c8ia6a5mo l8; /* p */
    gm_trqfvmjtt4sij l9; /* targets */
    gm_t5v0c8ia6a5mo l13; /* p */
    gm_t5v0c8ia6a5mo l20; /* p */
    gm_tcgeu322d6b2e l24; /* e */
    gm_t5v0c8ia6a5mo l25; /* p */
    uint8_t ret;
};
struct gm_fr_is_site_8sr7vam {
    gm_frame h;
    gm_tet9guhev5r4u l2; /* i */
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
struct gm_fr_list_89e90o6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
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
struct gm_fr_list_lnmdod1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_oalq03d {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p2dh8s2 {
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
struct gm_fr_list_vp1djv1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_location_function_thau9ff {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_mentions_error_37knu7r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_no_inference_from_fn_klvrs5n {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_t4gut2c9fj1kt l5; /* d */
    gm_th7vjdre624ls l9; /* el */
    gm_b0_1 ret;
};
struct gm_fr_normalize_value_fgo7ofj {
    gm_frame h;
    gm_tbci5ospk5nnn l10; /* i */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_order_generic_args_m8gcs0c {
    gm_frame h;
    gm_b16_8 l5; /* source_order */
    gm_trqfvmjtt4sij l6; /* pre */
    gm_b16_8 ret;
};
struct gm_fr_param_constraints_2k5fnnl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_param_default_h93ci1m {
    gm_frame h;
    void * ret;
};
struct gm_fr_param_kind_a0aikmb {
    gm_frame h;
    gm_tnnjeerolos0a ret;
};
struct gm_fr_param_name_rbnop5l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0ee93e4 {
    gm_frame h;
    gm_tlaausfahk3ln l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_14olj4s {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_cl1fihl {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_tcgeu322d6b2e l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_th7vjdre624ls l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_h69n5fi {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_r2k6rjf {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_1sqb3ir {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_51kssak {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_61fb705 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_dv63scj {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_j7fb9h1 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_q44geqn {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_report_cannot_infer_tor1q4u {
    gm_frame h;
    gm_t5v0c8ia6a5mo l11; /* p */
    gm_t5v0c8ia6a5mo l19; /* q */
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_int_value_ngrqsok {
    gm_frame h;
    gm_tbci5ospk5nnn l5; /* i */
    gm_tbci5ospk5nnn l6; /* j */
    uint8_t ret;
};
struct gm_fr_set_bind_nsjnlvq {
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
struct gm_fr_source_location_nc1oola {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* fields */
    void * ret;
};
struct gm_fr_source_position_taggjb0 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_span_text_sv6qv18 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_stable_sort_by_3nevrtc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stable_sort_by_spa1mja {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_too_many_generic_args_bs99n7s {
    gm_frame h;
    gm_t5v0c8ia6a5mo l13; /* p */
    gm_b0_1 ret;
};
struct gm_fr_u8_ty_afkvj25 {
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
struct gm_fr_walk_v858co7 {
    gm_frame h;
    void * l0; /* s */
    gm_closure l2; /* f */
    gm_t53at80pfdus3 l3; /* k */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_add_note_46v502s(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_arg_value_gavegdu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_array_as_slice_gvflfg2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_available_7okjiog(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_available_effects_uav06po(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_literal_fallbacks_r2021qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unit_defaults_htn8poj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bound_to_5c11t0h(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_check_generic_constraint_6138rrh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint8_t gm_f_clearly_value_f7icrt5(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_coerce_generic_args_9ald24q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_comptime_arg_vtq6sop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_comptime_value_l5orc93(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2, void * a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_constraint_name_ombut3o(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_denotes_type_jgfet92(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_effect_args_name_jgklot1(void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3l1ts9q(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4l4svrs(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v5cv86p(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_nkql463(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_finish_call_kjknkfg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_6gbbefs(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_89in8j9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_bfunt71(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_l5strpr(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_n9aglj7(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_fn_name_at_5o2j1h9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_qtpj77g(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void * gm_f_fn_ref_aqs2fl4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_tqlm0ij(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_uualn6s(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) void gm_f_for_each_component_o5cuh7c(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_format_3ifsvek(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_41hm2he(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_7u7i1da(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_8tl219j(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_9n2qn66(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_9u9ohk5(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_d2d7bae(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_dvcvfgj(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_fdoda7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_h5s5tmr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_itam0lj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_kj30rlk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_ldnd7h1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_m4otrtu(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_obibpjh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_qk20moi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_qv493su(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_r57fu0b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_rkil4k4(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_roumpdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_rqlkk21(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_s1gurul(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_vns89mr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void * gm_f_generic_call_2tlofdi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_generic_call_packed_h7ssi9n(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_generic_fn_from_expected_ok2k7go(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_generic_type_args_mj9hh1l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint8_t gm_f_given_by_name_pd5ma4t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_inferable_param_f80lrdi(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) uint32_t gm_f_instantiate_35r5pb2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) uint8_t gm_f_int_fits_imbqv0c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_int_key_dmcraup(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_const_ref_arg_s0f37he(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_instantiation_vgsqc8f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0);
__attribute__((aligned(4))) void gm_f_iterator_arg_r0if28f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_iterator_call_as_value_00i5mch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_key_int_pqscuvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_cs9ufftihtbpo2 gm_f_line_col_9vn24mu(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_89e90o6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lnmdod1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p2dh8s2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_location_function_thau9ff(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_looks_like_type_ho5qv1k(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_s39veq6(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_match_params_6vndkud(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, void * a3);
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_merge_sort_3cnr3mo(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_merge_sort_fp6fkii(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tq7s98ihonkju gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_no_inference_from_fn_klvrs5n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_normalize_value_fgo7ofj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_not_first_class_dve75oi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_order_generic_args_m8gcs0c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, void * a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_pack_rest_args_cknfrfl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_constraints_2k5fnnl(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_param_default_h93ci1m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_param_index_78k4iut(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_tnnjeerolos0a gm_f_param_kind_a0aikmb(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_name_rbnop5l(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_0ee93e4(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_14olj4s(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_3ef746b(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_cl1fihl(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_h69n5fi(void * a0, gm_cs7e9ppsd384bj a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_im9d4ro(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_k3l9nic(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_push_o4ckdr1(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_r2k6rjf(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_ucgmlo2(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_vd1290p(void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_effects_0eel5vu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_0jmnnpk(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_1sqb3ir(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_2onqfca(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_51kssak(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_dv63scj(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h08har5_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_hkmvuvc(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j4iu2lk(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j7fb9h1(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_k4j2gj3(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_q44geqn(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_raw_4ag1s1i(void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_remove_iqb0btt(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_cannot_infer_tor1q4u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_effect_arg_4h6q4qv(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_same_int_value_ngrqsok(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_satisfies_p0n2er8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_second_class_part_k6i54mk(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_bind_nsjnlvq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_source_location_nc1oola(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_source_location_ty_slllard(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint64_t gm_f_source_position_taggjb0(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_spread_generic_args_8qtof2f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_3nevrtc(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_spa1mja(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_subst_a2s1mb3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_subst_effects_jnlbu5m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_too_many_generic_args_bs99n7s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_b16_8 a3, gm_b16_8 a4, uint64_t a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_param_3av4r8i(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2);
extern uint8_t gm_krfe2qhfjac[40] __attribute__((aligned(8)));
extern uint8_t gm_ku7f746mra3[40] __attribute__((aligned(8)));
extern const uint8_t gm_s14lpmr3v2vk3[57];
extern const uint8_t gm_s1cbu3jc19u4t[36];
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s26emr7fhbmjr[22];
extern const uint8_t gm_s27tmg3h56aru[53];
extern const uint8_t gm_s2pmug7pm7rdg[31];
extern const uint8_t gm_s6kdis17b15fm[114];
extern const uint8_t gm_s8pjuqfuormq3[51];
extern const uint8_t gm_s9h42skj8t388[90];
extern const uint8_t gm_sa9e77lq9q04p[16];
extern const uint8_t gm_sb7685j14iksa[41];
extern const uint8_t gm_sb7jq1p8shp96[113];
extern const uint8_t gm_sett0rbmg4jjf[60];
extern const uint8_t gm_sf7ldnukv79cp[24];
extern const uint8_t gm_sg47f6qrh6jrs[32];
extern const uint8_t gm_sg58j44mq0qb5[61];
extern const uint8_t gm_sg7ronlh5k7js[84];
extern const uint8_t gm_sgj7bt7nru3s1[27];
extern const uint8_t gm_sjjcm6bafumir[47];
extern const uint8_t gm_slbgk65sat4bm[8];
extern const uint8_t gm_smq842qg8d7u6[119];
extern const uint8_t gm_so1us53sh0cre[44];
extern const uint8_t gm_sonq8sf0vvvvr[127];
extern const uint8_t gm_spgfbquq93iqp[43];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcgfglnv8p059r[];
extern const char gm_srckg5f2c0p31ur[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcrorgjlg51brd[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srqr27qbutlf7[78];
extern const uint8_t gm_srv4cua6q51nq[5];
extern const uint8_t gm_sseb1k7dlt7ge[67];
extern const uint8_t gm_stl5olh2jfr0d[40];
extern const gm_tmpl gm_tpl06vq09a1bq44;
extern const gm_tmpl gm_tpl0e4rd6ag9tqa;
extern const gm_tmpl gm_tpl0n7kmejjk8it;
extern const gm_tmpl gm_tpl0rlavm9oqi24;
extern const gm_tmpl gm_tpl1o8uodh0pvjc;
extern const gm_tmpl gm_tpl5g0hj2vn6uah;
extern const gm_tmpl gm_tpl7r51aeh92b80;
extern const gm_tmpl gm_tpl82nt5tav1er7;
extern const gm_tmpl gm_tplablvqji1bpu7;
extern const gm_tmpl gm_tplbn5t5stpvru2;
extern const gm_tmpl gm_tplfdsuiujvavc8;
extern const gm_tmpl gm_tplhonv8g349dv9;
extern const gm_tmpl gm_tplidajav2hoc6k;
extern const gm_tmpl gm_tplj0t0s73b2v4j;
extern const gm_tmpl gm_tpllir4kiseuk2b;
extern const gm_tmpl gm_tplnevoink17fov;
extern const gm_tmpl gm_tplrq1qj3euarkk;
extern const gm_type gm_tyo86ks9qkvt;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b) {
    if (a[8] != b[8]) return false;
    return !a[8] || gm_eq6groq37ram(a, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqkricceou4u(const uint8_t *a, const uint8_t *b) {
    if (a[4] != b[4]) return false;
    return !a[4] || gm_eq467d5cm1d5(a, b);
}
inline __attribute__((aligned(4))) void gm_f_add_note_46v502s(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tftb1odc739t5 gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_tftb1odc739t5 t5 = gm_f_push_3ef746b(t3, t4);
    gm_l2 = t5;
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (!t6) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l2) + 1, gm_srcgfglnv8p059r, 96, 5);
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
    gm_f_push_o4ckdr1(t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_effects_r0iv3pv F;
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&t2));
    gm_tnpifv20irnph t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3l1ts9q(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3l1ts9q F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 104)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4l4svrs(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_4l4svrs F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8fnsr5h F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_v5cv86p(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_v5cv86p F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 645, 10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eq_60fjn21 F;
    GM_STACK_CHECK_SHALLOW(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = ((t2 == t3));
    if (t4) {
        gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
        gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        int32_t t9 = gm_f_mag_cmp_s39veq6(t6, t8);
        uint8_t t10 = ((t9 == ((int32_t)0LL)));
        gm_l2 = t10;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t11 = gm_l2;
    F.ret = t11;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_nkql463(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_extend_nkql463 F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* xs */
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
    uint64_t r7; bool o8 = __builtin_sub_overflow(t5, t6, &r7);
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 80, 8);
    uint64_t t9 = r7;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        void * t12 = gm_l0;
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t14 = gm_l1;
        gm_tftb1odc739t5 t15 = gm_f_regrow_h08har5_2(t12, t13, t14);
        gm_l3 = t15;
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t16) {
        } else {
            gm_t9qkh0rsooc8d t17 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t18;
            ((uint8_t *)&t18)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t17);
            F.ret = t18;
            goto gm_fret;
        }
    } else {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, ((uint8_t *)t19));
        uint64_t t21 = gm_l2;
        uint64_t t22 = gm_l2;
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r24; bool o25 = __builtin_add_overflow(t22, t23, &r24);
        if (o25) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 84, 36);
        uint64_t t26 = r24;
        uint64_t t27 = ((uintptr_t)t26) - (uintptr_t)t21;
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t20 + (uintptr_t)t21 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
        gm_b16_8 t29 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t28)), GM_LD(void *, ((uint8_t *)&t29)), GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) * 32);
    }
    void * t30 = gm_l0;
    void * t31 = gm_l0;
    void * t32 = GM_LD(void *, ((uint8_t *)t31));
    uint64_t t33 = gm_l2;
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
    if (o36) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 86, 30);
    uint64_t t37 = r35;
    uint64_t t38 = ((uintptr_t)t37) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t39;
    GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t32 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
    GM_ST(gm_b16_8, ((uint8_t *)t30), t39);
    gm_tftb1odc739t5 t40;
    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
    ((uint8_t *)&t40)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t40 + 1), GM_ZERO(gm_b0_1));
    F.ret = t40;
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_89in8j9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_fn_89in8j9 F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_order_generic_args_m8gcs0c *)((&F.h)->up))->l5));
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)t3));
    uint64_t t5 = gm_f_source_position_taggjb0(t2, t4);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_order_generic_args_m8gcs0c *)((&F.h)->up))->l5));
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)t7));
    uint64_t t9 = gm_f_source_position_taggjb0(t6, t8);
    uint8_t t10 = (t5 < t9);
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_bfunt71(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_bfunt71 F;
    gm_t88rcucg1b7uk gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l0));
    gm_t88rcucg1b7uk t3 = gm_l0;
    gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_walk_v858co7 *)((&F.h)->up))->l2));
    gm_f_walk_v858co7(t2, GM_CONV(gm_csguankko4lmhd, t3), t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_l5strpr(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_l5strpr F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 37u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 96));
    void * t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 96));
    uint8_t t6 = (t3 < t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_tqlm0ij(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_tqlm0ij F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_effect_args_name_jgklot1 *)((&F.h)->up))->l0));
        void * t3 = (void *)(((uint8_t *)t2) + 8);
        gm_t88rcucg1b7uk t4 = gm_l0;
        gm_t53at80pfdus3 t5;
        gm_f_kind_jcnt4hm((void *)&t5, t3, GM_CONV(gm_csguankko4lmhd, t4));
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_effect_args_name_jgklot1 *)((&F.h)->up))->l2));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t5) + 0));
        uint8_t t8 = (uint8_t)(t7 == ((uint8_t)19ULL));
        if (t8) {
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&t5) + 8));
            t8 = (uint8_t)(t9 == t6);
        }
        uint8_t t10 = (uint8_t)(t8);
        gm_t53at80pfdus3 t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)19ULL));
        GM_ST(uint32_t, ((uint8_t *)&t11 + 8), t6);
        if (t10) {
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_effect_args_name_jgklot1 *)((&F.h)->up))->l3), ((uint8_t)1));
        }
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_format_3ifsvek(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3ifsvek F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg58j44mq0qb5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplablvqji1bpu7), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_41hm2he(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_41hm2he F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9h42skj8t388));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(89));
    gm_tfeab279c16rr t3 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a0));
    gm_f_format_h5s5tmr((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplfdsuiujvavc8), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_7u7i1da(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7u7i1da F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sett0rbmg4jjf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(59));
    gm_tfeab279c16rr t3 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a0));
    gm_f_format_9u9ohk5((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplidajav2hoc6k), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_8tl219j(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8tl219j F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srqr27qbutlf7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(77));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl82nt5tav1er7), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_9n2qn66(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9n2qn66 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg47f6qrh6jrs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl5g0hj2vn6uah), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_d2d7bae(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d2d7bae F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s14lpmr3v2vk3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_tfeab279c16rr t3 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a0));
    gm_f_format_9u9ohk5((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl0rlavm9oqi24), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_dvcvfgj(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dvcvfgj F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so1us53sh0cre));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(43));
    gm_tf1bjg81u0glv t3 = GM_LD(gm_tf1bjg81u0glv, ((uint8_t *)a0));
    gm_f_format_rkil4k4((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplnevoink17fov), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_itam0lj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_itam0lj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb7685j14iksa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplhonv8g349dv9), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_kj30rlk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kj30rlk F;
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjjcm6bafumir));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_t0uuhaljsf410 t3 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)a0));
    gm_f_format_rqlkk21((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl06vq09a1bq44), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_ldnd7h1(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ldnd7h1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb7jq1p8shp96));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(112));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplj0t0s73b2v4j), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_m4otrtu(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_m4otrtu F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smq842qg8d7u6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(118));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl0n7kmejjk8it), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_obibpjh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_obibpjh F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spgfbquq93iqp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_tfeab279c16rr t3 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a0));
    gm_f_format_9u9ohk5((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpllir4kiseuk2b), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_qk20moi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qk20moi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1cbu3jc19u4t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplbn5t5stpvru2), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_qv493su(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qv493su F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s27tmg3h56aru));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplrq1qj3euarkk), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_r57fu0b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_r57fu0b F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2pmug7pm7rdg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_tfeab279c16rr t3 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a0));
    gm_f_format_9u9ohk5((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl7r51aeh92b80), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_s1gurul(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s1gurul F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sonq8sf0vvvvr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(126));
    gm_tfeab279c16rr t3 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)a0));
    gm_f_format_9u9ohk5((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl0e4rd6ag9tqa), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_vns89mr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vns89mr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sf7ldnukv79cp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(23));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl1o8uodh0pvjc), t2);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ci6airg F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    uint16_t t4 = gm_l2;
    gm_tjcj4j2gbh6c8 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(uint16_t, ((uint8_t *)&t5 + 2), t4);
    gm_t53at80pfdus3 t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_site_8sr7vam F;
    void * gm_l0; /* p */
    void * gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t4 = gm_l0;
    uint8_t t5 = (uint8_t)(GM_LD(void *, (((uint8_t *)t4) + 32)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)t4) + 32));
        gm_l1 = t6;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t7 = gm_l1;
            uint8_t t8 = GM_LD(uint8_t, ((((uint8_t *)t7) + 8) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)50ULL));
            if (!t9) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t7) + 8) + 8), 56);
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sa9e77lq9q04p));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(15));
            uint8_t t12 = (gm_eq0iqiubfm7e(((uint8_t *)&t10), ((uint8_t *)&t11)));
            F.ret = t12;
            goto gm_fret;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) void gm_f_list_89e90o6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_89e90o6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_4l4svrs();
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
inline __attribute__((aligned(4))) void gm_f_list_lnmdod1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lnmdod1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3l1ts9q();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_p2dh8s2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p2dh8s2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_v5cv86p();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb();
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
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mentions_error_37knu7r F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 255, 62);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)4ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_constraints_2k5fnnl(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_constraints_2k5fnnl F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 1128));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1128) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckg5f2c0p31ur, 252, 78);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)t3) + (uintptr_t)t5 * 48) + 8));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_param_default_h93ci1m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_param_default_h93ci1m F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* module */
    void * gm_l3; /* d */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_tl874t2atnlh3 gm_l5; /* span */
    GM_STACK_CHECK(&F, 138u);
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
    uint8_t t3 = gm_f_is_site_8sr7vam(t2);
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        void * t5 = gm_l0;
        uint64_t t6 = gm_l2;
        void * t7 = gm_l3;
        gm_t88rcucg1b7uk t8 = gm_l4;
        void * t9 = gm_f_default_value_lo723gi((void *)NULL, cx, NULL, t5, t6, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    gm_tl874t2atnlh3 t11 = gm_l5;
    void * t12 = gm_f_source_location_nc1oola((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t12;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tnnjeerolos0a gm_f_param_kind_a0aikmb(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_kind_a0aikmb F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 1128));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1128) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srckg5f2c0p31ur, 249, 62);
    gm_tnnjeerolos0a t6 = GM_LD(gm_tnnjeerolos0a, (((uint8_t *)t3) + (uintptr_t)t5 * 48));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_0ee93e4(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_0ee93e4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3l1ts9q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_q44geqn(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 104), ((uint8_t *)a1), 104);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_14olj4s(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_14olj4s F;
    void * gm_l0; /* l */
    gm_tf1bjg81u0glv gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_v5cv86p();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_51kssak(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 24), ((uint8_t *)a1), 24);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_cl1fihl(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_cl1fihl F;
    void * gm_l0; /* l */
    gm_thsh8t5u55gps gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_4l4svrs();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_dv63scj(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 20), ((uint8_t *)a1), 20);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_d943vgp F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_61fb705(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 88), ((uint8_t *)&F.l1), 88);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_d943vgp_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_61fb705_2(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 88), ((uint8_t *)&F.l1), 88);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_h69n5fi(void * a0, gm_cs7e9ppsd384bj a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tplpbqf3duvn3, a1);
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_1sqb3ir(t8, ((uint64_t)1ULL), t10);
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
    gm_tplpbqf3duvn3 t18 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t16) + (uintptr_t)t17 * 8), t18);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_im9d4ro(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_2onqfca(t8, ((uint64_t)1ULL), t10);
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
    uint32_t t18 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t16) + (uintptr_t)t17 * 4), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_k3l9nic(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_j4iu2lk(t8, ((uint64_t)1ULL), t10);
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
    gm_t88rcucg1b7uk t18 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t17 * 4), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_r2k6rjf(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_r2k6rjf F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8q3kspo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_j7fb9h1(t8, ((uint64_t)1ULL), t10);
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
    void * t18 = gm_l1;
    GM_ST(void *, (((uint8_t *)t16) + (uintptr_t)t17 * 8), t18);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_ucgmlo2(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_k4j2gj3(t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_vd1290p(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_hkmvuvc(t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_1sqb3ir(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_1sqb3ir F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_2onqfca(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_2onqfca F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_51kssak(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_51kssak F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_61fb705 F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_dv63scj(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_dv63scj F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)20ULL), ((uint64_t)4ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h08har5_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_h08har5_2 F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_hkmvuvc(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j4iu2lk(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_j4iu2lk F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j7fb9h1(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_j7fb9h1 F;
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_k4j2gj3(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_q44geqn(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_q44geqn F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)104ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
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
    gm_f_push_o4ckdr1(t2, &t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_text_sv6qv18 F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t7 = gm_f_file_o15fqku(t5, t6);
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 16));
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 16) + 8));
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t12 = (uintptr_t)t10;
    uint64_t t13 = (uintptr_t)t11;
    if (t12 > t13 || t13 > (uintptr_t)t9) gm_trap_slice(t12, t13, t9, gm_srcrorgjlg51brd, 727, 60);
    uint64_t t14 = ((uintptr_t)t11) - (uintptr_t)t10;
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t8 + (uintptr_t)t10 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_3nevrtc(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stable_sort_by_3nevrtc F;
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
    gm_f_merge_sort_3cnr3mo(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_stable_sort_by_spa1mja(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stable_sort_by_spa1mja F;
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
    gm_f_merge_sort_fp6fkii(t2, t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_walk_v858co7(void * a0, gm_csguankko4lmhd a1, gm_closure a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_walk_v858co7 F;
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    F.l2 = a2;
    gm_closure t2 = F.l2;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(gm_csguankko4lmhd))GM_PTR_UNTAG(t6))(GM_CONV(gm_csguankko4lmhd, t3));
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_t88rcucg1b7uk))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = F.l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_t53at80pfdus3 t11;
    gm_f_kind_jcnt4hm((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
    F.l3 = t11;
    void * t12 = (void *)((uint8_t *)&F.l3);
    gm_closure t13 = ((gm_closure){(void *)gm_f_fn_bfunt71, (void *)&F.h, cx});
    gm_f_for_each_component_o5cuh7c(t12, t13);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_available_effects_uav06po(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_bind_available_effects_uav06po F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    void * gm_l2; /* binds */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* pid */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* e */
    gm_b16_8 gm_l9; /* avail */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_t88rcucg1b7uk gm_l14; /* xt */
    gm_t88rcucg1b7uk gm_l15; /* yt */
    GM_STACK_CHECK(&F, 786u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tkn42u7na3t81 gm_l18;
    gm_tdr8bh2bm3fc8 gm_l19;
    void * t22 = gm_l1;
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t22) + 80));
    gm_l3 = t23;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t29 = gm_l4;
                {
                    {
                        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t27) + (uintptr_t)t29 * 4));
                        gm_l5 = t30;
                        void * t31 = gm_l2;
                        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
                        gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                        uint32_t t34 = gm_l5;
                        gm_tkn42u7na3t81 t35 = gm_f_bound_to_5c11t0h(t33, t34);
                        gm_l18 = t35;
                        {
                            {
                                uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                if (t36) {
                                    goto gm_lb7;
                                }
                                gm_l17 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l17 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 347, 12);
                        }
gm_lb6:;
                        uint8_t t37 = gm_l17;
                        if (t37) {
                            gm_l16 = ((uint8_t)1);
                        } else {
                            void * t38 = gm_l0;
                            void * t39 = GM_LD(void *, ((uint8_t *)t38));
                            uint32_t t40 = gm_l5;
                            gm_tnnjeerolos0a t41 = gm_f_param_kind_a0aikmb(t39, t40);
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&t41) + 0));
                            uint8_t t43 = (uint8_t)(!(t42 == ((uint8_t)1ULL)));
                            gm_tnnjeerolos0a t44;
                            GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)1ULL));
                            gm_l16 = t43;
                        }
                        uint8_t t45 = gm_l16;
                        if (t45) {
                            goto gm_lb3;
                        }
                        void * t46 = gm_l1;
                        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)t46) + 64));
                        gm_l6 = t47;
                        gm_l7 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t48 = gm_l7;
                                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint8_t t50 = (t48 < t49);
                                if (!t50) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t51 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                    uint64_t t53 = gm_l7;
                                    {
                                        {
                                            memmove(((uint8_t *)&gm_l8), (((uint8_t *)t51) + (uintptr_t)t53 * 24), 24);
                                            void * t54 = gm_l0;
                                            void * t55 = GM_LD(void *, ((uint8_t *)t54));
                                            void * t56 = (void *)((uint8_t *)&gm_l8);
                                            uint32_t t57 = gm_l5;
                                            uint8_t t58 = gm_f_effect_args_name_jgklot1(t55, t56, t57);
                                            uint8_t t59 = (uint8_t)!t58;
                                            if (t59) {
                                                goto gm_lb11;
                                            }
                                            void * t60 = gm_l0;
                                            uint32_t t61 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                            gm_b16_8 t62 = gm_f_available_7okjiog((void *)NULL, cx, NULL, t60, t61);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l9 = t62;
                                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                            uint8_t t64 = (!(t63 == ((uint64_t)1ULL)));
                                            if (t64) {
                                                goto gm_lb11;
                                            }
                                            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                                            gm_l10 = t65;
                                            gm_l11 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t66 = gm_l11;
                                                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint8_t t68 = (t66 < t67);
                                                    if (!t68) {
                                                        goto gm_lb14;
                                                    }
                                                    {
                                                        {
                                                            uint64_t t69 = gm_l11;
                                                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                            uint64_t t72 = gm_l11;
                                                            gm_toa2vhe3l4hfr t73 = GM_LD(gm_toa2vhe3l4hfr, (((uint8_t *)t70) + (uintptr_t)t72 * 40));
                                                            GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t69);
                                                            GM_ST(gm_toa2vhe3l4hfr, ((uint8_t *)&gm_l19 + 8), t73);
                                                        }
                                                        {
                                                            {
                                                                uint64_t t74 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                                                gm_l12 = t74;
                                                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l19) + 8), 40);
                                                                {
                                                                    {
                                                                        uint64_t t75 = gm_l12;
                                                                        void * t76 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                                        uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t77, gm_srcrorgjlg51brd, 353, 24);
                                                                        uint64_t t78 = GM_LD(uint64_t, (((((uint8_t *)t76) + (uintptr_t)((uint64_t)0ULL) * 24) + 8) + 8));
                                                                        uint8_t t79 = (t75 < t78);
                                                                        if (!t79) {
                                                                            goto gm_lb20;
                                                                        }
                                                                        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                                                        uint8_t t81 = (uint8_t)(t80 == ((uint8_t)0ULL));
                                                                        if (!t81) {
                                                                            goto gm_lb20;
                                                                        }
                                                                        gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 8));
                                                                        gm_l14 = t82;
                                                                        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                                                        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_srcrorgjlg51brd, 353, 78);
                                                                        void * t85 = GM_LD(void *, ((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 24) + 8));
                                                                        uint64_t t86 = GM_LD(uint64_t, (((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 24) + 8) + 8));
                                                                        uint64_t t87 = gm_l12;
                                                                        if ((uintptr_t)t87 >= (uintptr_t)(t86)) gm_trap_index((uintptr_t)t87, t86, gm_srcrorgjlg51brd, 353, 78);
                                                                        uint8_t t88 = GM_LD(uint8_t, ((((uint8_t *)t85) + (uintptr_t)t87 * 40) + 0));
                                                                        uint8_t t89 = (uint8_t)(t88 == ((uint8_t)0ULL));
                                                                        if (!t89) {
                                                                            goto gm_lb20;
                                                                        }
                                                                        gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t85) + (uintptr_t)t87 * 40) + 8));
                                                                        gm_l15 = t90;
                                                                        void * t91 = gm_l0;
                                                                        void * t92 = GM_LD(void *, ((uint8_t *)t91));
                                                                        gm_t88rcucg1b7uk t93 = gm_l14;
                                                                        gm_t88rcucg1b7uk t94 = gm_l15;
                                                                        void * t95 = gm_l2;
                                                                        gm_b0_1 t96 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t92, t93, t94, t95);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        goto gm_lb19;
                                                                    }
gm_lb20:;
                                                                }
gm_lb19:;
                                                                goto gm_lb17;
                                                            }
gm_lb18:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 352, 13);
                                                        }
gm_lb17:;
                                                    }
gm_lb16:;
                                                    uint64_t t97 = gm_l11;
                                                    uint64_t r98; bool o99 = __builtin_add_overflow(t97, ((uint64_t)1ULL), &r98);
                                                    uint64_t t100 = r98;
                                                    gm_l11 = t100;
                                                }
                                            }
gm_lb14:;
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 348, 9);
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                uint64_t t101 = gm_l7;
                                uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                                uint64_t t104 = r102;
                                gm_l7 = t104;
                            }
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 346, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t105 = gm_l4;
            uint64_t r106; bool o107 = __builtin_add_overflow(t105, ((uint64_t)1ULL), &r106);
            uint64_t t108 = r106;
            gm_l4 = t108;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_literal_fallbacks_r2021qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_bind_literal_fallbacks_r2021qp F;
    gm_b16_8 gm_l3; /* literal_args */
    uint8_t gm_l4; /* any_free */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* g */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_thsh8t5u55gps gm_l10; /* la */
    gm_t88rcucg1b7uk gm_l12; /* t */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l16; /* b */
    GM_STACK_CHECK(&F, 698u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l17;
    gm_tkn42u7na3t81 gm_l18;
    uint8_t gm_l19;
    gm_tnnjeerolos0a gm_l20;
    uint8_t gm_l21;
    gm_tkn42u7na3t81 gm_l22;
    gm_tftb1odc739t5 gm_l23;
    gm_l4 = ((uint8_t)0);
    void * t28 = F.l1;
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 80));
    gm_l5 = t29;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t31 = gm_l6;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t33 = (t31 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            {
                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t36 = gm_l6;
                {
                    {
                        uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_l7 = t37;
                        {
                            {
                                void * t38 = F.l2;
                                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)t38));
                                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                                uint32_t t41 = gm_l7;
                                gm_tkn42u7na3t81 t42 = gm_f_bound_to_5c11t0h(t40, t41);
                                gm_l18 = t42;
                                {
                                    {
                                        uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                        if (t43) {
                                            goto gm_lb9;
                                        }
                                        gm_l17 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l17 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 311, 12);
                                }
gm_lb8:;
                                uint8_t t44 = gm_l17;
                                if (!t44) {
                                    goto gm_lb7;
                                }
                                void * t45 = F.l0;
                                void * t46 = GM_LD(void *, ((uint8_t *)t45));
                                uint32_t t47 = gm_l7;
                                gm_tnnjeerolos0a t48 = gm_f_param_kind_a0aikmb(t46, t47);
                                gm_l20 = t48;
                                {
                                    {
                                        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                        uint8_t t50 = (uint8_t)(t49 == ((uint8_t)2ULL));
                                        if (!t50) {
                                            goto gm_lb12;
                                        }
                                        gm_l19 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l19 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 311, 54);
                                }
gm_lb11:;
                                uint8_t t51 = gm_l19;
                                if (!t51) {
                                    goto gm_lb7;
                                }
                                gm_l4 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 310, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l6;
            uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)1ULL), &r53);
            uint64_t t55 = r53;
            gm_l6 = t55;
        }
    }
gm_lb1:;
    uint8_t t56 = gm_l4;
    if (t56) {
        gm_b16_8 t57 = gm_l3;
        gm_l8 = t57;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t59 = gm_l9;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t61 = (t59 < t60);
                if (!t61) {
                    goto gm_lb14;
                }
                {
                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t64 = gm_l9;
                    {
                        {
                            {
                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t62) + (uintptr_t)t64 * 20), 20);
                            }
                            F.l11 = ((uint8_t)0);
                            void * t65 = F.l0;
                            void * t66 = GM_LD(void *, ((uint8_t *)t65));
                            gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
                            gm_closure t68 = ((gm_closure){(void *)gm_f_fn_uualn6s, (void *)&F.h, cx});
                            gm_f_walk_v858co7(t66, GM_CONV(gm_csguankko4lmhd, t67), t68);
                            if (gm_unw.kind) {
                                goto gm_ll58;
                            }
                            uint8_t t69 = F.l11;
                            uint8_t t70 = (uint8_t)!t69;
                            if (t70) {
                                goto gm_lb16;
                            }
                            void * t71 = F.l0;
                            gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 4));
                            gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 8));
                            gm_t88rcucg1b7uk t74 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t71, t72, t73);
                            if (gm_unw.kind) {
                                goto gm_ll58;
                            }
                            gm_l12 = t74;
                            {
                                gm_trqfvmjtt4sij t75;
                                gm_f_list_oalq03d((void *)&t75, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll58;
                                }
                                F.l13 = t75;
                            }
                            void * t76 = F.l0;
                            void * t77 = GM_LD(void *, ((uint8_t *)t76));
                            gm_t88rcucg1b7uk t78 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
                            gm_t88rcucg1b7uk t79 = gm_l12;
                            void * t80 = (void *)((uint8_t *)&F.l13);
                            gm_b0_1 t81 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t77, t78, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_ll58;
                            }
                            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_l14 = t82;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t84 = gm_l15;
                                    uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t86 = (t84 < t85);
                                    if (!t86) {
                                        goto gm_lb19;
                                    }
                                    {
                                        void * t87 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t89 = gm_l15;
                                        {
                                            {
                                                gm_tplpbqf3duvn3 t90 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t87) + (uintptr_t)t89 * 8));
                                                gm_l16 = t90;
                                                void * t91 = F.l2;
                                                gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)t91));
                                                gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
                                                uint32_t t94 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                                                gm_tkn42u7na3t81 t95 = gm_f_bound_to_5c11t0h(t93, t94);
                                                gm_l22 = t95;
                                                {
                                                    {
                                                        uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l22))[4] != 0);
                                                        if (t96) {
                                                            goto gm_lb25;
                                                        }
                                                        gm_l21 = ((uint8_t)1);
                                                        goto gm_lb24;
                                                    }
gm_lb25:;
                                                    {
                                                        gm_l21 = ((uint8_t)0);
                                                        goto gm_lb24;
                                                    }
gm_lb26:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 324, 20);
                                                }
gm_lb24:;
                                                uint8_t t97 = gm_l21;
                                                if (t97) {
                                                    void * t98 = F.l2;
                                                    gm_tplpbqf3duvn3 t99 = gm_l16;
                                                    gm_tftb1odc739t5 t100 = gm_f_push_h69n5fi(t98, GM_CONV(gm_cs7e9ppsd384bj, t99));
                                                    gm_l23 = t100;
                                                    uint8_t t101 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                                                    if (!t101) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 1, gm_srcrorgjlg51brd, 324, 66);
                                                }
                                                goto gm_lb22;
                                            }
gm_lb23:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 323, 13);
                                        }
gm_lb22:;
                                    }
gm_lb21:;
                                    uint64_t t102 = gm_l15;
                                    uint64_t r103; bool o104 = __builtin_add_overflow(t102, ((uint64_t)1ULL), &r103);
                                    uint64_t t105 = r103;
                                    gm_l15 = t105;
                                }
                            }
gm_lb19:;
                            goto gm_lb17;
                        }
gm_lb18:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 314, 9);
                    }
gm_lb17:;
                }
gm_lb16:;
                uint64_t t106 = gm_l9;
                uint64_t r107; bool o108 = __builtin_add_overflow(t106, ((uint64_t)1ULL), &r107);
                uint64_t t109 = r107;
                gm_l9 = t109;
            }
        }
        goto gm_ls110;
gm_ll58:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb14; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb16; }
        }
        goto gm_lad;
gm_ls110:;
gm_lb14:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_unit_defaults_htn8poj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_bind_unit_defaults_htn8poj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* values */
    void * gm_l3; /* binds */
    void * gm_l4; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint32_t gm_l9; /* pid */
    void * gm_l10; /* d */
    gm_b16_8 gm_l11; /* elems */
    GM_STACK_CHECK(&F, 610u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tgsvmddj3e85e gm_l12;
    gm_t53at80pfdus3 gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tkn42u7na3t81 gm_l16;
    gm_tftb1odc739t5 gm_l17;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_l4 = t19;
    void * t20 = gm_l1;
    gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t20) + 40));
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
    gm_l5 = t22;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t26 = gm_l6;
                    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t29 = gm_l6;
                    gm_t5v0c8ia6a5mo t30 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t27) + (uintptr_t)t29 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l12 + 0), t26);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l12 + 8), t30);
                }
                {
                    {
                        uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                        gm_l7 = t31;
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l12) + 8), 56);
                        {
                            {
                                void * t32 = gm_l4;
                                gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                                gm_f_kind_jcnt4hm((void *)&gm_l13, t32, GM_CONV(gm_csguankko4lmhd, t33));
                                uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)19ULL));
                                if (!t35) {
                                    goto gm_lb7;
                                }
                                uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 8));
                                gm_l9 = t36;
                                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                uint64_t t39 = gm_l7;
                                if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_srcrorgjlg51brd, 336, 12);
                                {
                                    {
                                        uint8_t t40 = (uint8_t)(GM_LD(void *, (((uint8_t *)t37) + (uintptr_t)t39 * 8)) != 0);
                                        if (t40) {
                                            goto gm_lb9;
                                        }
                                        gm_l14 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l14 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 336, 12);
                                }
gm_lb8:;
                                uint8_t t41 = gm_l14;
                                if (t41) {
                                    goto gm_lb3;
                                }
                                uint8_t t42 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l8) + 32)) != 0);
                                if (t42) {
                                    void * t43 = GM_LD(void *, (((uint8_t *)&F.l8) + 32));
                                    gm_l10 = t43;
                                } else {
                                    goto gm_lb3;
                                }
                                {
                                    {
                                        void * t44 = gm_l10;
                                        uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t44) + 8) + 0));
                                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)10ULL));
                                        if (!t46) {
                                            goto gm_lb12;
                                        }
                                        gm_b16_8 t47 = GM_LD(gm_b16_8, ((((uint8_t *)t44) + 8) + 8));
                                        gm_l11 = t47;
                                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                        uint8_t t49 = ((t48 == ((uint64_t)0ULL)));
                                        if (!t49) {
                                            goto gm_lb12;
                                        }
                                        void * t50 = gm_l3;
                                        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)t50));
                                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                                        uint32_t t53 = gm_l9;
                                        gm_tkn42u7na3t81 t54 = gm_f_bound_to_5c11t0h(t52, t53);
                                        gm_l16 = t54;
                                        {
                                            {
                                                uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                                if (t55) {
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
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 338, 59);
                                        }
gm_lb13:;
                                        uint8_t t56 = gm_l15;
                                        if (!t56) {
                                            goto gm_lb12;
                                        }
                                        void * t57 = gm_l3;
                                        uint32_t t58 = gm_l9;
                                        void * t59 = gm_l4;
                                        gm_t88rcucg1b7uk t60 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t59);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tplpbqf3duvn3 t61;
                                        GM_ST(uint32_t, ((uint8_t *)&t61 + 0), t58);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t61 + 4), t60);
                                        gm_tftb1odc739t5 t62 = gm_f_push_h69n5fi(t57, GM_CONV(gm_cs7e9ppsd384bj, t61));
                                        gm_l17 = t62;
                                        uint8_t t63 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                        if (!t63) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 1, gm_srcrorgjlg51brd, 338, 101);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 334, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t64 = gm_l6;
            uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
            uint64_t t67 = r65;
            gm_l6 = t67;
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
__attribute__((aligned(4))) uint8_t gm_f_check_generic_constraint_6138rrh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_check_generic_constraint_6138rrh F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* targs */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    uint32_t gm_l8; /* pid */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_t88rcucg1b7uk gm_l10; /* part */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l13; /* c */
    GM_STACK_CHECK(&F, 757u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tn68el8d14vku gm_l14;
    gm_tkn42u7na3t81 gm_l15;
    gm_tabb710d9mq2e gm_l16;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    void * t16 = (void *)(((uint8_t *)t15) + 8);
    gm_l4 = t16;
    void * t17 = gm_l1;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 80));
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
    gm_l5 = t19;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l6;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                uint64_t t23 = gm_l6;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t26 = gm_l6;
                uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                gm_tn68el8d14vku t28;
                GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t23);
                GM_ST(uint32_t, ((uint8_t *)&t28 + 8), t27);
                gm_l14 = t28;
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l7 = t29;
                        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l14) + 8));
                        gm_l8 = t30;
                        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t33 = gm_l7;
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcrorgjlg51brd, 442, 14);
                        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t31) + (uintptr_t)t33 * 4));
                        gm_l9 = t34;
                        void * t35 = gm_l4;
                        gm_t88rcucg1b7uk t36 = gm_l9;
                        uint8_t t37 = gm_f_is_error_8k27gd1(t35, GM_CONV(gm_csguankko4lmhd, t36));
                        if (t37) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        {
                            {
                                void * t38 = gm_l0;
                                void * t39 = GM_LD(void *, ((uint8_t *)t38));
                                gm_t88rcucg1b7uk t40 = gm_l9;
                                gm_tkn42u7na3t81 t41 = gm_f_second_class_part_k6i54mk(t39, GM_CONV(gm_csguankko4lmhd, t40));
                                gm_l15 = t41;
                                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l15));
                                gm_l10 = t43;
                                void * t44 = gm_l0;
                                gm_tl874t2atnlh3 t45 = gm_l3;
                                void * t46 = gm_l0;
                                void * t47 = GM_LD(void *, ((uint8_t *)t46));
                                gm_t88rcucg1b7uk t48 = gm_l9;
                                gm_t88rcucg1b7uk t49 = gm_l10;
                                gm_b16_8 t50 = gm_f_not_first_class_dve75oi((void *)NULL, cx, NULL, t47, t48, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t51 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t44, t45, t50);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t52 = gm_l0;
                        void * t53 = GM_LD(void *, ((uint8_t *)t52));
                        uint32_t t54 = gm_l8;
                        gm_b16_8 t55 = gm_f_param_constraints_2k5fnnl(t53, t54);
                        gm_l11 = t55;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t56 = gm_l12;
                                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t58 = (t56 < t57);
                                if (!t58) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t61 = gm_l12;
                                    {
                                        {
                                            gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t59) + (uintptr_t)t61 * 1));
                                            gm_l13 = t62;
                                            void * t63 = gm_l0;
                                            void * t64 = GM_LD(void *, ((uint8_t *)t63));
                                            gm_t88rcucg1b7uk t65 = gm_l9;
                                            gm_t9qkh0rsooc8d t66 = gm_l13;
                                            uint8_t t67 = gm_f_satisfies_p0n2er8((void *)NULL, cx, NULL, t64, t65, t66);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t68 = (uint8_t)!t67;
                                            if (t68) {
                                                void * t69 = gm_l0;
                                                gm_tl874t2atnlh3 t70 = gm_l3;
                                                void * t71 = gm_l0;
                                                gm_t88rcucg1b7uk t72 = gm_l9;
                                                gm_b16_8 t73 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t71, t72);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t9qkh0rsooc8d t74 = gm_l13;
                                                gm_b16_8 t75 = gm_f_constraint_name_ombut3o(t74);
                                                void * t76 = gm_l4;
                                                uint32_t t77 = gm_l8;
                                                gm_b16_8 t78 = gm_f_param_name_rbnop5l(t76, t77);
                                                gm_tfeab279c16rr t79;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t73);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 16), t75);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t79 + 32), t78);
                                                gm_f_format_d2d7bae((void *)&gm_l16, (void *)NULL, cx, NULL, &t79);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t80 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                                if (!t80) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 8, gm_srcrorgjlg51brd, 447, 32);
                                                gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                                                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                                                gm_b0_1 t83 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t69, t70, t82);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 445, 9);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t84 = gm_l12;
                                uint64_t r85; bool o86 = __builtin_add_overflow(t84, ((uint64_t)1ULL), &r85);
                                uint64_t t87 = r85;
                                gm_l12 = t87;
                            }
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 441, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l6;
            uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
            uint64_t t91 = r89;
            gm_l6 = t91;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_clearly_value_f7icrt5(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clearly_value_f7icrt5 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t08olq97rscn3 gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_trf21hcupcc4r gm_l6;
    uint8_t gm_l7;
    void * t16 = gm_l1;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)6ULL));
            if (!t18) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t16) + 8) + 8), 32);
            {
                {
                    {
                        void * t19 = gm_l0;
                        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                        gm_f_lookup_local_6f38t7p((void *)&gm_l6, t19, t20);
                    }
                    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l6))[112] != 0);
                    if (!t21) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l6), 112);
                    }
                    {
                        {
                            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)5ULL));
                            if (!t23) {
                                goto gm_lb6;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l7 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 707, 54);
                    }
gm_lb5:;
                    uint8_t t24 = gm_l7;
                    gm_l5 = t24;
                    goto gm_lb3;
                }
gm_lb4:;
                gm_l5 = ((uint8_t)0);
            }
gm_lb3:;
            uint8_t t25 = gm_l5;
            gm_l4 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
                    if (!t27) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)2ULL));
                    if (!t31) {
                        goto gm_lb12;
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                {
                    uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)3ULL));
                    if (!t33) {
                        goto gm_lb13;
                    }
                    goto gm_lb9;
                }
gm_lb13:;
                goto gm_lb8;
            }
gm_lb9:;
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 706, 63);
    }
gm_lb1:;
    uint8_t t34 = gm_l4;
    F.ret = t34;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_coerce_generic_args_9ald24q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_coerce_generic_args_9ald24q F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* values */
    gm_b16_8 gm_l3; /* map */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_t88rcucg1b7uk gm_l11; /* pty */
    void * gm_l12; /* v */
    void * gm_l13; /* d */
    GM_STACK_CHECK(&F, 887u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tgsvmddj3e85e gm_l14;
    gm_tftb1odc739t5 gm_l15;
    uint8_t gm_l16;
    gm_tftb1odc739t5 gm_l17;
    gm_tftb1odc739t5 gm_l18;
    gm_tabb710d9mq2e gm_l19;
    gm_tftb1odc739t5 gm_l20;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_vp1djv1_2((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_5dhgg4i((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t15;
    }
    void * t16 = gm_l1;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 40));
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_l7 = t18;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l8;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t22 = gm_l8;
                    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t25 = gm_l8;
                    gm_t5v0c8ia6a5mo t26 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t23) + (uintptr_t)t25 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t22);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l14 + 8), t26);
                }
                {
                    {
                        uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l9 = t27;
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l14) + 8), 56);
                        void * t28 = (void *)((uint8_t *)&F.l6);
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                        gm_tftb1odc739t5 t30 = gm_f_push_ucgmlo2(t28, t29);
                        gm_l15 = t30;
                        uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                        if (!t31) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srcrorgjlg51brd, 462, 9);
                        {
                            {
                                uint8_t t32 = (uint8_t)(((((uint8_t *)&F.l10) + 40))[4] != 0);
                                if (t32) {
                                    goto gm_lb7;
                                }
                                gm_l16 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l16 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 463, 12);
                        }
gm_lb6:;
                        uint8_t t33 = gm_l16;
                        if (t33) {
                            goto gm_lb3;
                        }
                        void * t34 = gm_l0;
                        void * t35 = GM_LD(void *, ((uint8_t *)t34));
                        gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                        gm_b16_8 t37 = gm_l3;
                        gm_t88rcucg1b7uk t38 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t35, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = t38;
                        {
                            {
                                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                uint64_t t41 = gm_l9;
                                if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcrorgjlg51brd, 465, 17);
                                uint8_t t42 = (uint8_t)(GM_LD(void *, (((uint8_t *)t39) + (uintptr_t)t41 * 8)) != 0);
                                if (!t42) {
                                    goto gm_lb10;
                                }
                                void * t43 = GM_LD(void *, (((uint8_t *)t39) + (uintptr_t)t41 * 8));
                                gm_l12 = t43;
                                void * t44 = (void *)((uint8_t *)&F.l5);
                                void * t45 = gm_l0;
                                void * t46 = gm_l12;
                                gm_t88rcucg1b7uk t47 = gm_l11;
                                void * t48 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t45, t46, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tftb1odc739t5 t49 = gm_f_push_d943vgp_2(t44, &(*(gm_th7vjdre624ls *)((uint8_t *)t48)));
                                gm_l17 = t49;
                                uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                if (!t50) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 1, gm_srcrorgjlg51brd, 466, 13);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                {
                                    uint8_t t51 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l10) + 32)) != 0);
                                    if (!t51) {
                                        goto gm_lb12;
                                    }
                                    void * t52 = GM_LD(void *, (((uint8_t *)&F.l10) + 32));
                                    gm_l13 = t52;
                                    void * t53 = (void *)((uint8_t *)&F.l5);
                                    void * t54 = gm_l0;
                                    void * t55 = (void *)((uint8_t *)&F.l10);
                                    void * t56 = gm_l1;
                                    uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 32));
                                    void * t58 = gm_l13;
                                    gm_t88rcucg1b7uk t59 = gm_l11;
                                    gm_tl874t2atnlh3 t60 = gm_l4;
                                    void * t61 = gm_f_param_default_h93ci1m((void *)NULL, cx, NULL, t54, t55, t57, t58, t59, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tftb1odc739t5 t62 = gm_f_push_d943vgp_2(t53, &(*(gm_th7vjdre624ls *)((uint8_t *)t61)));
                                    gm_l18 = t62;
                                    uint8_t t63 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                                    if (!t63) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l18) + 1, gm_srcrorgjlg51brd, 468, 13);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    void * t64 = gm_l0;
                                    gm_tl874t2atnlh3 t65 = gm_l4;
                                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                    gm_tnpifv20irnph t67;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t66);
                                    gm_f_format_qk20moi((void *)&gm_l19, (void *)NULL, cx, NULL, t67);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                    if (!t68) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l19) + 8, gm_srcrorgjlg51brd, 470, 28);
                                    gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
                                    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                                    gm_b0_1 t71 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t64, t65, t70);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t72 = (void *)((uint8_t *)&F.l5);
                                    void * t73 = gm_l0;
                                    void * t74 = GM_LD(void *, ((uint8_t *)t73));
                                    gm_tl874t2atnlh3 t75 = gm_l4;
                                    void * t76 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t74, t75);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tftb1odc739t5 t77 = gm_f_push_d943vgp_2(t72, &(*(gm_th7vjdre624ls *)((uint8_t *)t76)));
                                    gm_l20 = t77;
                                }
                                uint8_t t78 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                                if (!t78) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 1, gm_srcrorgjlg51brd, 471, 13);
                            }
gm_lb11:;
                        }
gm_lb9:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 461, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t79 = gm_l8;
            uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
            uint64_t t82 = r80;
            gm_l8 = t82;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t83 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
        gm_trqfvmjtt4sij t84 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l6));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_td7pkamr64l0c *)gm_out) + 0), t83);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_td7pkamr64l0c *)gm_out) + 40), t84);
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_comptime_arg_vtq6sop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2) {
    struct gm_fr_comptime_arg_vtq6sop F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* e */
    gm_t08olq97rscn3 gm_l3; /* id */
    GM_STACK_CHECK(&F, 408u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trf21hcupcc4r gm_l5;
    uint8_t gm_l6;
    gm_tabb710d9mq2e gm_l7;
    {
        {
            void * t11 = gm_l2;
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)6ULL));
            if (!t13) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t11) + 8) + 8), 32);
            {
                {
                    {
                        void * t14 = gm_l0;
                        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_f_lookup_local_6f38t7p((void *)&gm_l5, t14, t15);
                    }
                    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l5))[112] != 0);
                    if (!t16) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l5), 112);
                    }
                    {
                        {
                            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)3ULL));
                            if (!t18) {
                                goto gm_lb6;
                            }
                            gm_l6 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
                            if (!t20) {
                                goto gm_lb7;
                            }
                            gm_l6 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
                            if (!t22) {
                                goto gm_lb8;
                            }
                            gm_l6 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb8:;
                        {
                            gm_l6 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 534, 46);
                    }
gm_lb5:;
                    uint8_t t23 = gm_l6;
                    if (!t23) {
                        goto gm_lb4;
                    }
                    {
                        void * t24 = gm_l0;
                        void * t25 = gm_l2;
                        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
                        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                        gm_tnpifv20irnph t28;
                        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
                        gm_f_format_8tl219j((void *)&gm_l7, (void *)NULL, cx, NULL, t28);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                        if (!t29) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l7) + 8, gm_srcrorgjlg51brd, 535, 30);
                        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                        gm_b0_1 t32 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t24, t26, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_tkn42u7na3t81 t33;
                    memset(&t33, 0, sizeof t33);
                    F.ret = t33;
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
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, ((uint8_t *)t34));
    void * t36 = gm_l0;
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t36) + 8));
    gm_t88rcucg1b7uk t38 = gm_l1;
    void * t39 = gm_l2;
    gm_tkn42u7na3t81 t40 = gm_f_comptime_value_l5orc93((void *)NULL, cx, NULL, t35, t37, t38, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t40;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_denotes_type_jgfet92(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_denotes_type_jgfet92 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    void * gm_l2; /* inner */
    gm_t08olq97rscn3 gm_l3; /* id */
    GM_STACK_CHECK(&F, 445u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    gm_trf21hcupcc4r gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_tkn42u7na3t81 gm_l9;
    uint8_t gm_l10;
    gm_tkn42u7na3t81 gm_l11;
    uint8_t gm_l12;
    gm_tkn42u7na3t81 gm_l13;
    void * t23 = gm_l1;
    {
        {
            uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)9ULL));
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = GM_LD(void *, ((((uint8_t *)t23) + 8) + 8));
            gm_l2 = t26;
            void * t27 = gm_l0;
            void * t28 = gm_l2;
            uint8_t t29 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t29;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)6ULL));
            if (!t31) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t23) + 8) + 8), 32);
            }
            {
                void * t32 = gm_l0;
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_f_lookup_local_6f38t7p((void *)&gm_l6, t32, t33);
            }
            {
                {
                    uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l6))[112] != 0);
                    if (t34) {
                        goto gm_lb5;
                    }
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 717, 16);
            }
gm_lb4:;
            uint8_t t35 = gm_l5;
            if (t35) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, ((uint8_t *)t36));
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_tkn42u7na3t81 t39 = gm_f_type_param_3av4r8i(t37, t38);
            gm_l9 = t39;
            {
                {
                    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                    if (t40) {
                        goto gm_lb8;
                    }
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 718, 20);
            }
gm_lb7:;
            uint8_t t41 = gm_l8;
            if (t41) {
                gm_l7 = ((uint8_t)1);
            } else {
                void * t42 = gm_l0;
                void * t43 = gm_l1;
                gm_tkn42u7na3t81 t44 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t42, t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t44;
                {
                    {
                        uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l11))[4] != 0);
                        if (t45) {
                            goto gm_lb11;
                        }
                        gm_l10 = ((uint8_t)0);
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        gm_l10 = ((uint8_t)1);
                        goto gm_lb10;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 718, 60);
                }
gm_lb10:;
                uint8_t t46 = gm_l10;
                gm_l7 = t46;
            }
            uint8_t t47 = gm_l7;
            F.ret = t47;
            goto gm_fret;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)20ULL));
                    if (!t49) {
                        goto gm_lb15;
                    }
                    goto gm_lb14;
                }
gm_lb15:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)23ULL));
                    if (!t51) {
                        goto gm_lb16;
                    }
                    goto gm_lb14;
                }
gm_lb16:;
                goto gm_lb13;
            }
gm_lb14:;
            void * t52 = gm_l0;
            void * t53 = gm_l1;
            gm_tkn42u7na3t81 t54 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t54;
            {
                {
                    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
                    if (t55) {
                        goto gm_lb18;
                    }
                    gm_l12 = ((uint8_t)0);
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    gm_l12 = ((uint8_t)1);
                    goto gm_lb17;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 720, 39);
            }
gm_lb17:;
            uint8_t t56 = gm_l12;
            F.ret = t56;
            goto gm_fret;
        }
gm_lb13:;
        {
            uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)50ULL));
            if (!t58) {
                goto gm_lb20;
            }
            memmove(((uint8_t *)&F.l4), ((((uint8_t *)t23) + 8) + 8), 56);
            gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_b16_8 t60;
            GM_ST(void *, (uint8_t *)&t60, (void *)(gm_slbgk65sat4bm));
            GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
            uint8_t t61 = (gm_eq0iqiubfm7e(((uint8_t *)&t59), ((uint8_t *)&t60)));
            F.ret = t61;
            goto gm_fret;
        }
gm_lb20:;
        {
            void * t62 = gm_l0;
            void * t63 = GM_LD(void *, ((uint8_t *)t62));
            void * t64 = gm_l0;
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t64) + 8));
            void * t66 = gm_l1;
            uint8_t t67 = gm_f_looks_like_type_ho5qv1k((void *)NULL, cx, NULL, t63, t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t67;
            goto gm_fret;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 714, 5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_effect_args_name_jgklot1(void * a0, void * a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_effect_args_name_jgklot1 F;
    void * gm_l1; /* e */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* t */
    GM_STACK_CHECK(&F, 175u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    void * t9 = gm_l1;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint8_t t11 = ((t10 == ((uint32_t)0ULL)));
    if (t11) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    F.l3 = ((uint8_t)0);
    void * t12 = gm_l1;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
    gm_l4 = t13;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l5;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t20 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t18) + (uintptr_t)t20 * 40), 40);
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 8));
                                gm_l7 = t23;
                                void * t24 = F.l0;
                                gm_t88rcucg1b7uk t25 = gm_l7;
                                gm_closure t26 = ((gm_closure){(void *)gm_f_fn_tqlm0ij, (void *)&F.h, cx});
                                gm_f_walk_v858co7(t24, GM_CONV(gm_csguankko4lmhd, t25), t26);
                                if (gm_unw.kind) {
                                    goto gm_ll14;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 626, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l5;
            uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
            uint64_t t30 = r28;
            gm_l5 = t30;
        }
    }
    goto gm_ls31;
gm_ll14:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls31:;
gm_lb1:;
    uint8_t t32 = F.l3;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_6gbbefs(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_6gbbefs F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    uint32_t gm_l1; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l2;
    {
        {
            void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l0));
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = (void *)(((uint8_t *)t5) + 8);
            gm_t88rcucg1b7uk t7 = gm_l0;
            gm_f_kind_jcnt4hm((void *)&gm_l2, t6, GM_CONV(gm_csguankko4lmhd, t7));
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)19ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l1 = t10;
            uint32_t t11 = gm_l1;
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l59));
            uint8_t t13 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t12) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t12))) + i * 4, ((uint8_t *)&t11))) { t13 = 1; break; }
            uint8_t t14 = (uint8_t)(!t13);
            if (!t14) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l83), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_fn_89in8j9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern __attribute__((aligned(4))) uint8_t gm_f_fn_l5strpr(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_n9aglj7(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_n9aglj7 F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    uint32_t gm_l1; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 175u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l2;
    uint8_t gm_l3;
    gm_tkn42u7na3t81 gm_l4;
    {
        {
            void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l0));
            void * t8 = GM_LD(void *, ((uint8_t *)t7));
            void * t9 = (void *)(((uint8_t *)t8) + 8);
            gm_t88rcucg1b7uk t10 = gm_l0;
            gm_f_kind_jcnt4hm((void *)&gm_l2, t9, GM_CONV(gm_csguankko4lmhd, t10));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)19ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l1 = t13;
            uint32_t t14 = gm_l1;
            gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l5) + 80));
            uint8_t t16 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t15) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t15))) + i * 4, ((uint8_t *)&t14))) { t16 = 1; break; }
            uint8_t t17 = (uint8_t)(t16);
            if (!t17) {
                goto gm_lb2;
            }
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l30));
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            uint32_t t20 = gm_l1;
            gm_tkn42u7na3t81 t21 = gm_f_bound_to_5c11t0h(t19, t20);
            gm_l4 = t21;
            {
                {
                    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
                    if (t22) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 182, 72);
            }
gm_lb3:;
            uint8_t t23 = gm_l3;
            if (!t23) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_generic_call_packed_h7ssi9n *)((&F.h)->up))->l73), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_qtpj77g(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_qtpj77g F;
    gm_t88rcucg1b7uk gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* l */
    gm_t88rcucg1b7uk gm_l2; /* r */
    uint32_t gm_l3; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 427u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l4;
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l0));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l0;
    gm_f_kind_jcnt4hm((void *)&gm_l4, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)22ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l4) + 8) + 4));
            gm_l1 = t11;
            gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l4) + 8) + 8));
            gm_l2 = t12;
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l0));
                void * t14 = (void *)(((uint8_t *)t13) + 8);
                gm_t88rcucg1b7uk t15 = gm_l1;
                gm_t53at80pfdus3 t16;
                gm_f_kind_jcnt4hm((void *)&t16, t14, GM_CONV(gm_csguankko4lmhd, t15));
                uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l3));
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&t16) + 0));
                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)19ULL));
                if (t19) {
                    uint32_t t20 = GM_LD(uint32_t, (((uint8_t *)&t16) + 8));
                    t19 = (uint8_t)(t20 == t17);
                }
                uint8_t t21 = (uint8_t)(t19);
                gm_t53at80pfdus3 t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)19ULL));
                GM_ST(uint32_t, ((uint8_t *)&t22 + 8), t17);
                if (t21) {
                    uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12));
                    uint32_t r24; bool o25 = __builtin_add_overflow(t23, ((uint32_t)1ULL), &r24);
                    if (o25) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 609, 55);
                    uint32_t t26 = r24;
                    GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12), t26);
                }
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l0));
                void * t28 = (void *)(((uint8_t *)t27) + 8);
                gm_t88rcucg1b7uk t29 = gm_l2;
                gm_t53at80pfdus3 t30;
                gm_f_kind_jcnt4hm((void *)&t30, t28, GM_CONV(gm_csguankko4lmhd, t29));
                uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l3));
                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t30) + 0));
                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)19ULL));
                if (t33) {
                    uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&t30) + 8));
                    t33 = (uint8_t)(t34 == t31);
                }
                uint8_t t35 = (uint8_t)(t33);
                gm_t53at80pfdus3 t36;
                memset(&t36, 0, sizeof t36);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)19ULL));
                GM_ST(uint32_t, ((uint8_t *)&t36 + 8), t31);
                if (t35) {
                    uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12));
                    uint32_t r38; bool o39 = __builtin_add_overflow(t37, ((uint32_t)1ULL), &r38);
                    if (o39) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 610, 55);
                    uint32_t t40 = r38;
                    GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l12), t40);
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)19ULL));
            if (!t42) {
                goto gm_lb3;
            }
            uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l3 = t43;
            uint32_t t44 = gm_l3;
            uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l3));
            uint8_t t46 = ((t44 == t45));
            if (t46) {
                uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l11));
                uint32_t r48; bool o49 = __builtin_add_overflow(t47, ((uint32_t)1ULL), &r48);
                if (o49) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 612, 44);
                uint32_t t50 = r48;
                GM_ST(uint32_t, ((uint8_t *)&((struct gm_fr_inferable_param_f80lrdi *)((&F.h)->up))->l11), t50);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 607, 13);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_tqlm0ij(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_uualn6s(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_fn_uualn6s F;
    gm_t88rcucg1b7uk gm_l0; /* x */
    uint32_t gm_l1; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 191u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t53at80pfdus3 gm_l2;
    uint8_t gm_l3;
    gm_tkn42u7na3t81 gm_l4;
    {
        {
            void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l0));
            void * t8 = GM_LD(void *, ((uint8_t *)t7));
            void * t9 = (void *)(((uint8_t *)t8) + 8);
            gm_t88rcucg1b7uk t10 = gm_l0;
            gm_f_kind_jcnt4hm((void *)&gm_l2, t9, GM_CONV(gm_csguankko4lmhd, t10));
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)19ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
            gm_l1 = t13;
            uint32_t t14 = gm_l1;
            void * t15 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l1));
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t15) + 80));
            uint8_t t17 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t16) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t16))) + i * 4, ((uint8_t *)&t14))) { t17 = 1; break; }
            uint8_t t18 = (uint8_t)(t17);
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l2));
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t19));
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
            uint32_t t22 = gm_l1;
            gm_tkn42u7na3t81 t23 = gm_f_bound_to_5c11t0h(t21, t22);
            gm_l4 = t23;
            {
                {
                    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
                    if (t24) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 317, 76);
            }
gm_lb3:;
            uint8_t t25 = gm_l3;
            if (!t25) {
                goto gm_lb2;
            }
            GM_ST(uint8_t, ((uint8_t *)&((struct gm_fr_bind_literal_fallbacks_r2021qp *)((&F.h)->up))->l11), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_generic_call_2tlofdi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_generic_call_2tlofdi F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* receiver */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l6; /* written */
    uint8_t gm_l7; /* rest */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_tf5srh4mp4b3i gm_l11; /* recv */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    gm_t08olq97rscn3 gm_l20; /* n */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    gm_b16_8 gm_l27; /* a */
    gm_tl874t2atnlh3 gm_l28; /* sp */
    gm_b16_8 gm_l29; /* msg */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    void * gm_l34; /* r */
    void * gm_l35; /* x */
    gm_b16_8 gm_l36; /* spread */
    void * gm_l37; /* call */
    GM_STACK_CHECK(&F, 2038u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l38;
    gm_tgsvmddj3e85e gm_l39;
    uint8_t gm_l40;
    gm_tftb1odc739t5 gm_l41;
    gm_tgsvmddj3e85e gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    gm_tftb1odc739t5 gm_l46;
    gm_tck5nas0nf5v8 gm_l47;
    uint8_t gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        void * t47 = GM_LD(void *, (((uint8_t *)t46) + 344));
        uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 344) + 8));
        uint32_t t49 = gm_l1;
        if ((uintptr_t)t49 >= (uintptr_t)(t48)) gm_trap_index((uintptr_t)t49, t48, gm_srcrorgjlg51brd, 27, 12);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t47) + (uintptr_t)t49 * 136), 136);
        gm_b16_8 t50 = gm_l3;
        gm_l6 = t50;
        gm_l7 = ((uint8_t)0);
        gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
        gm_l8 = t51;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t52 = gm_l9;
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t54 = (t52 < t53);
                if (!t54) {
                    goto gm_lb1;
                }
                {
                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t57 = gm_l9;
                    {
                        {
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t55) + (uintptr_t)t57 * 56), 56);
                            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 48));
                            if (t58) {
                                gm_l7 = ((uint8_t)1);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 31, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t59 = gm_l9;
                uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                uint64_t t62 = r60;
                gm_l9 = t62;
            }
        }
gm_lb1:;
        uint8_t t63 = gm_l7;
        if (t63) {
            gm_tf5srh4mp4b3i t64;
            memset(&t64, 0, sizeof t64);
            gm_l11 = t64;
            {
                {
                    uint8_t t65 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                    if (t65) {
                        goto gm_lb7;
                    }
                    gm_l38 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l38 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 36, 12);
            }
gm_lb6:;
            uint8_t t66 = gm_l38;
            if (t66) {
                gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                gm_l12 = t68;
                gm_l13 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t69 = gm_l13;
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint8_t t71 = (t69 < t70);
                        if (!t71) {
                            goto gm_lb9;
                        }
                        {
                            {
                                uint64_t t72 = gm_l13;
                                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t75 = gm_l13;
                                gm_t5v0c8ia6a5mo t76 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t73) + (uintptr_t)t75 * 56));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l39 + 0), t72);
                                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l39 + 8), t76);
                            }
                            {
                                {
                                    uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l39));
                                    gm_l14 = t77;
                                    memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l39) + 8), 56);
                                    {
                                        {
                                            uint8_t t78 = (uint8_t)(((((uint8_t *)&F.l15) + 40))[4] != 0);
                                            if (t78) {
                                                goto gm_lb15;
                                            }
                                            gm_l40 = ((uint8_t)1);
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        {
                                            gm_l40 = ((uint8_t)0);
                                            goto gm_lb14;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 38, 20);
                                    }
gm_lb14:;
                                    uint8_t t79 = gm_l40;
                                    if (t79) {
                                        uint64_t t80 = gm_l14;
                                        gm_tf5srh4mp4b3i t81;
                                        GM_ST(uint8_t, (uint8_t *)&t81 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t81 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t81 + 12, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t81), t80);
                                        ((uint8_t *)&t81)[8] = 1;
                                        gm_l11 = t81;
                                        goto gm_lb9;
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 37, 13);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t82 = gm_l13;
                        uint64_t r83; bool o84 = __builtin_add_overflow(t82, ((uint64_t)1ULL), &r83);
                        uint64_t t85 = r83;
                        gm_l13 = t85;
                    }
                }
gm_lb9:;
            }
            {
                gm_trqfvmjtt4sij t86;
                gm_f_list_epvducg((void *)&t86, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l16 = t86;
            }
            gm_b16_8 t87 = gm_l3;
            gm_l17 = t87;
            gm_l18 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t88 = gm_l18;
                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint8_t t90 = (t88 < t89);
                    if (!t90) {
                        goto gm_lb17;
                    }
                    {
                        void * t91 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t93 = gm_l18;
                        {
                            {
                                memmove(((uint8_t *)&F.l19), (((uint8_t *)t91) + (uintptr_t)t93 * 144), 144);
                                {
                                    {
                                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&F.l19) + 0));
                                        uint8_t t95 = (uint8_t)(t94 == ((uint8_t)1ULL));
                                        if (!t95) {
                                            goto gm_lb23;
                                        }
                                        memmove(((uint8_t *)&gm_l20), (((uint8_t *)&F.l19) + 8), 32);
                                        void * t96 = (void *)((uint8_t *)&F.l16);
                                        gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                        gm_tftb1odc739t5 t98 = gm_f_push_3ef746b(t96, t97);
                                        gm_l41 = t98;
                                        uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                                        if (!t99) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l41) + 1, gm_srcrorgjlg51brd, 46, 41);
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                }
gm_lb22:;
                                goto gm_lb20;
                            }
gm_lb21:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 45, 9);
                        }
gm_lb20:;
                    }
gm_lb19:;
                    uint64_t t100 = gm_l18;
                    uint64_t r101; bool o102 = __builtin_add_overflow(t100, ((uint64_t)1ULL), &r101);
                    uint64_t t103 = r101;
                    gm_l18 = t103;
                }
            }
gm_lb17:;
            {
                gm_trqfvmjtt4sij t104;
                gm_f_list_s83jn2q((void *)&t104, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t104;
            }
            gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&t105));
            gm_l22 = t106;
            gm_l23 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t107 = gm_l23;
                    uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t109 = (t107 < t108);
                    if (!t109) {
                        goto gm_lb24;
                    }
                    {
                        {
                            uint64_t t110 = gm_l23;
                            void * t111 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t113 = gm_l23;
                            gm_t5v0c8ia6a5mo t114 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t111) + (uintptr_t)t113 * 56));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l42 + 0), t110);
                            GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l42 + 8), t114);
                        }
                        {
                            {
                                uint64_t t115 = GM_LD(uint64_t, ((uint8_t *)&gm_l42));
                                gm_l24 = t115;
                                memmove(((uint8_t *)&F.l25), (((uint8_t *)&gm_l42) + 8), 56);
                                void * t116 = (void *)((uint8_t *)&F.l21);
                                gm_tf5srh4mp4b3i t117 = gm_l11;
                                uint64_t t118 = gm_l24;
                                gm_tf5srh4mp4b3i t119;
                                GM_ST(uint8_t, (uint8_t *)&t119 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t119 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t119 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t119), t118);
                                ((uint8_t *)&t119)[8] = 1;
                                uint8_t t120 = (!gm_eq7mri15hk78(((uint8_t *)&t117), ((uint8_t *)&t119)));
                                if (t120) {
                                    void * t121 = gm_l0;
                                    void * t122 = GM_LD(void *, ((uint8_t *)t121));
                                    void * t123 = (void *)((uint8_t *)&F.l5);
                                    uint64_t t124 = gm_l24;
                                    uint8_t t125 = gm_f_inferable_param_f80lrdi(t122, t123, t124);
                                    uint8_t t126 = (uint8_t)!t125;
                                    gm_l45 = t126;
                                } else {
                                    gm_l45 = ((uint8_t)0);
                                }
                                uint8_t t127 = gm_l45;
                                if (t127) {
                                    void * t128 = (void *)((uint8_t *)&F.l25);
                                    uint8_t t129 = gm_f_is_site_8sr7vam(t128);
                                    uint8_t t130 = (uint8_t)!t129;
                                    gm_l44 = t130;
                                } else {
                                    gm_l44 = ((uint8_t)0);
                                }
                                uint8_t t131 = gm_l44;
                                if (t131) {
                                    gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                    gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                    uint8_t t134 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t133) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t133))) + i * 16, ((uint8_t *)&t132))) { t134 = 1; break; }
                                    uint8_t t135 = (uint8_t)(!t134);
                                    gm_l43 = t135;
                                } else {
                                    gm_l43 = ((uint8_t)0);
                                }
                                uint8_t t136 = gm_l43;
                                gm_tftb1odc739t5 t137 = gm_f_push_vd1290p(t116, t136);
                                gm_l46 = t137;
                                uint8_t t138 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                                if (!t138) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l46) + 1, gm_srcrorgjlg51brd, 49, 45);
                                goto gm_lb27;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 49, 9);
                        }
gm_lb27:;
                    }
gm_lb26:;
                    uint64_t t139 = gm_l23;
                    uint64_t r140; bool o141 = __builtin_add_overflow(t139, ((uint64_t)1ULL), &r140);
                    uint64_t t142 = r140;
                    gm_l23 = t142;
                }
            }
gm_lb24:;
            {
                {
                    {
                        gm_b16_8 t143 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                        gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
                        gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                        gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                        gm_b16_8 t147 = gm_l3;
                        gm_tl874t2atnlh3 t148 = gm_l4;
                        gm_f_pack_rest_args_cknfrfl((void *)&gm_l47, (void *)NULL, cx, NULL, t144, t146, t147, t148);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t149 = (uint8_t)((((uint8_t *)&gm_l47))[40] != 0);
                    if (!t149) {
                        goto gm_lb30;
                    }
                    {
                        memmove(((uint8_t *)&F.l26), ((uint8_t *)&gm_l47), 40);
                    }
                    {
                        {
                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l26) + 0));
                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)0ULL));
                            if (!t151) {
                                goto gm_lb32;
                            }
                            gm_b16_8 t152 = GM_LD(gm_b16_8, (((uint8_t *)&F.l26) + 8));
                            gm_l27 = t152;
                            gm_b16_8 t153 = gm_l27;
                            gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&t153));
                            gm_l6 = t154;
                            goto gm_lb31;
                        }
gm_lb32:;
                        {
                            uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&F.l26) + 0));
                            uint8_t t156 = (uint8_t)(t155 == ((uint8_t)1ULL));
                            if (!t156) {
                                goto gm_lb33;
                            }
                            gm_tl874t2atnlh3 t157 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 8));
                            gm_l28 = t157;
                            gm_b16_8 t158 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l26) + 8) + 16));
                            gm_l29 = t158;
                            void * t159 = gm_l0;
                            gm_tl874t2atnlh3 t160 = gm_l28;
                            gm_b16_8 t161 = gm_l29;
                            gm_b0_1 t162 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t159, t160, t161);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t163 = gm_l0;
                            void * t164 = GM_LD(void *, ((uint8_t *)t163));
                            gm_tl874t2atnlh3 t165 = gm_l4;
                            void * t166 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t164, t165);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t166;
                            goto gm_fret;
                        }
gm_lb33:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 51, 13);
                    }
gm_lb31:;
                    goto gm_lb29;
                }
gm_lb30:;
            }
gm_lb29:;
        }
    }
    {
        gm_b16_8 t167 = gm_l6;
        gm_l30 = t167;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t168 = gm_l31;
                uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                uint8_t t170 = (t168 < t169);
                if (!t170) {
                    goto gm_lb34;
                }
                {
                    void * t171 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint64_t t173 = gm_l31;
                    {
                        {
                            memmove(((uint8_t *)&F.l32), (((uint8_t *)t171) + (uintptr_t)t173 * 144), 144);
                            {
                                {
                                    uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&F.l32) + 0));
                                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)2ULL));
                                    if (!t175) {
                                        goto gm_lb40;
                                    }
                                    gm_l48 = ((uint8_t)1);
                                    goto gm_lb39;
                                }
gm_lb40:;
                                {
                                    gm_l48 = ((uint8_t)0);
                                    goto gm_lb39;
                                }
gm_lb41:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 61, 12);
                            }
gm_lb39:;
                            uint8_t t176 = gm_l48;
                            if (t176) {
                                {
                                    gm_trqfvmjtt4sij t177;
                                    gm_f_list_ir0h3tc_2((void *)&t177, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l33 = t177;
                                }
                                gm_l34 = ((void *)0);
                                {
                                    {
                                        uint8_t t178 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                                        if (!t178) {
                                            goto gm_lb43;
                                        }
                                        void * t179 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        gm_l35 = t179;
                                        void * t180 = gm_l0;
                                        void * t181 = gm_l35;
                                        void * t182 = (void *)((uint8_t *)&F.l33);
                                        void * t183 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t180, t181, t182);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l34 = t183;
                                        goto gm_lb42;
                                    }
gm_lb43:;
                                }
gm_lb42:;
                                {
                                    void * t184 = gm_l0;
                                    gm_b16_8 t185 = gm_l6;
                                    void * t186 = (void *)((uint8_t *)&F.l33);
                                    gm_f_spread_generic_args_8qtof2f((void *)&gm_l49, (void *)NULL, cx, NULL, t184, t185, t186);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t187 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                                if (t187) {
                                    gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                                    gm_l36 = t188;
                                } else {
                                    void * t189 = gm_l0;
                                    void * t190 = GM_LD(void *, ((uint8_t *)t189));
                                    gm_tl874t2atnlh3 t191 = gm_l4;
                                    void * t192 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t190, t191);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t192;
                                    goto gm_fret;
                                }
                                void * t193 = gm_l0;
                                uint32_t t194 = gm_l1;
                                void * t195 = gm_l34;
                                gm_b16_8 t196 = gm_l36;
                                gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&t196));
                                gm_tl874t2atnlh3 t198 = gm_l4;
                                void * t199 = gm_f_generic_call_packed_h7ssi9n((void *)NULL, cx, NULL, t193, t194, t195, t197, t198);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l37 = t199;
                                void * t200 = gm_l37;
                                gm_t88rcucg1b7uk t201 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t200));
                                gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
                                void * t203 = gm_l37;
                                gm_tl874t2atnlh3 t204 = gm_l4;
                                void * t205 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t201, t202, t203, t204);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t205;
                                goto gm_fret;
                            }
                            goto gm_lb37;
                        }
gm_lb38:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 60, 5);
                    }
gm_lb37:;
                }
gm_lb36:;
                uint64_t t206 = gm_l31;
                uint64_t r207; bool o208 = __builtin_add_overflow(t206, ((uint64_t)1ULL), &r207);
                uint64_t t209 = r207;
                gm_l31 = t209;
            }
        }
gm_lb34:;
    }
    {
        void * t210 = gm_l0;
        uint32_t t211 = gm_l1;
        void * t212 = gm_l2;
        gm_b16_8 t213 = gm_l6;
        gm_tl874t2atnlh3 t214 = gm_l4;
        void * t215 = gm_f_generic_call_packed_h7ssi9n((void *)NULL, cx, NULL, t210, t211, t212, t213, t214);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t215;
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
__attribute__((aligned(4))) void * gm_f_generic_call_packed_h7ssi9n(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_generic_call_packed_h7ssi9n F;
    uint32_t gm_l1; /* f */
    void * gm_l2; /* receiver */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l6; /* tys */
    gm_tf5srh4mp4b3i gm_l7; /* recv_index */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t08olq97rscn3 gm_l17; /* n */
    uint8_t gm_l19; /* inst_only */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* i */
    uint8_t gm_l25; /* explicit */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    uint64_t gm_l28; /* i */
    uint8_t gm_l32; /* conflict */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* k */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    gm_t08olq97rscn3 gm_l44; /* nm */
    uint64_t gm_l46; /* i */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* k */
    void * gm_l55; /* src */
    uint32_t gm_l56; /* g */
    uint64_t gm_l57; /* i */
    void * gm_l58; /* r */
    gm_b16_8 gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l62; /* b */
    uint64_t gm_l63; /* <tmp> */
    uint64_t gm_l64; /* <tmp> */
    uint64_t gm_l65; /* k */
    uint64_t gm_l66; /* i */
    void * gm_l67; /* e */
    uint32_t gm_l69; /* pid */
    gm_t88rcucg1b7uk gm_l70; /* v */
    gm_t88rcucg1b7uk gm_l71; /* expect */
    uint8_t gm_l72; /* partial */
    gm_b16_8 gm_l74; /* <tmp> */
    uint64_t gm_l75; /* <tmp> */
    uint64_t gm_l76; /* j */
    void * gm_l81; /* v */
    void * gm_l82; /* sl */
    gm_t88rcucg1b7uk gm_l84; /* t */
    gm_b16_8 gm_l86; /* <tmp> */
    uint64_t gm_l87; /* <tmp> */
    gm_tplpbqf3duvn3 gm_l88; /* b */
    gm_t88rcucg1b7uk gm_l89; /* prev */
    gm_b16_8 gm_l90; /* targs */
    gm_b16_8 gm_l92; /* <tmp> */
    uint64_t gm_l93; /* <tmp> */
    uint64_t gm_l94; /* k */
    uint32_t gm_l95; /* g */
    uint64_t gm_l97; /* i */
    gm_b16_8 gm_l98; /* <tmp> */
    uint64_t gm_l99; /* <tmp> */
    void * gm_l102; /* out */
    gm_tnpifv20irnph gm_l104; /* effects */
    gm_b16_8 gm_l105; /* pre */
    uint32_t gm_l106; /* inst */
    void * gm_l107; /* call */
    GM_STACK_CHECK(&F, 8651u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l108;
    gm_tgsvmddj3e85e gm_l109;
    uint8_t gm_l110;
    gm_tftb1odc739t5 gm_l111;
    gm_tftb1odc739t5 gm_l112;
    uint8_t gm_l113;
    uint8_t gm_l114;
    gm_tgsvmddj3e85e gm_l115;
    uint8_t gm_l116;
    uint8_t gm_l117;
    uint8_t gm_l118;
    gm_tftb1odc739t5 gm_l119;
    uint8_t gm_l120;
    gm_tgsvmddj3e85e gm_l121;
    gm_tftb1odc739t5 gm_l122;
    gm_taj5j5edkl4s4 gm_l123;
    gm_tftb1odc739t5 gm_l124;
    gm_tf5srh4mp4b3i gm_l125;
    gm_tabb710d9mq2e gm_l126;
    gm_tftb1odc739t5 gm_l127;
    gm_tftb1odc739t5 gm_l128;
    uint8_t gm_l129;
    uint8_t gm_l130;
    uint8_t gm_l131;
    gm_tnnjeerolos0a gm_l132;
    uint8_t gm_l133;
    uint8_t gm_l134;
    gm_tftb1odc739t5 gm_l135;
    uint8_t gm_l136;
    gm_tnnjeerolos0a gm_l137;
    gm_tkn42u7na3t81 gm_l138;
    gm_t53at80pfdus3 gm_l139;
    uint8_t gm_l140;
    uint8_t gm_l141;
    gm_tgsvmddj3e85e gm_l142;
    uint8_t gm_l143;
    gm_tabb710d9mq2e gm_l144;
    gm_tftb1odc739t5 gm_l145;
    gm_tkn42u7na3t81 gm_l146;
    uint8_t gm_l147;
    uint8_t gm_l148;
    uint8_t gm_l149;
    gm_t53at80pfdus3 gm_l150;
    uint8_t gm_l151;
    gm_t53at80pfdus3 gm_l152;
    void * gm_l153;
    gm_tftb1odc739t5 gm_l154;
    gm_tkn42u7na3t81 gm_l155;
    gm_tftb1odc739t5 gm_l156;
    uint8_t gm_l157;
    uint8_t gm_l158;
    gm_tabb710d9mq2e gm_l159;
    gm_th2lqbo77pvsc gm_l160;
    gm_tn68el8d14vku gm_l161;
    gm_tftb1odc739t5 gm_l162;
    gm_tftb1odc739t5 gm_l163;
    uint8_t gm_l164;
    uint8_t gm_l165;
    gm_tftb1odc739t5 gm_l166;
    {
        void * t165 = F.l0;
        void * t166 = GM_LD(void *, ((uint8_t *)t165));
        void * t167 = GM_LD(void *, (((uint8_t *)t166) + 344));
        uint64_t t168 = GM_LD(uint64_t, ((((uint8_t *)t166) + 344) + 8));
        uint32_t t169 = gm_l1;
        if ((uintptr_t)t169 >= (uintptr_t)(t168)) gm_trap_index((uintptr_t)t169, t168, gm_srcrorgjlg51brd, 77, 12);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t167) + (uintptr_t)t169 * 136), 136);
        void * t170 = F.l0;
        void * t171 = GM_LD(void *, ((uint8_t *)t170));
        void * t172 = (void *)(((uint8_t *)t171) + 8);
        gm_l6 = t172;
        gm_tf5srh4mp4b3i t173;
        memset(&t173, 0, sizeof t173);
        gm_l7 = t173;
        {
            {
                uint8_t t174 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                if (t174) {
                    goto gm_lb2;
                }
                gm_l108 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l108 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 80, 8);
        }
gm_lb1:;
        uint8_t t175 = gm_l108;
        if (t175) {
            gm_b16_8 t176 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
            gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
            gm_l8 = t177;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t179 = gm_l9;
                    uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t181 = (t179 < t180);
                    if (!t181) {
                        goto gm_lb4;
                    }
                    {
                        {
                            uint64_t t182 = gm_l9;
                            void * t183 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t185 = gm_l9;
                            gm_t5v0c8ia6a5mo t186 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t183) + (uintptr_t)t185 * 56));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l109 + 0), t182);
                            GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l109 + 8), t186);
                        }
                        {
                            {
                                uint64_t t187 = GM_LD(uint64_t, ((uint8_t *)&gm_l109));
                                gm_l10 = t187;
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l109) + 8), 56);
                                {
                                    {
                                        uint8_t t188 = (uint8_t)(((((uint8_t *)&F.l11) + 40))[4] != 0);
                                        if (t188) {
                                            goto gm_lb10;
                                        }
                                        gm_l110 = ((uint8_t)1);
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    {
                                        gm_l110 = ((uint8_t)0);
                                        goto gm_lb9;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 82, 16);
                                }
gm_lb9:;
                                uint8_t t189 = gm_l110;
                                if (t189) {
                                    uint64_t t190 = gm_l10;
                                    gm_tf5srh4mp4b3i t191;
                                    GM_ST(uint8_t, (uint8_t *)&t191 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t191 + 10, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t191 + 12, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&t191), t190);
                                    ((uint8_t *)&t191)[8] = 1;
                                    gm_l7 = t191;
                                    goto gm_lb4;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 81, 9);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t192 = gm_l9;
                    uint64_t r193; bool o194 = __builtin_add_overflow(t192, ((uint64_t)1ULL), &r193);
                    uint64_t t195 = r193;
                    gm_l9 = t195;
                }
            }
gm_lb4:;
        }
    }
    {
        gm_trqfvmjtt4sij t196;
        gm_f_list_epvducg((void *)&t196, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t196;
        gm_trqfvmjtt4sij t197;
        gm_f_list_vp1djv1((void *)&t197, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t197;
        gm_b16_8 t198 = gm_l3;
        gm_l14 = t198;
        gm_l15 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t200 = gm_l15;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint8_t t202 = (t200 < t201);
                if (!t202) {
                    goto gm_lb12;
                }
                {
                    void * t203 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t205 = gm_l15;
                    {
                        {
                            memmove(((uint8_t *)&F.l16), (((uint8_t *)t203) + (uintptr_t)t205 * 144), 144);
                            {
                                {
                                    uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + 0));
                                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)1ULL));
                                    if (!t207) {
                                        goto gm_lb18;
                                    }
                                    memmove(((uint8_t *)&gm_l17), (((uint8_t *)&F.l16) + 8), 32);
                                    void * t208 = (void *)((uint8_t *)&F.l12);
                                    gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                                    gm_tftb1odc739t5 t210 = gm_f_push_3ef746b(t208, t209);
                                    gm_l111 = t210;
                                    uint8_t t211 = (uint8_t)!((((uint8_t *)&gm_l111))[0] != 0);
                                    if (!t211) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l111) + 1, gm_srcrorgjlg51brd, 92, 29);
                                    goto gm_lb17;
                                }
gm_lb18:;
                                {
                                    uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + 0));
                                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)0ULL));
                                    if (!t213) {
                                        goto gm_lb19;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l18), (((uint8_t *)&F.l16) + 8), 88);
                                    }
                                    {
                                        void * t214 = (void *)((uint8_t *)&F.l13);
                                        gm_tftb1odc739t5 t215 = gm_f_push_d943vgp(t214, &(*(gm_tcgeu322d6b2e *)((uint8_t *)&F.l18)));
                                        gm_l112 = t215;
                                    }
                                    uint8_t t216 = (uint8_t)!((((uint8_t *)&gm_l112))[0] != 0);
                                    if (!t216) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l112) + 1, gm_srcrorgjlg51brd, 93, 31);
                                    goto gm_lb17;
                                }
gm_lb19:;
                                {
                                    uint8_t t217 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + 0));
                                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)2ULL));
                                    if (!t218) {
                                        goto gm_lb20;
                                    }
                                    goto gm_lb17;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 91, 9);
                            }
gm_lb17:;
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 90, 5);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t219 = gm_l15;
                uint64_t r220; bool o221 = __builtin_add_overflow(t219, ((uint64_t)1ULL), &r220);
                uint64_t t222 = r220;
                gm_l15 = t222;
            }
        }
gm_lb12:;
        {
            {
                uint8_t t223 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                if (t223) {
                    goto gm_lb22;
                }
                gm_l114 = ((uint8_t)1);
                goto gm_lb21;
            }
gm_lb22:;
            {
                gm_l114 = ((uint8_t)0);
                goto gm_lb21;
            }
gm_lb23:;
            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 98, 18);
        }
gm_lb21:;
    }
    {
        uint8_t t224 = gm_l114;
        if (t224) {
            void * t225 = F.l0;
            void * t226 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t227 = gm_l3;
            gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
            gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
            uint8_t t230 = gm_f_is_instantiation_vgsqc8f((void *)NULL, cx, NULL, t225, t226, t227, t229);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l113 = t230;
        } else {
            gm_l113 = ((uint8_t)0);
        }
        uint8_t t231 = gm_l113;
        gm_l19 = t231;
        gm_trqfvmjtt4sij t232;
        gm_f_list_5dhgg4i((void *)&t232, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t232;
        gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
        gm_b16_8 t234 = GM_LD(gm_b16_8, ((uint8_t *)&t233));
        gm_l21 = t234;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t236 = gm_l22;
                uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t238 = (t236 < t237);
                if (!t238) {
                    goto gm_lb24;
                }
                {
                    {
                        uint64_t t239 = gm_l22;
                        void * t240 = GM_LD(void *, ((uint8_t *)&gm_l21));
                        uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint64_t t242 = gm_l22;
                        gm_t5v0c8ia6a5mo t243 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t240) + (uintptr_t)t242 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l115 + 0), t239);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l115 + 8), t243);
                    }
                    {
                        {
                            uint64_t t244 = GM_LD(uint64_t, ((uint8_t *)&gm_l115));
                            gm_l23 = t244;
                            memmove(((uint8_t *)&F.l24), (((uint8_t *)&gm_l115) + 8), 56);
                            void * t245 = F.l0;
                            void * t246 = GM_LD(void *, ((uint8_t *)t245));
                            void * t247 = (void *)((uint8_t *)&F.l5);
                            uint64_t t248 = gm_l23;
                            uint8_t t249 = gm_f_inferable_param_f80lrdi(t246, t247, t248);
                            if (t249) {
                                gm_l118 = ((uint8_t)1);
                            } else {
                                gm_b16_8 t250 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                gm_b16_8 t251 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                uint8_t t252 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t251) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t251))) + i * 16, ((uint8_t *)&t250))) { t252 = 1; break; }
                                uint8_t t253 = (uint8_t)(t252);
                                gm_l118 = t253;
                            }
                            uint8_t t254 = gm_l118;
                            if (t254) {
                                gm_l117 = ((uint8_t)1);
                            } else {
                                gm_tf5srh4mp4b3i t255 = gm_l7;
                                uint64_t t256 = gm_l23;
                                gm_tf5srh4mp4b3i t257;
                                GM_ST(uint8_t, (uint8_t *)&t257 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t257 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t257 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t257), t256);
                                ((uint8_t *)&t257)[8] = 1;
                                uint8_t t258 = (gm_eq7mri15hk78(((uint8_t *)&t255), ((uint8_t *)&t257)));
                                gm_l117 = t258;
                            }
                            uint8_t t259 = gm_l117;
                            if (t259) {
                                gm_l116 = ((uint8_t)1);
                            } else {
                                void * t260 = (void *)((uint8_t *)&F.l24);
                                uint8_t t261 = gm_f_is_site_8sr7vam(t260);
                                gm_l116 = t261;
                            }
                            uint8_t t262 = gm_l116;
                            if (t262) {
                                goto gm_lb26;
                            }
                            void * t263 = (void *)((uint8_t *)&F.l20);
                            uint64_t t264 = gm_l23;
                            gm_tftb1odc739t5 t265 = gm_f_push_ucgmlo2(t263, t264);
                            gm_l119 = t265;
                            uint8_t t266 = (uint8_t)!((((uint8_t *)&gm_l119))[0] != 0);
                            if (!t266) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l119) + 1, gm_srcrorgjlg51brd, 105, 9);
                            goto gm_lb27;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 103, 5);
                    }
gm_lb27:;
                }
gm_lb26:;
                uint64_t t267 = gm_l22;
                uint64_t r268; bool o269 = __builtin_add_overflow(t267, ((uint64_t)1ULL), &r268);
                uint64_t t270 = r268;
                gm_l22 = t270;
            }
        }
gm_lb24:;
    }
    {
        uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
        uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
        uint8_t t273 = (t271 > t272);
        if (t273) {
            void * t274 = F.l0;
            void * t275 = (void *)((uint8_t *)&F.l5);
            {
                {
                    uint8_t t276 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                    if (t276) {
                        goto gm_lb30;
                    }
                    gm_l120 = ((uint8_t)0);
                    goto gm_lb29;
                }
gm_lb30:;
                {
                    gm_l120 = ((uint8_t)1);
                    goto gm_lb29;
                }
gm_lb31:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 108, 40);
            }
gm_lb29:;
            uint8_t t277 = gm_l120;
            gm_b16_8 t278 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&t278));
            gm_b16_8 t280 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
            uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
            gm_tl874t2atnlh3 t283 = gm_l4;
            gm_b0_1 t284 = gm_f_too_many_generic_args_bs99n7s((void *)NULL, cx, NULL, t274, t275, t277, t279, t281, t282, t283);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t285 = F.l0;
            void * t286 = GM_LD(void *, ((uint8_t *)t285));
            gm_tl874t2atnlh3 t287 = gm_l4;
            void * t288 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t286, t287);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t288;
            goto gm_fret;
        }
        gm_l25 = ((uint8_t)0);
        gm_b16_8 t289 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
        gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&t289));
        gm_l26 = t290;
        gm_l27 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t292 = gm_l27;
                uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                uint8_t t294 = (t292 < t293);
                if (!t294) {
                    goto gm_lb32;
                }
                {
                    {
                        uint64_t t295 = gm_l27;
                        void * t296 = GM_LD(void *, ((uint8_t *)&gm_l26));
                        uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                        uint64_t t298 = gm_l27;
                        gm_t5v0c8ia6a5mo t299 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t296) + (uintptr_t)t298 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l121 + 0), t295);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l121 + 8), t299);
                    }
                    {
                        {
                            uint64_t t300 = GM_LD(uint64_t, ((uint8_t *)&gm_l121));
                            gm_l28 = t300;
                            memmove(((uint8_t *)&F.l29), (((uint8_t *)&gm_l121) + 8), 56);
                            {
                                {
                                    void * t301 = F.l0;
                                    void * t302 = GM_LD(void *, ((uint8_t *)t301));
                                    void * t303 = (void *)((uint8_t *)&F.l5);
                                    uint64_t t304 = gm_l28;
                                    uint8_t t305 = gm_f_inferable_param_f80lrdi(t302, t303, t304);
                                    if (!t305) {
                                        goto gm_lb38;
                                    }
                                    gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                    gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                    uint8_t t308 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t307) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t307))) + i * 16, ((uint8_t *)&t306))) { t308 = 1; break; }
                                    uint8_t t309 = (uint8_t)(t308);
                                    if (!t309) {
                                        goto gm_lb38;
                                    }
                                    gm_l25 = ((uint8_t)1);
                                    goto gm_lb37;
                                }
gm_lb38:;
                            }
gm_lb37:;
                            goto gm_lb35;
                        }
gm_lb36:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 114, 5);
                    }
gm_lb35:;
                }
gm_lb34:;
                uint64_t t310 = gm_l27;
                uint64_t r311; bool o312 = __builtin_add_overflow(t310, ((uint64_t)1ULL), &r311);
                uint64_t t313 = r311;
                gm_l27 = t313;
            }
        }
gm_lb32:;
    }
    {
        gm_trqfvmjtt4sij t314;
        gm_f_list_oalq03d((void *)&t314, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l30 = t314;
        gm_trqfvmjtt4sij t315;
        gm_f_list_89e90o6((void *)&t315, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l31 = t315;
        gm_l32 = ((uint8_t)0);
        gm_trqfvmjtt4sij t316;
        gm_f_list_pmp06kq((void *)&t316, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l33 = t316;
        gm_b16_8 t317 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
        gm_l34 = t317;
        gm_l35 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t319 = gm_l35;
                uint64_t t320 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                uint8_t t321 = (t319 < t320);
                if (!t321) {
                    goto gm_lb39;
                }
                {
                    void * t322 = GM_LD(void *, ((uint8_t *)&gm_l34));
                    uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t324 = gm_l35;
                    {
                        {
                            void * t325 = (void *)((uint8_t *)&F.l33);
                            gm_tftb1odc739t5 t326 = gm_f_push_r2k6rjf(t325, ((void *)0));
                            gm_l122 = t326;
                            uint8_t t327 = (uint8_t)!((((uint8_t *)&gm_l122))[0] != 0);
                            if (!t327) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l122) + 1, gm_srcrorgjlg51brd, 122, 27);
                            goto gm_lb42;
                        }
gm_lb43:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 122, 5);
                    }
gm_lb42:;
                }
gm_lb41:;
                uint64_t t328 = gm_l35;
                uint64_t r329; bool o330 = __builtin_add_overflow(t328, ((uint64_t)1ULL), &r329);
                uint64_t t331 = r329;
                gm_l35 = t331;
            }
        }
gm_lb39:;
        gm_trqfvmjtt4sij t332;
        gm_f_list_lnmdod1((void *)&t332, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l36 = t332;
        gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&t333));
        gm_l37 = t334;
        gm_l38 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t336 = gm_l38;
                uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                uint8_t t338 = (t336 < t337);
                if (!t338) {
                    goto gm_lb44;
                }
                {
                    {
                        uint64_t t339 = gm_l38;
                        void * t340 = GM_LD(void *, ((uint8_t *)&gm_l37));
                        uint64_t t341 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                        uint64_t t342 = gm_l38;
                        gm_tcgeu322d6b2e t343 = GM_LD(gm_tcgeu322d6b2e, (((uint8_t *)t340) + (uintptr_t)t342 * 88));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l123 + 0), t339);
                        GM_ST(gm_tcgeu322d6b2e, ((uint8_t *)&gm_l123 + 8), t343);
                    }
                    {
                        {
                            uint64_t t344 = GM_LD(uint64_t, ((uint8_t *)&gm_l123));
                            gm_l39 = t344;
                            {
                                memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l123) + 8), 88);
                            }
                            {
                                void * t345 = (void *)((uint8_t *)&F.l36);
                                void * t346 = GM_LD(void *, ((uint8_t *)&F.l20));
                                uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 8));
                                uint64_t t348 = gm_l39;
                                if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srcrorgjlg51brd, 124, 77);
                                uint64_t t349 = GM_LD(uint64_t, (((uint8_t *)t346) + (uintptr_t)t348 * 8));
                                gm_tcgeu322d6b2e t350 = GM_LD(gm_tcgeu322d6b2e, ((uint8_t *)&F.l40));
                                gm_tlaausfahk3ln t351;
                                GM_ST(uint8_t, (uint8_t *)&t351 + 97, 0);
                                GM_ST(uint16_t, (uint8_t *)&t351 + 98, 0);
                                GM_ST(uint32_t, (uint8_t *)&t351 + 100, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t351 + 0), t349);
                                GM_ST(gm_tcgeu322d6b2e, ((uint8_t *)&t351 + 8), t350);
                                GM_ST(uint8_t, ((uint8_t *)&t351 + 96), ((uint8_t)0ULL));
                                gm_tftb1odc739t5 t352 = gm_f_push_0ee93e4(t345, &t351);
                                gm_l124 = t352;
                            }
                            uint8_t t353 = (uint8_t)!((((uint8_t *)&gm_l124))[0] != 0);
                            if (!t353) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l124) + 1, gm_srcrorgjlg51brd, 124, 47);
                            goto gm_lb47;
                        }
gm_lb48:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 124, 5);
                    }
gm_lb47:;
                }
gm_lb46:;
                uint64_t t354 = gm_l38;
                uint64_t r355; bool o356 = __builtin_add_overflow(t354, ((uint64_t)1ULL), &r355);
                uint64_t t357 = r355;
                gm_l38 = t357;
            }
        }
gm_lb44:;
    }
    {
        gm_b16_8 t358 = gm_l3;
        gm_l41 = t358;
        gm_l42 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t360 = gm_l42;
                uint64_t t361 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                uint8_t t362 = (t360 < t361);
                if (!t362) {
                    goto gm_lb49;
                }
                {
                    void * t363 = GM_LD(void *, ((uint8_t *)&gm_l41));
                    uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                    uint64_t t365 = gm_l42;
                    {
                        {
                            memmove(((uint8_t *)&F.l43), (((uint8_t *)t363) + (uintptr_t)t365 * 144), 144);
                            {
                                {
                                    uint8_t t366 = GM_LD(uint8_t, (((uint8_t *)&F.l43) + 0));
                                    uint8_t t367 = (uint8_t)(t366 == ((uint8_t)1ULL));
                                    if (!t367) {
                                        goto gm_lb55;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l44), (((uint8_t *)&F.l43) + 8), 32);
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l45), ((((uint8_t *)&F.l43) + 8) + 32), 88);
                                    }
                                    gm_b16_8 t368 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                                    gm_b16_8 t369 = GM_LD(gm_b16_8, ((uint8_t *)&t368));
                                    gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l44));
                                    gm_tf5srh4mp4b3i t371 = gm_f_param_index_78k4iut(t369, t370);
                                    gm_l125 = t371;
                                    uint8_t t372 = (uint8_t)((((uint8_t *)&gm_l125))[8] != 0);
                                    if (t372) {
                                        uint64_t t373 = GM_LD(uint64_t, ((uint8_t *)&gm_l125));
                                        gm_l46 = t373;
                                    } else {
                                        void * t374 = F.l0;
                                        gm_tl874t2atnlh3 t375 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l44) + 16));
                                        gm_b16_8 t376 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l44));
                                        gm_tnpifv20irnph t377;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t377 + 0), t376);
                                        gm_f_format_itam0lj((void *)&gm_l126, (void *)NULL, cx, NULL, t377);
                                        if (gm_unw.kind) {
                                            goto gm_ll359;
                                        }
                                        uint8_t t378 = (uint8_t)!((((uint8_t *)&gm_l126))[0] != 0);
                                        if (!t378) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l126) + 8, gm_srcrorgjlg51brd, 128, 31);
                                        gm_b16_8 t379 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l126) + 8));
                                        gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&t379));
                                        gm_b0_1 t381 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t374, t375, t380);
                                        if (gm_unw.kind) {
                                            goto gm_ll359;
                                        }
                                        goto gm_lb51;
                                    }
                                    {
                                        void * t382 = (void *)((uint8_t *)&F.l36);
                                        uint64_t t383 = gm_l46;
                                        gm_tcgeu322d6b2e t384 = GM_LD(gm_tcgeu322d6b2e, ((uint8_t *)&F.l45));
                                        gm_tlaausfahk3ln t385;
                                        GM_ST(uint8_t, (uint8_t *)&t385 + 97, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t385 + 98, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t385 + 100, 0);
                                        GM_ST(uint64_t, ((uint8_t *)&t385 + 0), t383);
                                        GM_ST(gm_tcgeu322d6b2e, ((uint8_t *)&t385 + 8), t384);
                                        GM_ST(uint8_t, ((uint8_t *)&t385 + 96), ((uint8_t)0ULL));
                                        gm_tftb1odc739t5 t386 = gm_f_push_0ee93e4(t382, &t385);
                                        gm_l127 = t386;
                                    }
                                    uint8_t t387 = (uint8_t)!((((uint8_t *)&gm_l127))[0] != 0);
                                    if (!t387) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l127) + 1, gm_srcrorgjlg51brd, 131, 9);
                                    goto gm_lb54;
                                }
gm_lb55:;
                                goto gm_lb51;
                            }
gm_lb54:;
                            goto gm_lb52;
                        }
gm_lb53:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 125, 5);
                    }
gm_lb52:;
                }
gm_lb51:;
                uint64_t t388 = gm_l42;
                uint64_t r389; bool o390 = __builtin_add_overflow(t388, ((uint64_t)1ULL), &r389);
                uint64_t t391 = r389;
                gm_l42 = t391;
            }
        }
        goto gm_ls392;
gm_ll359:;
        if (gm_unw.frame == &F.h && gm_unw.label == 6) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb49; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb51; }
        }
        goto gm_lad;
gm_ls392:;
gm_lb49:;
        gm_trqfvmjtt4sij t393;
        gm_f_list_5dhgg4i((void *)&t393, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l47 = t393;
        gm_b16_8 t394 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
        gm_l48 = t394;
    }
    {
        gm_l49 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t396 = gm_l49;
                uint64_t t397 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                uint8_t t398 = (t396 < t397);
                if (!t398) {
                    goto gm_lb56;
                }
                {
                    void * t399 = GM_LD(void *, ((uint8_t *)&gm_l48));
                    uint64_t t400 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                    uint64_t t401 = gm_l49;
                    {
                        {
                            memmove(((uint8_t *)&F.l50), (((uint8_t *)t399) + (uintptr_t)t401 * 104), 104);
                            void * t402 = (void *)((uint8_t *)&F.l47);
                            uint64_t t403 = GM_LD(uint64_t, ((uint8_t *)&F.l50));
                            gm_tftb1odc739t5 t404 = gm_f_push_ucgmlo2(t402, t403);
                            gm_l128 = t404;
                            uint8_t t405 = (uint8_t)!((((uint8_t *)&gm_l128))[0] != 0);
                            if (!t405) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l128) + 1, gm_srcrorgjlg51brd, 134, 26);
                            goto gm_lb59;
                        }
gm_lb60:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 134, 5);
                    }
gm_lb59:;
                }
gm_lb58:;
                uint64_t t406 = gm_l49;
                uint64_t r407; bool o408 = __builtin_add_overflow(t406, ((uint64_t)1ULL), &r407);
                uint64_t t409 = r407;
                gm_l49 = t409;
            }
        }
gm_lb56:;
        gm_trqfvmjtt4sij t410;
        gm_f_list_p2dh8s2((void *)&t410, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l51 = t410;
        gm_l53 = ((uint64_t)0ULL);
        uint64_t t411 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 8));
        gm_l52 = t411;
        {
            for (;;) {
                uint64_t t413 = gm_l53;
                uint64_t t414 = gm_l52;
                uint8_t t415 = (t413 < t414);
                if (!t415) {
                    goto gm_lb61;
                }
                {
                    {
                        {
                            uint64_t t416 = gm_l53;
                            gm_l54 = t416;
                            void * t417 = GM_LD(void *, ((uint8_t *)&F.l36));
                            uint64_t t418 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 8));
                            uint64_t t419 = gm_l54;
                            if ((uintptr_t)t419 >= (uintptr_t)(t418)) gm_trap_index((uintptr_t)t419, t418, gm_srcrorgjlg51brd, 138, 17);
                            void * t420 = (void *)(((uint8_t *)t417) + (uintptr_t)t419 * 104);
                            gm_l55 = t420;
                            void * t421 = gm_l55;
                            {
                                {
                                    void * t422 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
                                    uint64_t t423 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                    void * t424 = gm_l55;
                                    uint64_t t425 = GM_LD(uint64_t, ((uint8_t *)t424));
                                    if ((uintptr_t)t425 >= (uintptr_t)(t423)) gm_trap_index((uintptr_t)t425, t423, gm_srcrorgjlg51brd, 139, 28);
                                    uint8_t t426 = (uint8_t)((((((uint8_t *)t422) + (uintptr_t)t425 * 56) + 40))[4] != 0);
                                    if (!t426) {
                                        goto gm_lb67;
                                    }
                                    uint32_t t427 = GM_LD(uint32_t, ((((uint8_t *)t422) + (uintptr_t)t425 * 56) + 40));
                                    gm_l56 = t427;
                                    void * t428 = F.l0;
                                    void * t429 = GM_LD(void *, ((uint8_t *)t428));
                                    uint32_t t430 = gm_l56;
                                    gm_tnnjeerolos0a t431 = gm_f_param_kind_a0aikmb(t429, t430);
                                    gm_l132 = t431;
                                    {
                                        {
                                            uint8_t t432 = GM_LD(uint8_t, (((uint8_t *)&gm_l132) + 0));
                                            uint8_t t433 = (uint8_t)(t432 == ((uint8_t)2ULL));
                                            if (!t433) {
                                                goto gm_lb69;
                                            }
                                            gm_l131 = ((uint8_t)1);
                                            goto gm_lb68;
                                        }
gm_lb69:;
                                        {
                                            gm_l131 = ((uint8_t)0);
                                            goto gm_lb68;
                                        }
gm_lb70:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 140, 16);
                                    }
gm_lb68:;
                                    uint8_t t434 = gm_l131;
                                    if (t434) {
                                        gm_l130 = ((uint8_t)3ULL);
                                    } else {
                                        gm_l130 = ((uint8_t)0ULL);
                                    }
                                    uint8_t t435 = gm_l130;
                                    gm_l129 = t435;
                                    goto gm_lb66;
                                }
gm_lb67:;
                                void * t436 = gm_l55;
                                {
                                    {
                                        uint8_t t437 = GM_LD(uint8_t, (((((uint8_t *)t436) + 8) + 8) + 0));
                                        uint8_t t438 = (uint8_t)(t437 == ((uint8_t)37ULL));
                                        if (!t438) {
                                            goto gm_lb72;
                                        }
                                        gm_l134 = ((uint8_t)1);
                                        goto gm_lb71;
                                    }
gm_lb72:;
                                    {
                                        gm_l134 = ((uint8_t)0);
                                        goto gm_lb71;
                                    }
gm_lb73:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 141, 19);
                                }
gm_lb71:;
                                uint8_t t439 = gm_l134;
                                if (t439) {
                                    gm_l133 = ((uint8_t)2ULL);
                                } else {
                                    gm_l133 = ((uint8_t)1ULL);
                                }
                                uint8_t t440 = gm_l133;
                                gm_l129 = t440;
                            }
gm_lb66:;
                            uint8_t t441 = gm_l129;
                            GM_ST(uint8_t, (((uint8_t *)t421) + 96), t441);
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 137, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t442 = gm_l53;
                uint64_t r443; bool o444 = __builtin_add_overflow(t442, ((uint64_t)1ULL), &r443);
                uint64_t t445 = r443;
                gm_l53 = t445;
            }
        }
gm_lb61:;
    }
    {
        gm_b16_8 t446 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
        gm_closure t447 = ((gm_closure){GM_PTR_TAG(gm_f_fn_l5strpr), NULL, cx});
        gm_f_stable_sort_by_3nevrtc(t446, t447);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t448 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                if (!t448) {
                    goto gm_lb75;
                }
                uint64_t t449 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                gm_l57 = t449;
                {
                    {
                        uint8_t t450 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l2)) != 0);
                        if (!t450) {
                            goto gm_lb77;
                        }
                        void * t451 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        gm_l58 = t451;
                        void * t452 = F.l0;
                        void * t453 = GM_LD(void *, ((uint8_t *)t452));
                        void * t454 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
                        uint64_t t455 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                        uint64_t t456 = gm_l57;
                        if ((uintptr_t)t456 >= (uintptr_t)(t455)) gm_trap_index((uintptr_t)t456, t455, gm_srcrorgjlg51brd, 151, 31);
                        gm_t88rcucg1b7uk t457 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t454) + (uintptr_t)t456 * 56) + 16));
                        void * t458 = F.l0;
                        void * t459 = (void *)(((uint8_t *)t458) + 96);
                        void * t460 = F.l0;
                        void * t461 = GM_LD(void *, ((uint8_t *)t460));
                        void * t462 = gm_l58;
                        gm_t88rcucg1b7uk t463 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t462));
                        gm_t88rcucg1b7uk t464 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t459, t461, t463);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t465 = (void *)((uint8_t *)&F.l30);
                        gm_b0_1 t466 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t453, t457, t464, t465);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t467 = GM_LD(void *, ((uint8_t *)&F.l33));
                        uint64_t t468 = GM_LD(uint64_t, (((uint8_t *)&F.l33) + 8));
                        uint64_t t469 = gm_l57;
                        if ((uintptr_t)t469 >= (uintptr_t)(t468)) gm_trap_index((uintptr_t)t469, t468, gm_srcrorgjlg51brd, 152, 13);
                        void * t470 = gm_l58;
                        GM_ST(void *, (((uint8_t *)t467) + (uintptr_t)t469 * 8), t470);
                        goto gm_lb76;
                    }
gm_lb77:;
                }
gm_lb76:;
                goto gm_lb74;
            }
gm_lb75:;
        }
gm_lb74:;
        gm_trqfvmjtt4sij t471;
        gm_f_list_go2qg0b((void *)&t471, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l59 = t471;
        gm_b16_8 t472 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
        gm_l60 = t472;
        gm_l61 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t474 = gm_l61;
                uint64_t t475 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                uint8_t t476 = (t474 < t475);
                if (!t476) {
                    goto gm_lb78;
                }
                {
                    void * t477 = GM_LD(void *, ((uint8_t *)&gm_l60));
                    uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l60) + 8));
                    uint64_t t479 = gm_l61;
                    {
                        {
                            gm_tplpbqf3duvn3 t480 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t477) + (uintptr_t)t479 * 8));
                            gm_l62 = t480;
                            void * t481 = (void *)((uint8_t *)&F.l59);
                            uint32_t t482 = GM_LD(uint32_t, ((uint8_t *)&gm_l62));
                            gm_tftb1odc739t5 t483 = gm_f_push_im9d4ro(t481, t482);
                            gm_l135 = t483;
                            uint8_t t484 = (uint8_t)!((((uint8_t *)&gm_l135))[0] != 0);
                            if (!t484) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l135) + 1, gm_srcrorgjlg51brd, 157, 22);
                            goto gm_lb81;
                        }
gm_lb82:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 157, 5);
                    }
gm_lb81:;
                }
gm_lb80:;
                uint64_t t485 = gm_l61;
                uint64_t r486; bool o487 = __builtin_add_overflow(t485, ((uint64_t)1ULL), &r486);
                uint64_t t488 = r486;
                gm_l61 = t488;
            }
        }
gm_lb78:;
    }
    {
        gm_l64 = ((uint64_t)0ULL);
        uint64_t t489 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 8));
        gm_l63 = t489;
        {
            for (;;) {
                {
                    uint64_t t491 = gm_l64;
                    uint64_t t492 = gm_l63;
                    uint8_t t493 = (t491 < t492);
                    if (!t493) {
                        goto gm_lb83;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t494 = gm_l64;
                                        gm_l65 = t494;
                                        void * t495 = GM_LD(void *, ((uint8_t *)&F.l36));
                                        uint64_t t496 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 8));
                                        uint64_t t497 = gm_l65;
                                        if ((uintptr_t)t497 >= (uintptr_t)(t496)) gm_trap_index((uintptr_t)t497, t496, gm_srcrorgjlg51brd, 159, 14);
                                        uint64_t t498 = GM_LD(uint64_t, (((uint8_t *)t495) + (uintptr_t)t497 * 104));
                                        gm_l66 = t498;
                                        void * t499 = GM_LD(void *, ((uint8_t *)&F.l36));
                                        uint64_t t500 = GM_LD(uint64_t, (((uint8_t *)&F.l36) + 8));
                                        uint64_t t501 = gm_l65;
                                        if ((uintptr_t)t501 >= (uintptr_t)(t500)) gm_trap_index((uintptr_t)t501, t500, gm_srcrorgjlg51brd, 160, 15);
                                        void * t502 = (void *)((((uint8_t *)t499) + (uintptr_t)t501 * 104) + 8);
                                        gm_l67 = t502;
                                        void * t503 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
                                        uint64_t t504 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                        uint64_t t505 = gm_l66;
                                        if ((uintptr_t)t505 >= (uintptr_t)(t504)) gm_trap_index((uintptr_t)t505, t504, gm_srcrorgjlg51brd, 161, 14);
                                        memmove(((uint8_t *)&F.l68), (((uint8_t *)t503) + (uintptr_t)t505 * 56), 56);
                                        {
                                            {
                                                uint8_t t506 = (uint8_t)(((((uint8_t *)&F.l68) + 40))[4] != 0);
                                                if (!t506) {
                                                    goto gm_lb89;
                                                }
                                                uint32_t t507 = GM_LD(uint32_t, (((uint8_t *)&F.l68) + 40));
                                                gm_l69 = t507;
                                                void * t508 = F.l0;
                                                void * t509 = GM_LD(void *, ((uint8_t *)t508));
                                                uint32_t t510 = gm_l69;
                                                gm_tnnjeerolos0a t511 = gm_f_param_kind_a0aikmb(t509, t510);
                                                gm_l137 = t511;
                                                {
                                                    {
                                                        uint8_t t512 = GM_LD(uint8_t, (((uint8_t *)&gm_l137) + 0));
                                                        uint8_t t513 = (uint8_t)(t512 == ((uint8_t)2ULL));
                                                        if (!t513) {
                                                            goto gm_lb91;
                                                        }
                                                        gm_l136 = ((uint8_t)1);
                                                        goto gm_lb90;
                                                    }
gm_lb91:;
                                                    {
                                                        gm_l136 = ((uint8_t)0);
                                                        goto gm_lb90;
                                                    }
gm_lb92:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 163, 16);
                                                }
gm_lb90:;
                                                uint8_t t514 = gm_l136;
                                                if (t514) {
                                                    void * t515 = F.l0;
                                                    void * t516 = F.l0;
                                                    void * t517 = GM_LD(void *, ((uint8_t *)t516));
                                                    gm_t88rcucg1b7uk t518 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                                    gm_b16_8 t519 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                                    gm_b16_8 t520 = GM_LD(gm_b16_8, ((uint8_t *)&t519));
                                                    gm_t88rcucg1b7uk t521 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t517, t518, t520);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll490;
                                                    }
                                                    void * t522 = gm_l67;
                                                    gm_tkn42u7na3t81 t523 = gm_f_comptime_arg_vtq6sop((void *)NULL, cx, NULL, t515, t521, t522);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll490;
                                                    }
                                                    gm_l138 = t523;
                                                    uint8_t t524 = (uint8_t)((((uint8_t *)&gm_l138))[4] != 0);
                                                    if (t524) {
                                                        gm_t88rcucg1b7uk t525 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l138));
                                                        gm_l70 = t525;
                                                    } else {
                                                        void * t526 = F.l0;
                                                        void * t527 = GM_LD(void *, ((uint8_t *)t526));
                                                        gm_tl874t2atnlh3 t528 = gm_l4;
                                                        void * t529 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t527, t528);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll490;
                                                        }
                                                        F.ret = t529;
                                                        goto gm_fret;
                                                    }
                                                    void * t530 = (void *)((uint8_t *)&F.l30);
                                                    uint32_t t531 = gm_l69;
                                                    gm_t88rcucg1b7uk t532 = gm_l70;
                                                    gm_b0_1 t533 = gm_f_set_bind_nsjnlvq((void *)NULL, cx, NULL, t530, t531, t532);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll490;
                                                    }
                                                } else {
                                                    void * t534 = F.l0;
                                                    void * t535 = GM_LD(void *, ((uint8_t *)t534));
                                                    uint32_t t536 = gm_l69;
                                                    gm_tnnjeerolos0a t537 = gm_f_param_kind_a0aikmb(t535, t536);
                                                    uint8_t t538 = GM_LD(uint8_t, (((uint8_t *)&t537) + 0));
                                                    uint8_t t539 = (uint8_t)((t538 == ((uint8_t)1ULL)));
                                                    gm_tnnjeerolos0a t540;
                                                    GM_ST(uint8_t, (uint8_t *)&t540 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t540 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t540 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t540 + 0), ((uint8_t)1ULL));
                                                    if (t539) {
                                                        void * t541 = (void *)((uint8_t *)&F.l30);
                                                        uint32_t t542 = gm_l69;
                                                        void * t543 = F.l0;
                                                        void * t544 = GM_LD(void *, ((uint8_t *)t543));
                                                        void * t545 = F.l0;
                                                        uint64_t t546 = GM_LD(uint64_t, (((uint8_t *)t545) + 8));
                                                        void * t547 = gm_l67;
                                                        gm_t88rcucg1b7uk t548 = gm_f_resolve_effect_arg_4h6q4qv((void *)NULL, cx, NULL, t544, t546, t547);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll490;
                                                        }
                                                        gm_b0_1 t549 = gm_f_set_bind_nsjnlvq((void *)NULL, cx, NULL, t541, t542, t548);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll490;
                                                        }
                                                    } else {
                                                        void * t550 = (void *)((uint8_t *)&F.l30);
                                                        uint32_t t551 = gm_l69;
                                                        void * t552 = F.l0;
                                                        void * t553 = gm_l67;
                                                        gm_t88rcucg1b7uk t554 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t552, t553);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll490;
                                                        }
                                                        gm_b0_1 t555 = gm_f_set_bind_nsjnlvq((void *)NULL, cx, NULL, t550, t551, t554);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll490;
                                                        }
                                                    }
                                                }
                                                goto gm_lb85;
                                            }
gm_lb89:;
                                        }
gm_lb88:;
                                    }
                                    {
                                        void * t556 = F.l0;
                                        void * t557 = GM_LD(void *, ((uint8_t *)t556));
                                        gm_t88rcucg1b7uk t558 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                        gm_b16_8 t559 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                        gm_b16_8 t560 = GM_LD(gm_b16_8, ((uint8_t *)&t559));
                                        gm_t88rcucg1b7uk t561 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t557, t558, t560);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        gm_l71 = t561;
                                        void * t562 = gm_l6;
                                        gm_t88rcucg1b7uk t563 = gm_l71;
                                        gm_f_kind_jcnt4hm((void *)&gm_l139, t562, GM_CONV(gm_csguankko4lmhd, t563));
                                        {
                                            {
                                                uint8_t t564 = GM_LD(uint8_t, (((uint8_t *)&gm_l139) + 0));
                                                uint8_t t565 = (uint8_t)(t564 == ((uint8_t)15ULL));
                                                if (!t565) {
                                                    goto gm_lb94;
                                                }
                                                gm_l72 = ((uint8_t)1);
                                                goto gm_lb93;
                                            }
gm_lb94:;
                                            {
                                                uint8_t t566 = GM_LD(uint8_t, (((uint8_t *)&gm_l139) + 0));
                                                uint8_t t567 = (uint8_t)(t566 == ((uint8_t)16ULL));
                                                if (!t567) {
                                                    goto gm_lb95;
                                                }
                                                gm_l72 = ((uint8_t)1);
                                                goto gm_lb93;
                                            }
gm_lb95:;
                                            {
                                                gm_l72 = ((uint8_t)0);
                                                goto gm_lb93;
                                            }
gm_lb96:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 176, 20);
                                        }
gm_lb93:;
                                        F.l73 = ((uint8_t)0);
                                        void * t568 = F.l0;
                                        void * t569 = GM_LD(void *, ((uint8_t *)t568));
                                        gm_t88rcucg1b7uk t570 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                        gm_closure t571 = ((gm_closure){(void *)gm_f_fn_n9aglj7, (void *)&F.h, cx});
                                        gm_f_walk_v858co7(t569, GM_CONV(gm_csguankko4lmhd, t570), t571);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        {
                                            {
                                                {
                                                    void * t572 = gm_l6;
                                                    gm_t88rcucg1b7uk t573 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                                    gm_t53at80pfdus3 t574;
                                                    gm_f_kind_jcnt4hm((void *)&t574, t572, GM_CONV(gm_csguankko4lmhd, t573));
                                                    uint8_t t575 = GM_LD(uint8_t, (((uint8_t *)&t574) + 0));
                                                    uint8_t t576 = (uint8_t)(!(t575 == ((uint8_t)6ULL)));
                                                    if (!t576) {
                                                        goto gm_lb98;
                                                    }
                                                }
                                                void * t577 = F.l0;
                                                void * t578 = gm_l67;
                                                uint8_t t579 = gm_f_clearly_value_f7icrt5(t577, t578);
                                                uint8_t t580 = (uint8_t)!t579;
                                                if (!t580) {
                                                    goto gm_lb98;
                                                }
                                                void * t581 = gm_l67;
                                                {
                                                    {
                                                        uint8_t t582 = GM_LD(uint8_t, ((((uint8_t *)t581) + 8) + 0));
                                                        uint8_t t583 = (uint8_t)(t582 == ((uint8_t)10ULL));
                                                        if (!t583) {
                                                            goto gm_lb100;
                                                        }
                                                        gm_l140 = ((uint8_t)0);
                                                        goto gm_lb99;
                                                    }
gm_lb100:;
                                                    {
                                                        gm_l140 = ((uint8_t)1);
                                                        goto gm_lb99;
                                                    }
gm_lb101:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 186, 72);
                                                }
gm_lb99:;
                                                uint8_t t584 = gm_l140;
                                                if (!t584) {
                                                    goto gm_lb98;
                                                }
                                                void * t585 = gm_l67;
                                                {
                                                    {
                                                        uint8_t t586 = GM_LD(uint8_t, ((((uint8_t *)t585) + 8) + 0));
                                                        uint8_t t587 = (uint8_t)(t586 == ((uint8_t)9ULL));
                                                        if (!t587) {
                                                            goto gm_lb103;
                                                        }
                                                        gm_l141 = ((uint8_t)0);
                                                        goto gm_lb102;
                                                    }
gm_lb103:;
                                                    {
                                                        gm_l141 = ((uint8_t)1);
                                                        goto gm_lb102;
                                                    }
gm_lb104:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 186, 100);
                                                }
gm_lb102:;
                                                uint8_t t588 = gm_l141;
                                                if (!t588) {
                                                    goto gm_lb98;
                                                }
                                                void * t589 = F.l0;
                                                void * t590 = gm_l67;
                                                uint8_t t591 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t589, t590);
                                                if (gm_unw.kind) {
                                                    goto gm_ll490;
                                                }
                                                if (!t591) {
                                                    goto gm_lb98;
                                                }
                                                gm_b16_8 t592 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                                                gm_b16_8 t593 = GM_LD(gm_b16_8, ((uint8_t *)&t592));
                                                gm_l74 = t593;
                                                gm_l75 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t595 = gm_l75;
                                                        uint64_t t596 = GM_LD(uint64_t, (((uint8_t *)&gm_l74) + 8));
                                                        uint8_t t597 = (t595 < t596);
                                                        if (!t597) {
                                                            goto gm_lb105;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t598 = gm_l75;
                                                                void * t599 = GM_LD(void *, ((uint8_t *)&gm_l74));
                                                                uint64_t t600 = GM_LD(uint64_t, (((uint8_t *)&gm_l74) + 8));
                                                                uint64_t t601 = gm_l75;
                                                                gm_t5v0c8ia6a5mo t602 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t599) + (uintptr_t)t601 * 56));
                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l142 + 0), t598);
                                                                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l142 + 8), t602);
                                                            }
                                                            {
                                                                {
                                                                    uint64_t t603 = GM_LD(uint64_t, ((uint8_t *)&gm_l142));
                                                                    gm_l76 = t603;
                                                                    memmove(((uint8_t *)&F.l77), (((uint8_t *)&gm_l142) + 8), 56);
                                                                    {
                                                                        {
                                                                            {
                                                                                {
                                                                                    uint8_t t604 = (uint8_t)(((((uint8_t *)&F.l77) + 40))[4] != 0);
                                                                                    if (t604) {
                                                                                        goto gm_lb113;
                                                                                    }
                                                                                    gm_l143 = ((uint8_t)0);
                                                                                    goto gm_lb112;
                                                                                }
gm_lb113:;
                                                                                {
                                                                                    gm_l143 = ((uint8_t)1);
                                                                                    goto gm_lb112;
                                                                                }
gm_lb114:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 188, 20);
                                                                            }
gm_lb112:;
                                                                            uint8_t t605 = gm_l143;
                                                                            if (!t605) {
                                                                                goto gm_lb111;
                                                                            }
                                                                            void * t606 = F.l0;
                                                                            void * t607 = GM_LD(void *, ((uint8_t *)t606));
                                                                            void * t608 = (void *)((uint8_t *)&F.l5);
                                                                            uint64_t t609 = gm_l76;
                                                                            uint8_t t610 = gm_f_inferable_param_f80lrdi(t607, t608, t609);
                                                                            if (!t610) {
                                                                                goto gm_lb111;
                                                                            }
                                                                            gm_b16_8 t611 = GM_LD(gm_b16_8, ((uint8_t *)&F.l77));
                                                                            gm_b16_8 t612 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                                            uint8_t t613 = 0;
                                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t612) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t612))) + i * 16, ((uint8_t *)&t611))) { t613 = 1; break; }
                                                                            uint8_t t614 = (uint8_t)(!t613);
                                                                            if (!t614) {
                                                                                goto gm_lb111;
                                                                            }
                                                                            {
                                                                                void * t615 = F.l0;
                                                                                void * t616 = gm_l67;
                                                                                gm_tl874t2atnlh3 t617 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t616) + 72));
                                                                                gm_b16_8 t618 = GM_LD(gm_b16_8, ((uint8_t *)&F.l68));
                                                                                gm_b16_8 t619 = GM_LD(gm_b16_8, ((uint8_t *)&F.l77));
                                                                                void * t620 = F.l0;
                                                                                void * t621 = gm_l67;
                                                                                gm_tl874t2atnlh3 t622 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t621) + 72));
                                                                                gm_b16_8 t623 = gm_f_span_text_sv6qv18(t620, GM_CONV(gm_cseahvg8v7p0vs, t622));
                                                                                gm_tfeab279c16rr t624;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t624 + 0), t618);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t624 + 16), t619);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t624 + 32), t623);
                                                                                gm_f_format_s1gurul((void *)&gm_l144, (void *)NULL, cx, NULL, &t624);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll594;
                                                                                }
                                                                                uint8_t t625 = (uint8_t)!((((uint8_t *)&gm_l144))[0] != 0);
                                                                                if (!t625) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l144) + 8, gm_srcrorgjlg51brd, 189, 38);
                                                                                gm_b16_8 t626 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l144) + 8));
                                                                                gm_b16_8 t627 = GM_LD(gm_b16_8, ((uint8_t *)&t626));
                                                                                gm_b0_1 t628 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t615, t617, t627);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll594;
                                                                                }
                                                                            }
                                                                            void * t629 = F.l0;
                                                                            void * t630 = GM_LD(void *, ((uint8_t *)t629));
                                                                            gm_tl874t2atnlh3 t631 = gm_l4;
                                                                            void * t632 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t630, t631);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll594;
                                                                            }
                                                                            F.ret = t632;
                                                                            goto gm_fret;
                                                                        }
gm_lb111:;
                                                                    }
gm_lb110:;
                                                                    goto gm_lb108;
                                                                }
gm_lb109:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 187, 13);
                                                            }
gm_lb108:;
                                                        }
gm_lb107:;
                                                        uint64_t t633 = gm_l75;
                                                        uint64_t r634; bool o635 = __builtin_add_overflow(t633, ((uint64_t)1ULL), &r634);
                                                        uint64_t t636 = r634;
                                                        gm_l75 = t636;
                                                    }
                                                }
                                                goto gm_ls637;
gm_ll594:;
                                                if (gm_unw.frame == &F.h && gm_unw.label == 11) {
                                                    if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb105; }
                                                    if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb107; }
                                                }
                                                goto gm_ll490;
gm_ls637:;
gm_lb105:;
                                                goto gm_lb97;
                                            }
gm_lb98:;
                                        }
gm_lb97:;
                                    }
                                    {
                                        {
                                            {
                                                {
                                                    void * t638 = gm_l67;
                                                    uint8_t t639 = GM_LD(uint8_t, ((((uint8_t *)t638) + 8) + 0));
                                                    uint8_t t640 = (uint8_t)((t639 == ((uint8_t)5ULL)));
                                                    if (!t640) {
                                                        goto gm_lb116;
                                                    }
                                                }
                                                uint8_t t641 = F.l73;
                                                uint8_t t642 = (uint8_t)!t641;
                                                if (!t642) {
                                                    goto gm_lb116;
                                                }
                                                void * t643 = GM_LD(void *, ((uint8_t *)&F.l33));
                                                uint64_t t644 = GM_LD(uint64_t, (((uint8_t *)&F.l33) + 8));
                                                uint64_t t645 = gm_l66;
                                                if ((uintptr_t)t645 >= (uintptr_t)(t644)) gm_trap_index((uintptr_t)t645, t644, gm_srcrorgjlg51brd, 196, 13);
                                                void * t646 = F.l0;
                                                void * t647 = gm_l67;
                                                gm_t88rcucg1b7uk t648 = gm_l71;
                                                void * t649 = gm_f_arg_value_gavegdu((void *)NULL, cx, NULL, t646, t647, t648);
                                                if (gm_unw.kind) {
                                                    goto gm_ll490;
                                                }
                                                GM_ST(void *, (((uint8_t *)t643) + (uintptr_t)t645 * 8), t649);
                                                goto gm_lb85;
                                            }
gm_lb116:;
                                        }
gm_lb115:;
                                        void * t650 = F.l0;
                                        void * t651 = gm_l67;
                                        gm_t88rcucg1b7uk t652 = gm_l71;
                                        gm_f_iterator_arg_r0if28f((void *)&F.l78, (void *)NULL, cx, NULL, t650, t651, t652);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        void * t653 = F.l0;
                                        uint64_t t654 = GM_LD(uint64_t, ((((uint8_t *)t653) + 1224) + 8));
                                        uint8_t t655 = (t654 > ((uint64_t)0ULL));
                                        if (t655) {
                                            {
                                                void * t656 = (void *)((uint8_t *)&F.l51);
                                                uint64_t t657 = gm_l66;
                                                void * t658 = F.l0;
                                                gm_b16_8 t659 = GM_LD(gm_b16_8, (((uint8_t *)t658) + 1224));
                                                gm_tf1bjg81u0glv t660;
                                                GM_ST(uint64_t, ((uint8_t *)&t660 + 0), t657);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t660 + 8), t659);
                                                gm_tftb1odc739t5 t661 = gm_f_push_14olj4s(t656, &t660);
                                                gm_l145 = t661;
                                            }
                                            uint8_t t662 = (uint8_t)!((((uint8_t *)&gm_l145))[0] != 0);
                                            if (!t662) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l145) + 1, gm_srcrorgjlg51brd, 201, 13);
                                            {
                                                void * t663 = F.l0;
                                                gm_trqfvmjtt4sij t664;
                                                gm_f_list_ir0h3tc_2((void *)&t664, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_ll490;
                                                }
                                                GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t663) + 1224), t664);
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t665 = (uint8_t)((((uint8_t *)&F.l78))[88] != 0);
                                                if (!t665) {
                                                    goto gm_lb118;
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l79), ((uint8_t *)&F.l78), 88);
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l80), ((uint8_t *)&F.l79), 88);
                                                }
                                                goto gm_lb117;
                                            }
gm_lb118:;
                                            void * t666 = gm_l67;
                                            memmove(((uint8_t *)&F.l80), ((uint8_t *)t666), 88);
                                        }
gm_lb117:;
                                        void * t667 = F.l0;
                                        void * t668 = F.l0;
                                        void * t669 = GM_LD(void *, ((uint8_t *)t668));
                                        void * t670 = (void *)((uint8_t *)&F.l80);
                                        gm_t88rcucg1b7uk t671 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                        uint8_t t672 = gm_f_is_const_ref_arg_s0f37he((void *)NULL, cx, NULL, t669, t670, t671);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        GM_ST(uint8_t, (((uint8_t *)t667) + 536), t672);
                                    }
                                    {
                                        void * t673 = F.l0;
                                        void * t674 = (void *)((uint8_t *)&F.l80);
                                        uint8_t t675 = F.l73;
                                        uint8_t t676 = (uint8_t)!t675;
                                        if (t676) {
                                            gm_l147 = ((uint8_t)1);
                                        } else {
                                            uint8_t t677 = gm_l72;
                                            gm_l147 = t677;
                                        }
                                        uint8_t t678 = gm_l147;
                                        if (t678) {
                                            gm_t88rcucg1b7uk t679 = gm_l71;
                                            gm_tkn42u7na3t81 t680;
                                            GM_ST(uint8_t, (uint8_t *)&t680 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t680 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t680), t679);
                                            ((uint8_t *)&t680)[4] = 1;
                                            gm_l146 = t680;
                                        } else {
                                            gm_tkn42u7na3t81 t681;
                                            memset(&t681, 0, sizeof t681);
                                            gm_l146 = t681;
                                        }
                                        gm_tkn42u7na3t81 t682 = gm_l146;
                                        void * t683 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t673, t674, t682);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        gm_l81 = t683;
                                        void * t684 = F.l0;
                                        GM_ST(uint8_t, (((uint8_t *)t684) + 536), ((uint8_t)0));
                                        {
                                            {
                                                uint8_t t685 = F.l73;
                                                if (!t685) {
                                                    goto gm_lb120;
                                                }
                                                uint8_t t686 = gm_l72;
                                                uint8_t t687 = (uint8_t)!t686;
                                                if (!t687) {
                                                    goto gm_lb120;
                                                }
                                                void * t688 = F.l0;
                                                void * t689 = (void *)((uint8_t *)&F.l80);
                                                void * t690 = gm_l81;
                                                gm_b0_1 t691 = gm_f_no_inference_from_fn_klvrs5n((void *)NULL, cx, NULL, t688, t689, t690);
                                                if (gm_unw.kind) {
                                                    goto gm_ll490;
                                                }
                                                goto gm_lb119;
                                            }
gm_lb120:;
                                        }
gm_lb119:;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t692 = (uint8_t)((((uint8_t *)&F.l78))[88] != 0);
                                                        if (t692) {
                                                            goto gm_lb124;
                                                        }
                                                        gm_l148 = ((uint8_t)1);
                                                        goto gm_lb123;
                                                    }
gm_lb124:;
                                                    {
                                                        gm_l148 = ((uint8_t)0);
                                                        goto gm_lb123;
                                                    }
gm_lb125:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 209, 12);
                                                }
gm_lb123:;
                                                uint8_t t693 = gm_l148;
                                                if (!t693) {
                                                    goto gm_lb122;
                                                }
                                                void * t694 = F.l0;
                                                void * t695 = (void *)((uint8_t *)&F.l80);
                                                void * t696 = gm_l81;
                                                gm_t88rcucg1b7uk t697 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                                uint8_t t698 = gm_f_iterator_call_as_value_00i5mch((void *)NULL, cx, NULL, t694, t695, t696, t697);
                                                if (gm_unw.kind) {
                                                    goto gm_ll490;
                                                }
                                                if (!t698) {
                                                    goto gm_lb122;
                                                }
                                                void * t699 = F.l0;
                                                void * t700 = GM_LD(void *, ((uint8_t *)t699));
                                                gm_tl874t2atnlh3 t701 = gm_l4;
                                                void * t702 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t700, t701);
                                                if (gm_unw.kind) {
                                                    goto gm_ll490;
                                                }
                                                F.ret = t702;
                                                goto gm_fret;
                                            }
gm_lb122:;
                                        }
gm_lb121:;
                                        void * t703 = F.l0;
                                        void * t704 = gm_l81;
                                        gm_t88rcucg1b7uk t705 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                        void * t706 = gm_f_array_as_slice_gvflfg2((void *)NULL, cx, NULL, t703, t704, t705);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        gm_l81 = t706;
                                    }
                                    {
                                        {
                                            {
                                                {
                                                    void * t707 = gm_l6;
                                                    gm_t88rcucg1b7uk t708 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                                    gm_f_kind_jcnt4hm((void *)&gm_l150, t707, GM_CONV(gm_csguankko4lmhd, t708));
                                                }
                                                {
                                                    {
                                                        uint8_t t709 = GM_LD(uint8_t, (((uint8_t *)&gm_l150) + 0));
                                                        uint8_t t710 = (uint8_t)(t709 == ((uint8_t)10ULL));
                                                        if (!t710) {
                                                            goto gm_lb129;
                                                        }
                                                        gm_l149 = ((uint8_t)1);
                                                        goto gm_lb128;
                                                    }
gm_lb129:;
                                                    {
                                                        gm_l149 = ((uint8_t)0);
                                                        goto gm_lb128;
                                                    }
gm_lb130:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 212, 12);
                                                }
gm_lb128:;
                                                uint8_t t711 = gm_l149;
                                                if (!t711) {
                                                    goto gm_lb127;
                                                }
                                                {
                                                    void * t712 = gm_l6;
                                                    void * t713 = F.l0;
                                                    void * t714 = (void *)(((uint8_t *)t713) + 96);
                                                    void * t715 = F.l0;
                                                    void * t716 = GM_LD(void *, ((uint8_t *)t715));
                                                    void * t717 = gm_l81;
                                                    gm_t88rcucg1b7uk t718 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t717));
                                                    gm_t88rcucg1b7uk t719 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t714, t716, t718);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll490;
                                                    }
                                                    gm_f_kind_jcnt4hm((void *)&gm_l152, t712, GM_CONV(gm_csguankko4lmhd, t719));
                                                }
                                                {
                                                    {
                                                        uint8_t t720 = GM_LD(uint8_t, (((uint8_t *)&gm_l152) + 0));
                                                        uint8_t t721 = (uint8_t)(t720 == ((uint8_t)17ULL));
                                                        if (!t721) {
                                                            goto gm_lb132;
                                                        }
                                                        gm_l151 = ((uint8_t)1);
                                                        goto gm_lb131;
                                                    }
gm_lb132:;
                                                    {
                                                        uint8_t t722 = GM_LD(uint8_t, (((uint8_t *)&gm_l152) + 0));
                                                        uint8_t t723 = (uint8_t)(t722 == ((uint8_t)8ULL));
                                                        if (!t723) {
                                                            goto gm_lb133;
                                                        }
                                                        gm_l151 = ((uint8_t)1);
                                                        goto gm_lb131;
                                                    }
gm_lb133:;
                                                    {
                                                        gm_l151 = ((uint8_t)0);
                                                        goto gm_lb131;
                                                    }
gm_lb134:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 212, 44);
                                                }
gm_lb131:;
                                                uint8_t t724 = gm_l151;
                                                if (!t724) {
                                                    goto gm_lb127;
                                                }
                                                {
                                                    {
                                                        void * t725 = F.l0;
                                                        void * t726 = gm_l81;
                                                        void * t727 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t725, t726);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll490;
                                                        }
                                                        gm_l153 = t727;
                                                        uint8_t t728 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l153)) != 0);
                                                        if (!t728) {
                                                            goto gm_lb136;
                                                        }
                                                        void * t729 = GM_LD(void *, ((uint8_t *)&gm_l153));
                                                        gm_l82 = t729;
                                                        void * t730 = gm_l82;
                                                        gm_l81 = t730;
                                                        goto gm_lb135;
                                                    }
gm_lb136:;
                                                }
gm_lb135:;
                                                goto gm_lb126;
                                            }
gm_lb127:;
                                        }
gm_lb126:;
                                        F.l83 = ((uint8_t)0);
                                        void * t731 = F.l0;
                                        void * t732 = GM_LD(void *, ((uint8_t *)t731));
                                        gm_t88rcucg1b7uk t733 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                        gm_closure t734 = ((gm_closure){(void *)gm_f_fn_6gbbefs, (void *)&F.h, cx});
                                        gm_f_walk_v858co7(t732, GM_CONV(gm_csguankko4lmhd, t733), t734);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t735 = GM_LD(uint64_t, (((uint8_t *)&F.l59) + 8));
                                                uint8_t t736 = (t735 > ((uint64_t)0ULL));
                                                if (!t736) {
                                                    goto gm_lb138;
                                                }
                                                uint8_t t737 = F.l83;
                                                uint8_t t738 = (uint8_t)!t737;
                                                if (!t738) {
                                                    goto gm_lb138;
                                                }
                                                void * t739 = gm_l6;
                                                gm_t88rcucg1b7uk t740 = gm_l71;
                                                uint8_t t741 = gm_f_has_param_u9t0efs(t739, GM_CONV(gm_csguankko4lmhd, t740));
                                                uint8_t t742 = (uint8_t)!t741;
                                                if (!t742) {
                                                    goto gm_lb138;
                                                }
                                                void * t743 = GM_LD(void *, ((uint8_t *)&F.l33));
                                                uint64_t t744 = GM_LD(uint64_t, (((uint8_t *)&F.l33) + 8));
                                                uint64_t t745 = gm_l66;
                                                if ((uintptr_t)t745 >= (uintptr_t)(t744)) gm_trap_index((uintptr_t)t745, t744, gm_srcrorgjlg51brd, 221, 13);
                                                void * t746 = gm_l81;
                                                GM_ST(void *, (((uint8_t *)t743) + (uintptr_t)t745 * 8), t746);
                                                goto gm_lb85;
                                            }
gm_lb138:;
                                        }
gm_lb137:;
                                        void * t747 = F.l0;
                                        void * t748 = (void *)(((uint8_t *)t747) + 96);
                                        void * t749 = F.l0;
                                        void * t750 = GM_LD(void *, ((uint8_t *)t749));
                                        void * t751 = gm_l81;
                                        gm_t88rcucg1b7uk t752 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t751));
                                        gm_t88rcucg1b7uk t753 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t748, t750, t752);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        gm_l84 = t753;
                                        void * t754 = gm_l6;
                                        gm_t88rcucg1b7uk t755 = gm_l84;
                                        uint8_t t756 = gm_f_has_infer_3o82a0b(t754, GM_CONV(gm_csguankko4lmhd, t755));
                                        if (t756) {
                                            void * t757 = (void *)((uint8_t *)&F.l31);
                                            gm_t88rcucg1b7uk t758 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                            void * t759 = gm_l81;
                                            gm_t88rcucg1b7uk t760 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t759));
                                            void * t761 = gm_l81;
                                            gm_tl874t2atnlh3 t762 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t761) + 72));
                                            gm_thsh8t5u55gps t763;
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t763 + 0), t758);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t763 + 4), t760);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t763 + 8), t762);
                                            gm_tftb1odc739t5 t764 = gm_f_push_cl1fihl(t757, &t763);
                                            gm_l154 = t764;
                                            uint8_t t765 = (uint8_t)!((((uint8_t *)&gm_l154))[0] != 0);
                                            if (!t765) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l154) + 1, gm_srcrorgjlg51brd, 225, 31);
                                        }
                                        gm_trqfvmjtt4sij t766;
                                        gm_f_list_oalq03d((void *)&t766, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        F.l85 = t766;
                                        void * t767 = F.l0;
                                        void * t768 = GM_LD(void *, ((uint8_t *)t767));
                                        gm_t88rcucg1b7uk t769 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l68) + 16));
                                        gm_t88rcucg1b7uk t770 = gm_l84;
                                        void * t771 = (void *)((uint8_t *)&F.l85);
                                        gm_b0_1 t772 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t768, t769, t770, t771);
                                        if (gm_unw.kind) {
                                            goto gm_ll490;
                                        }
                                        gm_b16_8 t773 = GM_LD(gm_b16_8, ((uint8_t *)&F.l85));
                                        gm_l86 = t773;
                                        gm_l87 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t775 = gm_l87;
                                                uint64_t t776 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                                                uint8_t t777 = (t775 < t776);
                                                if (!t777) {
                                                    goto gm_lb139;
                                                }
                                                {
                                                    void * t778 = GM_LD(void *, ((uint8_t *)&gm_l86));
                                                    uint64_t t779 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                                                    uint64_t t780 = gm_l87;
                                                    {
                                                        {
                                                            gm_tplpbqf3duvn3 t781 = GM_LD(gm_tplpbqf3duvn3, (((uint8_t *)t778) + (uintptr_t)t780 * 8));
                                                            gm_l88 = t781;
                                                            gm_b16_8 t782 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                                            gm_b16_8 t783 = GM_LD(gm_b16_8, ((uint8_t *)&t782));
                                                            uint32_t t784 = GM_LD(uint32_t, ((uint8_t *)&gm_l88));
                                                            gm_tkn42u7na3t81 t785 = gm_f_bound_to_5c11t0h(t783, t784);
                                                            gm_l155 = t785;
                                                            uint8_t t786 = (uint8_t)((((uint8_t *)&gm_l155))[4] != 0);
                                                            if (t786) {
                                                                gm_t88rcucg1b7uk t787 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l155));
                                                                gm_l89 = t787;
                                                            } else {
                                                                void * t788 = (void *)((uint8_t *)&F.l30);
                                                                gm_tplpbqf3duvn3 t789 = gm_l88;
                                                                gm_tftb1odc739t5 t790 = gm_f_push_h69n5fi(t788, GM_CONV(gm_cs7e9ppsd384bj, t789));
                                                                gm_l156 = t790;
                                                                uint8_t t791 = (uint8_t)!((((uint8_t *)&gm_l156))[0] != 0);
                                                                if (!t791) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l156) + 1, gm_srcrorgjlg51brd, 230, 17);
                                                                goto gm_lb141;
                                                            }
                                                            gm_t88rcucg1b7uk t792 = gm_l89;
                                                            gm_t88rcucg1b7uk t793 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l88) + 4));
                                                            uint8_t t794 = (gm_eq9m6mvtmgde(((uint8_t *)&t792), ((uint8_t *)&t793)));
                                                            if (t794) {
                                                                gm_l158 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t795 = gm_l25;
                                                                gm_l158 = t795;
                                                            }
                                                            uint8_t t796 = gm_l158;
                                                            if (t796) {
                                                                gm_l157 = ((uint8_t)1);
                                                            } else {
                                                                void * t797 = F.l0;
                                                                void * t798 = GM_LD(void *, ((uint8_t *)t797));
                                                                gm_t88rcucg1b7uk t799 = gm_l89;
                                                                gm_t88rcucg1b7uk t800 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l88) + 4));
                                                                uint8_t t801 = gm_f_same_int_value_ngrqsok((void *)NULL, cx, NULL, t798, t799, t800);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll774;
                                                                }
                                                                gm_l157 = t801;
                                                            }
                                                            uint8_t t802 = gm_l157;
                                                            if (t802) {
                                                                goto gm_lb141;
                                                            }
                                                            gm_l32 = ((uint8_t)1);
                                                            {
                                                                void * t803 = F.l0;
                                                                void * t804 = gm_l67;
                                                                gm_tl874t2atnlh3 t805 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t804) + 72));
                                                                void * t806 = gm_l6;
                                                                uint32_t t807 = GM_LD(uint32_t, ((uint8_t *)&gm_l88));
                                                                gm_b16_8 t808 = gm_f_param_name_rbnop5l(t806, t807);
                                                                void * t809 = F.l0;
                                                                gm_t88rcucg1b7uk t810 = gm_l89;
                                                                gm_b16_8 t811 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t809, t810);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll774;
                                                                }
                                                                void * t812 = F.l0;
                                                                gm_t88rcucg1b7uk t813 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l88) + 4));
                                                                gm_b16_8 t814 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t812, t813);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll774;
                                                                }
                                                                gm_tfeab279c16rr t815;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t815 + 0), t808);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t815 + 16), t811);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t815 + 32), t814);
                                                                gm_f_format_7u7i1da((void *)&gm_l159, (void *)NULL, cx, NULL, &t815);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll774;
                                                                }
                                                                uint8_t t816 = (uint8_t)!((((uint8_t *)&gm_l159))[0] != 0);
                                                                if (!t816) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l159) + 8, gm_srcrorgjlg51brd, 235, 30);
                                                                gm_b16_8 t817 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l159) + 8));
                                                                gm_b16_8 t818 = GM_LD(gm_b16_8, ((uint8_t *)&t817));
                                                                gm_b0_1 t819 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t803, t805, t818);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll774;
                                                                }
                                                            }
                                                            goto gm_lb142;
                                                        }
gm_lb143:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 228, 9);
                                                    }
gm_lb142:;
                                                }
gm_lb141:;
                                                uint64_t t820 = gm_l87;
                                                uint64_t r821; bool o822 = __builtin_add_overflow(t820, ((uint64_t)1ULL), &r821);
                                                uint64_t t823 = r821;
                                                gm_l87 = t823;
                                            }
                                        }
                                        goto gm_ls824;
gm_ll774:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 12) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb139; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb141; }
                                        }
                                        goto gm_ll490;
gm_ls824:;
gm_lb139:;
                                    }
                                    {
                                        void * t825 = GM_LD(void *, ((uint8_t *)&F.l33));
                                        uint64_t t826 = GM_LD(uint64_t, (((uint8_t *)&F.l33) + 8));
                                        uint64_t t827 = gm_l66;
                                        if ((uintptr_t)t827 >= (uintptr_t)(t826)) gm_trap_index((uintptr_t)t827, t826, gm_srcrorgjlg51brd, 237, 9);
                                        void * t828 = gm_l81;
                                        GM_ST(void *, (((uint8_t *)t825) + (uintptr_t)t827 * 8), t828);
                                        goto gm_lb86;
                                    }
                                }
gm_lb87:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 158, 5);
                            }
                        }
gm_lb86:;
                    }
gm_lb85:;
                }
                {
                    uint64_t t829 = gm_l64;
                    uint64_t r830; bool o831 = __builtin_add_overflow(t829, ((uint64_t)1ULL), &r830);
                    uint64_t t832 = r830;
                    gm_l64 = t832;
                }
            }
        }
        goto gm_ls833;
gm_ll490:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb83; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb85; }
        }
        goto gm_lad;
gm_ls833:;
gm_lb83:;
    }
    {
        uint8_t t834 = gm_l32;
        if (t834) {
            void * t835 = F.l0;
            void * t836 = GM_LD(void *, ((uint8_t *)t835));
            gm_tl874t2atnlh3 t837 = gm_l4;
            void * t838 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t836, t837);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t838;
            goto gm_fret;
        }
        void * t839 = F.l0;
        void * t840 = (void *)((uint8_t *)&F.l5);
        void * t841 = (void *)((uint8_t *)&F.l30);
        gm_b16_8 t842 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
        gm_b16_8 t843 = GM_LD(gm_b16_8, ((uint8_t *)&t842));
        gm_b0_1 t844 = gm_f_bind_literal_fallbacks_r2021qp((void *)NULL, cx, NULL, t839, t840, t841, t843);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t845 = F.l0;
        void * t846 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t847 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
        gm_b16_8 t848 = GM_LD(gm_b16_8, ((uint8_t *)&t847));
        void * t849 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t850 = gm_f_bind_unit_defaults_htn8poj((void *)NULL, cx, NULL, t845, t846, t848, t849);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t851 = F.l0;
        void * t852 = (void *)((uint8_t *)&F.l5);
        void * t853 = (void *)((uint8_t *)&F.l30);
        gm_b0_1 t854 = gm_f_bind_available_effects_uav06po((void *)NULL, cx, NULL, t851, t852, t853);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t855 = F.l0;
        void * t856 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t857 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
        gm_b16_8 t858 = GM_LD(gm_b16_8, ((uint8_t *)&t857));
        gm_b16_8 t859 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
        gm_b16_8 t860 = GM_LD(gm_b16_8, ((uint8_t *)&t859));
        gm_tl874t2atnlh3 t861 = gm_l4;
        gm_f_generic_type_args_mj9hh1l((void *)&gm_l160, (void *)NULL, cx, NULL, t855, t856, t858, t860, t861);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t862 = (uint8_t)((((uint8_t *)&gm_l160))[16] != 0);
        if (t862) {
            gm_b16_8 t863 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l160));
            gm_l90 = t863;
        } else {
            void * t864 = F.l0;
            void * t865 = GM_LD(void *, ((uint8_t *)t864));
            gm_tl874t2atnlh3 t866 = gm_l4;
            void * t867 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t865, t866);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t867;
            goto gm_fret;
        }
        void * t868 = F.l0;
        void * t869 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t870 = gm_l90;
        gm_b16_8 t871 = GM_LD(gm_b16_8, ((uint8_t *)&t870));
        gm_tl874t2atnlh3 t872 = gm_l4;
        uint8_t t873 = gm_f_check_generic_constraint_6138rrh((void *)NULL, cx, NULL, t868, t869, t871, t872);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t874 = (uint8_t)!t873;
        if (t874) {
            void * t875 = F.l0;
            void * t876 = GM_LD(void *, ((uint8_t *)t875));
            gm_tl874t2atnlh3 t877 = gm_l4;
            void * t878 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t876, t877);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t878;
            goto gm_fret;
        }
        uint8_t t879 = gm_l19;
        if (t879) {
            void * t880 = F.l0;
            void * t881 = F.l0;
            void * t882 = GM_LD(void *, ((uint8_t *)t881));
            uint32_t t883 = gm_l1;
            gm_b16_8 t884 = gm_l90;
            gm_b16_8 t885 = GM_LD(gm_b16_8, ((uint8_t *)&t884));
            gm_tl874t2atnlh3 t886 = gm_l4;
            uint32_t t887 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t882, t883, t885, t886);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tl874t2atnlh3 t888 = gm_l4;
            void * t889 = gm_f_fn_ref_aqs2fl4((void *)NULL, cx, NULL, t880, t887, t888);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t889;
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t890;
        gm_f_list_oalq03d((void *)&t890, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l91 = t890;
        gm_b16_8 t891 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 80));
        gm_b16_8 t892 = GM_LD(gm_b16_8, ((uint8_t *)&t891));
        gm_l92 = t892;
        gm_l93 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t894 = gm_l93;
                uint64_t t895 = GM_LD(uint64_t, (((uint8_t *)&gm_l92) + 8));
                uint8_t t896 = (t894 < t895);
                if (!t896) {
                    goto gm_lb144;
                }
                {
                    uint64_t t897 = gm_l93;
                    void * t898 = GM_LD(void *, ((uint8_t *)&gm_l92));
                    uint64_t t899 = GM_LD(uint64_t, (((uint8_t *)&gm_l92) + 8));
                    uint64_t t900 = gm_l93;
                    uint32_t t901 = GM_LD(uint32_t, (((uint8_t *)t898) + (uintptr_t)t900 * 4));
                    gm_tn68el8d14vku t902;
                    GM_ST(uint32_t, (uint8_t *)&t902 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t902 + 0), t897);
                    GM_ST(uint32_t, ((uint8_t *)&t902 + 8), t901);
                    gm_l161 = t902;
                    {
                        {
                            uint64_t t903 = GM_LD(uint64_t, ((uint8_t *)&gm_l161));
                            gm_l94 = t903;
                            uint32_t t904 = GM_LD(uint32_t, (((uint8_t *)&gm_l161) + 8));
                            gm_l95 = t904;
                            void * t905 = (void *)((uint8_t *)&F.l91);
                            uint32_t t906 = gm_l95;
                            void * t907 = GM_LD(void *, ((uint8_t *)&gm_l90));
                            uint64_t t908 = GM_LD(uint64_t, (((uint8_t *)&gm_l90) + 8));
                            uint64_t t909 = gm_l94;
                            if ((uintptr_t)t909 >= (uintptr_t)(t908)) gm_trap_index((uintptr_t)t909, t908, gm_srcrorgjlg51brd, 247, 72);
                            gm_t88rcucg1b7uk t910 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t907) + (uintptr_t)t909 * 4));
                            gm_tplpbqf3duvn3 t911;
                            GM_ST(uint32_t, ((uint8_t *)&t911 + 0), t906);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t911 + 4), t910);
                            gm_tftb1odc739t5 t912 = gm_f_push_h69n5fi(t905, GM_CONV(gm_cs7e9ppsd384bj, t911));
                            gm_l162 = t912;
                            uint8_t t913 = (uint8_t)!((((uint8_t *)&gm_l162))[0] != 0);
                            if (!t913) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l162) + 1, gm_srcrorgjlg51brd, 247, 43);
                            goto gm_lb147;
                        }
gm_lb148:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 247, 5);
                    }
gm_lb147:;
                }
gm_lb146:;
                uint64_t t914 = gm_l93;
                uint64_t r915; bool o916 = __builtin_add_overflow(t914, ((uint64_t)1ULL), &r915);
                uint64_t t917 = r915;
                gm_l93 = t917;
            }
        }
gm_lb144:;
        gm_trqfvmjtt4sij t918;
        gm_f_list_5dhgg4i((void *)&t918, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l96 = t918;
        {
            {
                uint8_t t919 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                if (!t919) {
                    goto gm_lb150;
                }
                uint64_t t920 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                gm_l97 = t920;
                void * t921 = (void *)((uint8_t *)&F.l96);
                uint64_t t922 = gm_l97;
                gm_tftb1odc739t5 t923 = gm_f_push_ucgmlo2(t921, t922);
                gm_l163 = t923;
                uint8_t t924 = (uint8_t)!((((uint8_t *)&gm_l163))[0] != 0);
                if (!t924) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l163) + 1, gm_srcrorgjlg51brd, 250, 26);
                goto gm_lb149;
            }
gm_lb150:;
        }
gm_lb149:;
        gm_b16_8 t925 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
        gm_l98 = t925;
        gm_l99 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t927 = gm_l99;
                uint64_t t928 = GM_LD(uint64_t, (((uint8_t *)&gm_l98) + 8));
                uint8_t t929 = (t927 < t928);
                if (!t929) {
                    goto gm_lb151;
                }
                {
                    void * t930 = GM_LD(void *, ((uint8_t *)&gm_l98));
                    uint64_t t931 = GM_LD(uint64_t, (((uint8_t *)&gm_l98) + 8));
                    uint64_t t932 = gm_l99;
                    {
                        {
                            memmove(((uint8_t *)&F.l100), (((uint8_t *)t930) + (uintptr_t)t932 * 104), 104);
                            {
                                {
                                    void * t933 = GM_LD(void *, (((uint8_t *)&F.l5) + 40));
                                    uint64_t t934 = GM_LD(uint64_t, ((((uint8_t *)&F.l5) + 40) + 8));
                                    uint64_t t935 = GM_LD(uint64_t, ((uint8_t *)&F.l100));
                                    if ((uintptr_t)t935 >= (uintptr_t)(t934)) gm_trap_index((uintptr_t)t935, t934, gm_srcrorgjlg51brd, 252, 12);
                                    {
                                        {
                                            uint8_t t936 = (uint8_t)((((((uint8_t *)t933) + (uintptr_t)t935 * 56) + 40))[4] != 0);
                                            if (t936) {
                                                goto gm_lb159;
                                            }
                                            gm_l164 = ((uint8_t)1);
                                            goto gm_lb158;
                                        }
gm_lb159:;
                                        {
                                            gm_l164 = ((uint8_t)0);
                                            goto gm_lb158;
                                        }
gm_lb160:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 252, 12);
                                    }
gm_lb158:;
                                    uint8_t t937 = gm_l164;
                                    if (!t937) {
                                        goto gm_lb157;
                                    }
                                    void * t938 = GM_LD(void *, ((uint8_t *)&F.l33));
                                    uint64_t t939 = GM_LD(uint64_t, (((uint8_t *)&F.l33) + 8));
                                    uint64_t t940 = GM_LD(uint64_t, ((uint8_t *)&F.l100));
                                    if ((uintptr_t)t940 >= (uintptr_t)(t939)) gm_trap_index((uintptr_t)t940, t939, gm_srcrorgjlg51brd, 252, 54);
                                    {
                                        {
                                            uint8_t t941 = (uint8_t)(GM_LD(void *, (((uint8_t *)t938) + (uintptr_t)t940 * 8)) != 0);
                                            if (t941) {
                                                goto gm_lb162;
                                            }
                                            gm_l165 = ((uint8_t)0);
                                            goto gm_lb161;
                                        }
gm_lb162:;
                                        {
                                            gm_l165 = ((uint8_t)1);
                                            goto gm_lb161;
                                        }
gm_lb163:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 252, 54);
                                    }
gm_lb161:;
                                    uint8_t t942 = gm_l165;
                                    if (!t942) {
                                        goto gm_lb157;
                                    }
                                    void * t943 = (void *)((uint8_t *)&F.l96);
                                    uint64_t t944 = GM_LD(uint64_t, ((uint8_t *)&F.l100));
                                    gm_tftb1odc739t5 t945 = gm_f_push_ucgmlo2(t943, t944);
                                    gm_l166 = t945;
                                    uint8_t t946 = (uint8_t)!((((uint8_t *)&gm_l166))[0] != 0);
                                    if (!t946) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l166) + 1, gm_srcrorgjlg51brd, 252, 86);
                                    goto gm_lb156;
                                }
gm_lb157:;
                            }
gm_lb156:;
                            goto gm_lb154;
                        }
gm_lb155:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 251, 5);
                    }
gm_lb154:;
                }
gm_lb153:;
                uint64_t t947 = gm_l99;
                uint64_t r948; bool o949 = __builtin_add_overflow(t947, ((uint64_t)1ULL), &r948);
                uint64_t t950 = r948;
                gm_l99 = t950;
            }
        }
gm_lb151:;
    }
    {
        void * t951 = F.l0;
        void * t952 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t953 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
        gm_b16_8 t954 = GM_LD(gm_b16_8, ((uint8_t *)&t953));
        gm_b16_8 t955 = GM_LD(gm_b16_8, ((uint8_t *)&F.l91));
        gm_b16_8 t956 = GM_LD(gm_b16_8, ((uint8_t *)&t955));
        gm_tl874t2atnlh3 t957 = gm_l4;
        gm_td7pkamr64l0c t958;
        gm_f_coerce_generic_args_9ald24q((void *)&t958, (void *)NULL, cx, NULL, t951, t952, t954, t956, t957);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l101 = t958;
        void * t959 = (void *)((uint8_t *)&F.l101);
        gm_l102 = t959;
        memmove(((uint8_t *)&F.l103), (((uint8_t *)&F.l101) + 40), 40);
        void * t960 = F.l0;
        void * t961 = GM_LD(void *, ((uint8_t *)t960));
        void * t962 = (void *)(((uint8_t *)&F.l5) + 64);
        gm_b16_8 t963 = GM_LD(gm_b16_8, ((uint8_t *)&F.l91));
        gm_b16_8 t964 = GM_LD(gm_b16_8, ((uint8_t *)&t963));
        gm_tnpifv20irnph t965 = gm_f_subst_effects_jnlbu5m((void *)NULL, cx, NULL, t961, t962, t964);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l104 = t965;
        void * t966 = F.l0;
        void * t967 = (void *)((uint8_t *)&gm_l104);
        gm_tl874t2atnlh3 t968 = gm_l4;
        gm_b0_1 t969 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t966, t967, t968);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t970 = F.l0;
        void * t971 = gm_l102;
        gm_b16_8 t972 = GM_LD(gm_b16_8, ((uint8_t *)&F.l103));
        gm_b16_8 t973 = GM_LD(gm_b16_8, ((uint8_t *)&t972));
        gm_b16_8 t974 = GM_LD(gm_b16_8, ((uint8_t *)&F.l96));
        void * t975 = (void *)((uint8_t *)&F.l51);
        gm_b16_8 t976 = GM_LD(gm_b16_8, ((uint8_t *)&F.l47));
        gm_b16_8 t977 = GM_LD(gm_b16_8, ((uint8_t *)&t976));
        gm_b16_8 t978 = gm_f_order_generic_args_m8gcs0c((void *)NULL, cx, NULL, t970, t971, t973, t974, t975, t977);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l105 = t978;
        void * t979 = F.l0;
        void * t980 = GM_LD(void *, ((uint8_t *)t979));
        uint32_t t981 = gm_l1;
        gm_b16_8 t982 = gm_l90;
        gm_b16_8 t983 = GM_LD(gm_b16_8, ((uint8_t *)&t982));
        gm_tl874t2atnlh3 t984 = gm_l4;
        uint32_t t985 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t980, t981, t983, t984);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l106 = t985;
        void * t986 = F.l0;
        void * t987 = GM_LD(void *, ((uint8_t *)t986));
        gm_t88rcucg1b7uk t988 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 56));
        gm_b16_8 t989 = GM_LD(gm_b16_8, ((uint8_t *)&F.l91));
        gm_b16_8 t990 = GM_LD(gm_b16_8, ((uint8_t *)&t989));
        gm_t88rcucg1b7uk t991 = gm_f_subst_a2s1mb3((void *)NULL, cx, NULL, t987, t988, t990);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t992 = gm_l106;
        void * t993 = gm_l102;
        gm_b16_8 t994 = GM_LD(gm_b16_8, ((uint8_t *)t993));
        gm_tsth9qu1dv0g3 t995;
        memset(&t995, 0, sizeof t995);
        GM_ST(uint8_t, ((uint8_t *)&t995 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t995 + 8), t992);
        gm_to76jli3bqddq t996;
        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t996 + 0), t995);
        GM_ST(gm_b16_8, ((uint8_t *)&t996 + 40), t994);
        gm_tl874t2atnlh3 t997 = gm_l4;
        gm_tmun1frmr8p8u t998;
        GM_ST(uint8_t, (uint8_t *)&t998 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t998 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t998 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t998 + 0), ((uint8_t)33ULL));
        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t998 + 8), t996);
        void * t999 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t991, &t998, t997);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l107 = t999;
        void * t1000 = F.l0;
        gm_b16_8 t1001 = gm_l105;
        void * t1002 = gm_l107;
        void * t1003 = gm_f_finish_call_kjknkfg((void *)NULL, cx, NULL, t1000, t1001, t1002, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t1003;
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
__attribute__((aligned(4))) void * gm_f_generic_fn_from_expected_ok2k7go(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_generic_fn_from_expected_ok2k7go F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* e */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l15; /* t */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint32_t gm_l19; /* pid */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* k */
    uint32_t gm_l23; /* pid */
    gm_t88rcucg1b7uk gm_l24; /* t */
    gm_t88rcucg1b7uk gm_l25; /* part */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l28; /* c */
    GM_STACK_CHECK(&F, 1731u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l29;
    uint8_t gm_l30;
    gm_tftb1odc739t5 gm_l31;
    gm_tlcm4lvu3g1a8 gm_l32;
    uint8_t gm_l33;
    gm_tnnjeerolos0a gm_l34;
    gm_t88rcucg1b7uk gm_l35;
    gm_tkn42u7na3t81 gm_l36;
    gm_tftb1odc739t5 gm_l37;
    gm_tn68el8d14vku gm_l38;
    gm_tkn42u7na3t81 gm_l39;
    gm_tabb710d9mq2e gm_l40;
    {
        uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
        if (t37) {
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
            gm_l4 = t38;
        } else {
            F.ret = ((void *)0);
            goto gm_fret;
        }
        {
            {
                {
                    {
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, ((uint8_t *)t39));
                        void * t41 = (void *)(((uint8_t *)t40) + 8);
                        void * t42 = gm_l0;
                        void * t43 = (void *)(((uint8_t *)t42) + 96);
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, ((uint8_t *)t44));
                        gm_t88rcucg1b7uk t46 = gm_l4;
                        gm_t88rcucg1b7uk t47 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t43, t45, t46);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&gm_l29, t41, GM_CONV(gm_csguankko4lmhd, t47));
                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)16ULL));
                        if (!t49) {
                            goto gm_lb2;
                        }
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l29) + 8), 48);
                        void * t50 = gm_l0;
                        void * t51 = GM_LD(void *, ((uint8_t *)t50));
                        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 344));
                        uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 344) + 8));
                        uint32_t t54 = gm_l1;
                        if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srcrorgjlg51brd, 679, 12);
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t52) + (uintptr_t)t54 * 136), 136);
                        gm_trqfvmjtt4sij t55;
                        gm_f_list_nof7vfj((void *)&t55, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l7 = t55;
                        gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 40));
                        gm_l8 = t56;
                        gm_l9 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t57 = gm_l9;
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint8_t t59 = (t57 < t58);
                                if (!t59) {
                                    goto gm_lb3;
                                }
                                {
                                    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t62 = gm_l9;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t60) + (uintptr_t)t62 * 56), 56);
                                            {
                                                {
                                                    uint8_t t63 = (uint8_t)(((((uint8_t *)&F.l10) + 40))[4] != 0);
                                                    if (t63) {
                                                        goto gm_lb9;
                                                    }
                                                    gm_l30 = ((uint8_t)1);
                                                    goto gm_lb8;
                                                }
gm_lb9:;
                                                {
                                                    gm_l30 = ((uint8_t)0);
                                                    goto gm_lb8;
                                                }
gm_lb10:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 682, 12);
                                            }
gm_lb8:;
                                            uint8_t t64 = gm_l30;
                                            if (t64) {
                                                void * t65 = (void *)((uint8_t *)&F.l7);
                                                gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                                gm_tftb1odc739t5 t67 = gm_f_push_k3l9nic(t65, GM_CONV(gm_csguankko4lmhd, t66));
                                                gm_l31 = t67;
                                                uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
                                                if (!t68) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l31) + 1, gm_srcrorgjlg51brd, 682, 32);
                                            }
                                            goto gm_lb6;
                                        }
gm_lb7:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 681, 5);
                                    }
gm_lb6:;
                                }
gm_lb5:;
                                uint64_t t69 = gm_l9;
                                uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                                uint64_t t72 = r70;
                                gm_l9 = t72;
                            }
                        }
gm_lb3:;
                    }
                    {
                        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                        uint8_t t75 = (!(t73 == t74));
                        if (t75) {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
                        gm_trqfvmjtt4sij t76;
                        gm_f_list_oalq03d((void *)&t76, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t76;
                        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                        gm_l12 = t78;
                        gm_l13 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t79 = gm_l13;
                                uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint8_t t81 = (t79 < t80);
                                if (!t81) {
                                    goto gm_lb11;
                                }
                                {
                                    uint64_t t82 = gm_l13;
                                    void * t83 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t85 = gm_l13;
                                    gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t83) + (uintptr_t)t85 * 4));
                                    gm_tlcm4lvu3g1a8 t87;
                                    GM_ST(uint32_t, (uint8_t *)&t87 + 12, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&t87 + 0), t82);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t87 + 8), t86);
                                    gm_l32 = t87;
                                    {
                                        {
                                            uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                            gm_l14 = t88;
                                            gm_t88rcucg1b7uk t89 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l32) + 8));
                                            gm_l15 = t89;
                                            void * t90 = gm_l0;
                                            void * t91 = GM_LD(void *, ((uint8_t *)t90));
                                            gm_t88rcucg1b7uk t92 = gm_l15;
                                            void * t93 = GM_LD(void *, ((uint8_t *)&F.l5));
                                            uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                            uint64_t t95 = gm_l14;
                                            if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_srcrorgjlg51brd, 686, 65);
                                            gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t93) + (uintptr_t)t95 * 4));
                                            void * t97 = (void *)((uint8_t *)&F.l11);
                                            gm_b0_1 t98 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t91, t92, t96, t97);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 686, 5);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t99 = gm_l13;
                                uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                                uint64_t t102 = r100;
                                gm_l13 = t102;
                            }
                        }
gm_lb11:;
                        void * t103 = gm_l0;
                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                        gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 56));
                        gm_t88rcucg1b7uk t106 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l5) + 16));
                        void * t107 = (void *)((uint8_t *)&F.l11);
                        gm_b0_1 t108 = gm_f_match_params_6vndkud((void *)NULL, cx, NULL, t104, t105, t106, t107);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_trqfvmjtt4sij t109;
                        gm_f_list_nof7vfj((void *)&t109, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l16 = t109;
                        gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 80));
                        gm_l17 = t110;
                        gm_l18 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t111 = gm_l18;
                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                uint8_t t113 = (t111 < t112);
                                if (!t113) {
                                    goto gm_lb16;
                                }
                                {
                                    void * t114 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                    uint64_t t116 = gm_l18;
                                    {
                                        {
                                            uint32_t t117 = GM_LD(uint32_t, (((uint8_t *)t114) + (uintptr_t)t116 * 4));
                                            gm_l19 = t117;
                                            void * t118 = gm_l0;
                                            void * t119 = GM_LD(void *, ((uint8_t *)t118));
                                            uint32_t t120 = gm_l19;
                                            gm_tnnjeerolos0a t121 = gm_f_param_kind_a0aikmb(t119, t120);
                                            gm_l34 = t121;
                                            {
                                                {
                                                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                                                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)2ULL));
                                                    if (!t123) {
                                                        goto gm_lb22;
                                                    }
                                                    gm_l33 = ((uint8_t)1);
                                                    goto gm_lb21;
                                                }
gm_lb22:;
                                                {
                                                    gm_l33 = ((uint8_t)0);
                                                    goto gm_lb21;
                                                }
gm_lb23:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 690, 12);
                                            }
gm_lb21:;
                                            uint8_t t124 = gm_l33;
                                            if (t124) {
                                                F.ret = ((void *)0);
                                                goto gm_fret;
                                            }
                                            void * t125 = (void *)((uint8_t *)&F.l16);
                                            gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                            gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                                            uint32_t t128 = gm_l19;
                                            gm_tkn42u7na3t81 t129 = gm_f_bound_to_5c11t0h(t127, t128);
                                            gm_l36 = t129;
                                            uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l36))[4] != 0);
                                            if (t130) {
                                                gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l36));
                                                gm_l35 = t131;
                                            } else {
                                                F.ret = ((void *)0);
                                                goto gm_fret;
                                            }
                                            gm_t88rcucg1b7uk t132 = gm_l35;
                                            gm_tftb1odc739t5 t133 = gm_f_push_k3l9nic(t125, GM_CONV(gm_csguankko4lmhd, t132));
                                            gm_l37 = t133;
                                            uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                                            if (!t134) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l37) + 1, gm_srcrorgjlg51brd, 691, 9);
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 689, 5);
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                uint64_t t135 = gm_l18;
                                uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                                uint64_t t138 = r136;
                                gm_l18 = t138;
                            }
                        }
gm_lb16:;
                    }
                    {
                        gm_b16_8 t139 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 80));
                        gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                        gm_l20 = t140;
                        gm_l21 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t141 = gm_l21;
                                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint8_t t143 = (t141 < t142);
                                if (!t143) {
                                    goto gm_lb24;
                                }
                                {
                                    uint64_t t144 = gm_l21;
                                    void * t145 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                    uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint64_t t147 = gm_l21;
                                    uint32_t t148 = GM_LD(uint32_t, (((uint8_t *)t145) + (uintptr_t)t147 * 4));
                                    gm_tn68el8d14vku t149;
                                    GM_ST(uint32_t, (uint8_t *)&t149 + 12, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&t149 + 0), t144);
                                    GM_ST(uint32_t, ((uint8_t *)&t149 + 8), t148);
                                    gm_l38 = t149;
                                    {
                                        {
                                            uint64_t t150 = GM_LD(uint64_t, ((uint8_t *)&gm_l38));
                                            gm_l22 = t150;
                                            uint32_t t151 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 8));
                                            gm_l23 = t151;
                                            void * t152 = GM_LD(void *, ((uint8_t *)&F.l16));
                                            uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                            uint64_t t154 = gm_l22;
                                            if ((uintptr_t)t154 >= (uintptr_t)(t153)) gm_trap_index((uintptr_t)t154, t153, gm_srcrorgjlg51brd, 694, 14);
                                            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t152) + (uintptr_t)t154 * 4));
                                            gm_l24 = t155;
                                            {
                                                {
                                                    void * t156 = gm_l0;
                                                    void * t157 = GM_LD(void *, ((uint8_t *)t156));
                                                    gm_t88rcucg1b7uk t158 = gm_l24;
                                                    gm_tkn42u7na3t81 t159 = gm_f_second_class_part_k6i54mk(t157, GM_CONV(gm_csguankko4lmhd, t158));
                                                    gm_l39 = t159;
                                                    uint8_t t160 = (uint8_t)((((uint8_t *)&gm_l39))[4] != 0);
                                                    if (!t160) {
                                                        goto gm_lb30;
                                                    }
                                                    gm_t88rcucg1b7uk t161 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l39));
                                                    gm_l25 = t161;
                                                    void * t162 = gm_l0;
                                                    gm_tl874t2atnlh3 t163 = gm_l3;
                                                    void * t164 = gm_l0;
                                                    void * t165 = GM_LD(void *, ((uint8_t *)t164));
                                                    gm_t88rcucg1b7uk t166 = gm_l24;
                                                    gm_t88rcucg1b7uk t167 = gm_l25;
                                                    gm_b16_8 t168 = gm_f_not_first_class_dve75oi((void *)NULL, cx, NULL, t165, t166, t167);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t169 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t162, t163, t168);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb29;
                                                }
gm_lb30:;
                                            }
gm_lb29:;
                                            void * t170 = gm_l0;
                                            void * t171 = GM_LD(void *, ((uint8_t *)t170));
                                            uint32_t t172 = gm_l23;
                                            gm_b16_8 t173 = gm_f_param_constraints_2k5fnnl(t171, t172);
                                            gm_l26 = t173;
                                            gm_l27 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t174 = gm_l27;
                                                    uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                    uint8_t t176 = (t174 < t175);
                                                    if (!t176) {
                                                        goto gm_lb31;
                                                    }
                                                    {
                                                        void * t177 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                        uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                        uint64_t t179 = gm_l27;
                                                        {
                                                            {
                                                                gm_t9qkh0rsooc8d t180 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t177) + (uintptr_t)t179 * 1));
                                                                gm_l28 = t180;
                                                                void * t181 = gm_l0;
                                                                void * t182 = GM_LD(void *, ((uint8_t *)t181));
                                                                gm_t88rcucg1b7uk t183 = gm_l24;
                                                                gm_t9qkh0rsooc8d t184 = gm_l28;
                                                                uint8_t t185 = gm_f_satisfies_p0n2er8((void *)NULL, cx, NULL, t182, t183, t184);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t186 = (uint8_t)!t185;
                                                                if (t186) {
                                                                    void * t187 = gm_l0;
                                                                    gm_tl874t2atnlh3 t188 = gm_l3;
                                                                    void * t189 = gm_l0;
                                                                    gm_t88rcucg1b7uk t190 = gm_l24;
                                                                    gm_b16_8 t191 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t189, t190);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_t9qkh0rsooc8d t192 = gm_l28;
                                                                    gm_b16_8 t193 = gm_f_constraint_name_ombut3o(t192);
                                                                    void * t194 = gm_l0;
                                                                    void * t195 = GM_LD(void *, ((uint8_t *)t194));
                                                                    void * t196 = (void *)(((uint8_t *)t195) + 8);
                                                                    uint32_t t197 = gm_l23;
                                                                    gm_b16_8 t198 = gm_f_param_name_rbnop5l(t196, t197);
                                                                    gm_tfeab279c16rr t199;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t191);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t199 + 16), t193);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t199 + 32), t198);
                                                                    gm_f_format_d2d7bae((void *)&gm_l40, (void *)NULL, cx, NULL, &t199);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    uint8_t t200 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                                                                    if (!t200) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l40) + 8, gm_srcrorgjlg51brd, 698, 32);
                                                                    gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                                                                    gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&t201));
                                                                    gm_b0_1 t203 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t187, t188, t202);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 696, 9);
                                                        }
gm_lb34:;
                                                    }
gm_lb33:;
                                                    uint64_t t204 = gm_l27;
                                                    uint64_t r205; bool o206 = __builtin_add_overflow(t204, ((uint64_t)1ULL), &r205);
                                                    uint64_t t207 = r205;
                                                    gm_l27 = t207;
                                                }
                                            }
gm_lb31:;
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 693, 5);
                                    }
gm_lb27:;
                                }
gm_lb26:;
                                uint64_t t208 = gm_l21;
                                uint64_t r209; bool o210 = __builtin_add_overflow(t208, ((uint64_t)1ULL), &r209);
                                uint64_t t211 = r209;
                                gm_l21 = t211;
                            }
                        }
gm_lb24:;
                    }
                    {
                        void * t212 = gm_l0;
                        void * t213 = gm_l0;
                        void * t214 = GM_LD(void *, ((uint8_t *)t213));
                        uint32_t t215 = gm_l1;
                        gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                        gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&t216));
                        gm_tl874t2atnlh3 t218 = gm_l3;
                        uint32_t t219 = gm_f_instantiate_35r5pb2((void *)NULL, cx, NULL, t214, t215, t217, t218);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t220 = gm_l3;
                        void * t221 = gm_f_fn_ref_aqs2fl4((void *)NULL, cx, NULL, t212, t219, t220);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t221;
                        goto gm_fret;
                    }
                }
gm_lb2:;
            }
            {
                F.ret = ((void *)0);
                goto gm_fret;
            }
        }
gm_lb1:;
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
__attribute__((aligned(4))) void gm_f_generic_type_args_mj9hh1l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_generic_type_args_mj9hh1l F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l2; /* binds */
    gm_b16_8 gm_l3; /* values */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    uint8_t gm_l6; /* failed_arg */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    void * gm_l9; /* v */
    void * gm_l10; /* x */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint32_t gm_l14; /* pid */
    gm_t88rcucg1b7uk gm_l15; /* vty */
    gm_t88rcucg1b7uk gm_l16; /* t */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    void * gm_l20; /* d */
    gm_t88rcucg1b7uk gm_l21; /* t */
    GM_STACK_CHECK(&F, 1237u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l22;
    gm_tkn42u7na3t81 gm_l23;
    gm_tnnjeerolos0a gm_l24;
    gm_tkn42u7na3t81 gm_l25;
    gm_t88rcucg1b7uk gm_l26;
    gm_tkn42u7na3t81 gm_l27;
    gm_tftb1odc739t5 gm_l28;
    gm_tabb710d9mq2e gm_l29;
    gm_t88rcucg1b7uk gm_l30;
    gm_tkn42u7na3t81 gm_l31;
    gm_tftb1odc739t5 gm_l32;
    gm_tkn42u7na3t81 gm_l33;
    gm_tftb1odc739t5 gm_l34;
    gm_tftb1odc739t5 gm_l35;
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, ((uint8_t *)t28));
    void * t30 = (void *)(((uint8_t *)t29) + 8);
    gm_l5 = t30;
    gm_l6 = ((uint8_t)0);
    gm_b16_8 t31 = gm_l3;
    gm_l7 = t31;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l8;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t37 = gm_l8;
                {
                    {
                        void * t38 = GM_LD(void *, (((uint8_t *)t35) + (uintptr_t)t37 * 8));
                        gm_l9 = t38;
                        uint8_t t39 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                        if (t39) {
                            void * t40 = GM_LD(void *, ((uint8_t *)&gm_l9));
                            gm_l10 = t40;
                        } else {
                            goto gm_lb3;
                        }
                        void * t41 = gm_l5;
                        void * t42 = gm_l0;
                        void * t43 = (void *)(((uint8_t *)t42) + 96);
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, ((uint8_t *)t44));
                        void * t46 = gm_l10;
                        gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t46));
                        gm_t88rcucg1b7uk t48 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t43, t45, t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t49 = gm_f_mentions_error_37knu7r(t41, GM_CONV(gm_csguankko4lmhd, t48));
                        if (t49) {
                            gm_l6 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 366, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t50 = gm_l8;
            uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
            uint64_t t53 = r51;
            gm_l8 = t53;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t54;
        gm_f_list_nof7vfj((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t54;
    }
    void * t55 = gm_l1;
    gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)t55) + 80));
    gm_l12 = t56;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t57 = gm_l13;
            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t59 = (t57 < t58);
            if (!t59) {
                goto gm_lb6;
            }
            {
                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t62 = gm_l13;
                {
                    {
                        uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
                        gm_l14 = t63;
                        {
                            {
                                uint8_t t64 = gm_l6;
                                if (!t64) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t65 = gm_l2;
                                uint32_t t66 = gm_l14;
                                gm_tkn42u7na3t81 t67 = gm_f_bound_to_5c11t0h(t65, t66);
                                gm_l23 = t67;
                                {
                                    {
                                        uint8_t t68 = (uint8_t)((((uint8_t *)&gm_l23))[4] != 0);
                                        if (t68) {
                                            goto gm_lb14;
                                        }
                                        gm_l22 = ((uint8_t)1);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        gm_l22 = ((uint8_t)0);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 372, 27);
                                }
gm_lb13:;
                                uint8_t t69 = gm_l22;
                                if (!t69) {
                                    goto gm_lb12;
                                }
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        {
                            {
                                void * t70 = gm_l0;
                                void * t71 = GM_LD(void *, ((uint8_t *)t70));
                                uint32_t t72 = gm_l14;
                                gm_tnnjeerolos0a t73 = gm_f_param_kind_a0aikmb(t71, t72);
                                gm_l24 = t73;
                                uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                                uint8_t t75 = (uint8_t)(t74 == ((uint8_t)2ULL));
                                if (!t75) {
                                    goto gm_lb17;
                                }
                                gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l24) + 4));
                                gm_l15 = t76;
                                {
                                    {
                                        gm_b16_8 t77 = gm_l2;
                                        uint32_t t78 = gm_l14;
                                        gm_tkn42u7na3t81 t79 = gm_f_bound_to_5c11t0h(t77, t78);
                                        gm_l25 = t79;
                                        uint8_t t80 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
                                        if (!t80) {
                                            goto gm_lb19;
                                        }
                                        gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l25));
                                        gm_l16 = t81;
                                        void * t82 = (void *)((uint8_t *)&F.l11);
                                        void * t83 = gm_l0;
                                        gm_t88rcucg1b7uk t84 = gm_l16;
                                        gm_t88rcucg1b7uk t85 = gm_l15;
                                        void * t86 = gm_l5;
                                        uint32_t t87 = gm_l14;
                                        gm_b16_8 t88 = gm_f_param_name_rbnop5l(t86, t87);
                                        gm_tl874t2atnlh3 t89 = gm_l4;
                                        gm_tkn42u7na3t81 t90 = gm_f_normalize_value_fgo7ofj((void *)NULL, cx, NULL, t83, t84, t85, t88, t89);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l27 = t90;
                                        uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                                        if (t91) {
                                            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l27));
                                            gm_l26 = t92;
                                        } else {
                                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                            goto gm_fdone;
                                        }
                                        gm_t88rcucg1b7uk t93 = gm_l26;
                                        gm_tftb1odc739t5 t94 = gm_f_push_k3l9nic(t82, GM_CONV(gm_csguankko4lmhd, t93));
                                        gm_l28 = t94;
                                        uint8_t t95 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                        if (!t95) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l28) + 1, gm_srcrorgjlg51brd, 375, 17);
                                        goto gm_lb8;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                void * t96 = gm_l1;
                                gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)t96) + 40));
                                gm_l17 = t97;
                                gm_l18 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t98 = gm_l18;
                                        uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                        uint8_t t100 = (t98 < t99);
                                        if (!t100) {
                                            goto gm_lb20;
                                        }
                                        {
                                            void * t101 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                            uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                            uint64_t t103 = gm_l18;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l19), (((uint8_t *)t101) + (uintptr_t)t103 * 56), 56);
                                                    gm_t9805qtonbsag t104 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&F.l19) + 40));
                                                    uint32_t t105 = gm_l14;
                                                    gm_t9805qtonbsag t106;
                                                    GM_ST(uint8_t, (uint8_t *)&t106 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t106 + 6, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t106), t105);
                                                    ((uint8_t *)&t106)[4] = 1;
                                                    uint8_t t107 = (!gm_eqkricceou4u(((uint8_t *)&t104), ((uint8_t *)&t106)));
                                                    if (t107) {
                                                        goto gm_lb22;
                                                    }
                                                    uint8_t t108 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l19) + 32)) != 0);
                                                    if (t108) {
                                                        void * t109 = GM_LD(void *, (((uint8_t *)&F.l19) + 32));
                                                        gm_l20 = t109;
                                                    } else {
                                                        {
                                                            void * t110 = gm_l0;
                                                            gm_tl874t2atnlh3 t111 = gm_l4;
                                                            gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                                            gm_tnpifv20irnph t113;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t113 + 0), t112);
                                                            gm_f_format_qv493su((void *)&gm_l29, (void *)NULL, cx, NULL, t113);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint8_t t114 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                                            if (!t114) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l29) + 8, gm_srcrorgjlg51brd, 381, 36);
                                                            gm_b16_8 t115 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                                            gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                                                            gm_b0_1 t117 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t110, t111, t116);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                            goto gm_fdone;
                                                        }
                                                    }
                                                    void * t118 = (void *)((uint8_t *)&F.l11);
                                                    void * t119 = gm_l0;
                                                    gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l19) + 16));
                                                    void * t121 = gm_l20;
                                                    gm_tkn42u7na3t81 t122 = gm_f_comptime_arg_vtq6sop((void *)NULL, cx, NULL, t119, t120, t121);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l31 = t122;
                                                    uint8_t t123 = (uint8_t)((((uint8_t *)&gm_l31))[4] != 0);
                                                    if (t123) {
                                                        gm_t88rcucg1b7uk t124 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l31));
                                                        gm_l30 = t124;
                                                    } else {
                                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                        goto gm_fdone;
                                                    }
                                                    gm_t88rcucg1b7uk t125 = gm_l30;
                                                    gm_tftb1odc739t5 t126 = gm_f_push_k3l9nic(t118, GM_CONV(gm_csguankko4lmhd, t125));
                                                    gm_l32 = t126;
                                                    uint8_t t127 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                                                    if (!t127) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l32) + 1, gm_srcrorgjlg51brd, 384, 17);
                                                    goto gm_lb20;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 378, 13);
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                        uint64_t t128 = gm_l18;
                                        uint64_t r129; bool o130 = __builtin_add_overflow(t128, ((uint64_t)1ULL), &r129);
                                        uint64_t t131 = r129;
                                        gm_l18 = t131;
                                    }
                                }
gm_lb20:;
                                goto gm_lb8;
                            }
gm_lb17:;
                        }
gm_lb16:;
                        {
                            {
                                gm_b16_8 t132 = gm_l2;
                                uint32_t t133 = gm_l14;
                                gm_tkn42u7na3t81 t134 = gm_f_bound_to_5c11t0h(t132, t133);
                                gm_l33 = t134;
                                uint8_t t135 = (uint8_t)((((uint8_t *)&gm_l33))[4] != 0);
                                if (!t135) {
                                    goto gm_lb26;
                                }
                                gm_t88rcucg1b7uk t136 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l33));
                                gm_l21 = t136;
                                void * t137 = (void *)((uint8_t *)&F.l11);
                                gm_t88rcucg1b7uk t138 = gm_l21;
                                gm_tftb1odc739t5 t139 = gm_f_push_k3l9nic(t137, GM_CONV(gm_csguankko4lmhd, t138));
                                gm_l34 = t139;
                                uint8_t t140 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                                if (!t140) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l34) + 1, gm_srcrorgjlg51brd, 390, 13);
                                goto gm_lb8;
                            }
gm_lb26:;
                        }
gm_lb25:;
                        void * t141 = gm_l0;
                        void * t142 = GM_LD(void *, ((uint8_t *)t141));
                        uint32_t t143 = gm_l14;
                        gm_tnnjeerolos0a t144 = gm_f_param_kind_a0aikmb(t142, t143);
                        uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&t144) + 0));
                        uint8_t t146 = (uint8_t)((t145 == ((uint8_t)1ULL)));
                        gm_tnnjeerolos0a t147;
                        GM_ST(uint8_t, (uint8_t *)&t147 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t147 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)1ULL));
                        if (t146) {
                            void * t148 = (void *)((uint8_t *)&F.l11);
                            void * t149 = gm_l5;
                            gm_tnpifv20irnph t150 = gm_f_empty_effects_r0iv3pv();
                            gm_t53at80pfdus3 t151;
                            memset(&t151, 0, sizeof t151);
                            GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)24ULL));
                            GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t151 + 8), t150);
                            gm_t88rcucg1b7uk t152 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t149, &t151);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tftb1odc739t5 t153 = gm_f_push_k3l9nic(t148, GM_CONV(gm_csguankko4lmhd, t152));
                            gm_l35 = t153;
                            uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                            if (!t154) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l35) + 1, gm_srcrorgjlg51brd, 395, 13);
                            goto gm_lb8;
                        }
                        void * t155 = gm_l0;
                        void * t156 = gm_l1;
                        uint32_t t157 = gm_l14;
                        gm_b16_8 t158 = gm_l3;
                        gm_tl874t2atnlh3 t159 = gm_l4;
                        gm_b0_1 t160 = gm_f_report_cannot_infer_tor1q4u((void *)NULL, cx, NULL, t155, t156, t157, t158, t159);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 371, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t161 = gm_l13;
            uint64_t r162; bool o163 = __builtin_add_overflow(t161, ((uint64_t)1ULL), &r162);
            uint64_t t164 = r162;
            gm_l13 = t164;
        }
    }
gm_lb6:;
    {
        gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t165);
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
inline __attribute__((aligned(4))) uint8_t gm_f_given_by_name_pd5ma4t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_given_by_name_pd5ma4t F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_t08olq97rscn3 gm_l4; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_is_instantiation_vgsqc8f *)((&F.h)->up))->l2));
    gm_l1 = t9;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l2;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t15 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t13) + (uintptr_t)t15 * 144), 144);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&gm_l4), (((uint8_t *)&F.l3) + 8), 32);
                                gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                                void * t19 = gm_l0;
                                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)t19));
                                uint8_t t21 = (gm_eq0iqiubfm7e(((uint8_t *)&t18), ((uint8_t *)&t20)));
                                if (!t21) {
                                    goto gm_lb7;
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 641, 9);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l2;
            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
            uint64_t t25 = r23;
            gm_l2 = t25;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_inferable_param_f80lrdi(void * a0, void * a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_inferable_param_f80lrdi F;
    void * gm_l1; /* sig */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_tiilmfd16v3fc gm_l6; /* e */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* j */
    GM_STACK_CHECK(&F, 562u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tgsvmddj3e85e gm_l13;
    void * t12 = gm_l1;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 40));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 40) + 8));
    uint64_t t15 = gm_l2;
    if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcrorgjlg51brd, 596, 12);
    uint8_t t16 = (uint8_t)((((((uint8_t *)t13) + (uintptr_t)t15 * 56) + 40))[4] != 0);
    if (t16) {
        uint32_t t17 = GM_LD(uint32_t, ((((uint8_t *)t13) + (uintptr_t)t15 * 56) + 40));
        F.l3 = t17;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t18 = F.l0;
    uint32_t t19 = F.l3;
    gm_tnnjeerolos0a t20 = gm_f_param_kind_a0aikmb(t18, t19);
    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&t20) + 0));
    uint8_t t22 = (uint8_t)((t21 == ((uint8_t)1ULL)));
    gm_tnnjeerolos0a t23;
    GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)1ULL));
    if (t22) {
        void * t24 = gm_l1;
        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 64));
        gm_l4 = t25;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t27 = gm_l5;
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t29 = (t27 < t28);
                if (!t29) {
                    goto gm_lb1;
                }
                {
                    void * t30 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t32 = gm_l5;
                    {
                        {
                            memmove(((uint8_t *)&gm_l6), (((uint8_t *)t30) + (uintptr_t)t32 * 24), 24);
                            void * t33 = F.l0;
                            void * t34 = (void *)((uint8_t *)&gm_l6);
                            uint32_t t35 = F.l3;
                            uint8_t t36 = gm_f_effect_args_name_jgklot1(t33, t34, t35);
                            if (t36) {
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 598, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t37 = gm_l5;
                uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
                uint64_t t40 = r38;
                gm_l5 = t40;
            }
        }
gm_lb1:;
    }
    void * t41 = gm_l1;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 40));
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
    gm_l7 = t43;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t45 = gm_l8;
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t47 = (t45 < t46);
            if (!t47) {
                goto gm_lb6;
            }
            {
                {
                    uint64_t t48 = gm_l8;
                    void * t49 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t51 = gm_l8;
                    gm_t5v0c8ia6a5mo t52 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t49) + (uintptr_t)t51 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l13 + 0), t48);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l13 + 8), t52);
                }
                {
                    {
                        uint64_t t53 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l9 = t53;
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l13) + 8), 56);
                        uint64_t t54 = gm_l9;
                        uint64_t t55 = gm_l2;
                        uint8_t t56 = ((t54 == t55));
                        if (t56) {
                            goto gm_lb8;
                        }
                        F.l11 = ((uint32_t)0ULL);
                        F.l12 = ((uint32_t)0ULL);
                        void * t57 = F.l0;
                        gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                        gm_closure t59 = ((gm_closure){(void *)gm_f_fn_qtpj77g, (void *)&F.h, cx});
                        gm_f_walk_v858co7(t57, GM_CONV(gm_csguankko4lmhd, t58), t59);
                        if (gm_unw.kind) {
                            goto gm_ll44;
                        }
                        uint32_t t60 = F.l11;
                        uint32_t t61 = F.l12;
                        uint8_t t62 = (t60 > t61);
                        if (t62) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 602, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t63 = gm_l8;
            uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
            uint64_t t66 = r64;
            gm_l8 = t66;
        }
    }
    goto gm_ls67;
gm_ll44:;
    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb6; }
        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb8; }
    }
    goto gm_lad;
gm_ls67:;
gm_lb6:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_is_instantiation_vgsqc8f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_is_instantiation_vgsqc8f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    gm_b16_8 gm_l3; /* positional */
    gm_closure gm_l4; /* given_by_name */
    uint8_t gm_l5; /* needs_runtime */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* i */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* k */
    uint32_t gm_l26; /* g */
    uint8_t gm_l27; /* is_value */
    GM_STACK_CHECK(&F, 1771u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    gm_tgsvmddj3e85e gm_l32;
    gm_tftb1odc739t5 gm_l33;
    uint8_t gm_l34;
    gm_tgsvmddj3e85e gm_l35;
    uint8_t gm_l36;
    gm_taj5j5edkl4s4 gm_l37;
    gm_tnnjeerolos0a gm_l38;
    {
        gm_closure t55 = ((gm_closure){(void *)gm_f_given_by_name_pd5ma4t, (void *)&F.h, cx});
        gm_l4 = t55;
        gm_l5 = ((uint8_t)0);
        void * t56 = gm_l1;
        gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)t56) + 40));
        gm_l6 = t57;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t59 = gm_l7;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t61 = (t59 < t60);
                if (!t61) {
                    goto gm_lb1;
                }
                {
                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t64 = gm_l7;
                    {
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)t62) + (uintptr_t)t64 * 56), 56);
                            {
                                {
                                    {
                                        {
                                            uint8_t t65 = (uint8_t)(((((uint8_t *)&F.l8) + 40))[4] != 0);
                                            if (t65) {
                                                goto gm_lb9;
                                            }
                                            gm_l28 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l28 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 648, 12);
                                    }
gm_lb8:;
                                    uint8_t t66 = gm_l28;
                                    if (!t66) {
                                        goto gm_lb7;
                                    }
                                    gm_closure t67 = gm_l4;
                                    void * t68 = (void *)((uint8_t *)&F.l8);
                                    gm_closure t69 = t67;
                                    gm_node *ccx70 = t69.cx;
                                    void * t71 = t69.code;
                                    uint8_t t72;
                                    if (GM_PTR_TAGGED(t71)) {
                                        t72 = ((uint8_t (*)(void *))GM_PTR_UNTAG(t71))(t68);
                                    } else {
                                        t72 = ((uint8_t (*)(void *, gm_node *, gm_node *, void *))t71)(t69.env, ccx70, NULL, t68);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll58;
                                    }
                                    if (!t72) {
                                        goto gm_lb7;
                                    }
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            {
                                {
                                    {
                                        {
                                            uint8_t t73 = (uint8_t)(((((uint8_t *)&F.l8) + 40))[4] != 0);
                                            if (t73) {
                                                goto gm_lb14;
                                            }
                                            gm_l29 = ((uint8_t)1);
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                        {
                                            gm_l29 = ((uint8_t)0);
                                            goto gm_lb13;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 649, 12);
                                    }
gm_lb13:;
                                    uint8_t t74 = gm_l29;
                                    if (!t74) {
                                        goto gm_lb12;
                                    }
                                    {
                                        {
                                            uint8_t t75 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l8) + 32)) != 0);
                                            if (t75) {
                                                goto gm_lb17;
                                            }
                                            gm_l30 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l30 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 649, 34);
                                    }
gm_lb16:;
                                    uint8_t t76 = gm_l30;
                                    if (!t76) {
                                        goto gm_lb12;
                                    }
                                    void * t77 = (void *)((uint8_t *)&F.l8);
                                    uint8_t t78 = gm_f_is_site_8sr7vam(t77);
                                    uint8_t t79 = (uint8_t)!t78;
                                    if (!t79) {
                                        goto gm_lb12;
                                    }
                                    gm_l5 = ((uint8_t)1);
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 647, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t80 = gm_l7;
                uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
                uint64_t t83 = r81;
                gm_l7 = t83;
            }
        }
        goto gm_ls84;
gm_ll58:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls84:;
gm_lb1:;
    }
    {
        uint8_t t85 = gm_l5;
        uint8_t t86 = (uint8_t)!t85;
        if (t86) {
            gm_l31 = ((uint8_t)1);
        } else {
            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
            uint8_t t88 = ((t87 == ((uint64_t)0ULL)));
            gm_l31 = t88;
        }
        uint8_t t89 = gm_l31;
        if (t89) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t90;
        gm_f_list_5dhgg4i((void *)&t90, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t90;
        void * t91 = gm_l1;
        gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t91) + 40));
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
        gm_l10 = t93;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t95 = gm_l11;
                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t97 = (t95 < t96);
                if (!t97) {
                    goto gm_lb19;
                }
                {
                    {
                        uint64_t t98 = gm_l11;
                        void * t99 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t101 = gm_l11;
                        gm_t5v0c8ia6a5mo t102 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t99) + (uintptr_t)t101 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l32 + 0), t98);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l32 + 8), t102);
                    }
                    {
                        {
                            uint64_t t103 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                            gm_l12 = t103;
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l32) + 8), 56);
                            {
                                {
                                    void * t104 = gm_l0;
                                    void * t105 = GM_LD(void *, ((uint8_t *)t104));
                                    void * t106 = gm_l1;
                                    uint64_t t107 = gm_l12;
                                    uint8_t t108 = gm_f_inferable_param_f80lrdi(t105, t106, t107);
                                    uint8_t t109 = (uint8_t)!t108;
                                    if (!t109) {
                                        goto gm_lb25;
                                    }
                                    gm_closure t110 = gm_l4;
                                    void * t111 = (void *)((uint8_t *)&F.l13);
                                    gm_closure t112 = t110;
                                    gm_node *ccx113 = t112.cx;
                                    void * t114 = t112.code;
                                    uint8_t t115;
                                    if (GM_PTR_TAGGED(t114)) {
                                        t115 = ((uint8_t (*)(void *))GM_PTR_UNTAG(t114))(t111);
                                    } else {
                                        t115 = ((uint8_t (*)(void *, gm_node *, gm_node *, void *))t114)(t112.env, ccx113, NULL, t111);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll94;
                                    }
                                    uint8_t t116 = (uint8_t)!t115;
                                    if (!t116) {
                                        goto gm_lb25;
                                    }
                                    void * t117 = (void *)((uint8_t *)&F.l13);
                                    uint8_t t118 = gm_f_is_site_8sr7vam(t117);
                                    uint8_t t119 = (uint8_t)!t118;
                                    if (!t119) {
                                        goto gm_lb25;
                                    }
                                    void * t120 = (void *)((uint8_t *)&F.l9);
                                    uint64_t t121 = gm_l12;
                                    gm_tftb1odc739t5 t122 = gm_f_push_ucgmlo2(t120, t121);
                                    gm_l33 = t122;
                                    uint8_t t123 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                                    if (!t123) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l33) + 1, gm_srcrorgjlg51brd, 656, 99);
                                    goto gm_lb24;
                                }
gm_lb25:;
                            }
gm_lb24:;
                            goto gm_lb22;
                        }
gm_lb23:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 655, 5);
                    }
gm_lb22:;
                }
gm_lb21:;
                uint64_t t124 = gm_l11;
                uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
                uint64_t t127 = r125;
                gm_l11 = t127;
            }
        }
        goto gm_ls128;
gm_ll94:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb19; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb21; }
        }
        goto gm_lad;
gm_ls128:;
gm_lb19:;
    }
    {
        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint8_t t131 = (t129 > t130);
        if (t131) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t132 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t135 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t136 = (uintptr_t)t134;
        if (t135 > t136 || t136 > (uintptr_t)t133) gm_trap_slice(t135, t136, t133, gm_srcrorgjlg51brd, 659, 14);
        uint64_t t137 = ((uintptr_t)t134) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t138;
        GM_ST(void *, (uint8_t *)&t138, (void *)(((uint8_t *)t132 + (uintptr_t)((uint64_t)0ULL) * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(t137));
        gm_l14 = t138;
        gm_l15 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t140 = gm_l15;
                uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint8_t t142 = (t140 < t141);
                if (!t142) {
                    goto gm_lb26;
                }
                {
                    void * t143 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t145 = gm_l15;
                    {
                        {
                            uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)t143) + (uintptr_t)t145 * 8));
                            gm_l16 = t146;
                            void * t147 = gm_l1;
                            void * t148 = GM_LD(void *, (((uint8_t *)t147) + 40));
                            uint64_t t149 = GM_LD(uint64_t, ((((uint8_t *)t147) + 40) + 8));
                            uint64_t t150 = gm_l16;
                            if ((uintptr_t)t150 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t150, t149, gm_srcrorgjlg51brd, 660, 12);
                            {
                                {
                                    uint8_t t151 = (uint8_t)((((((uint8_t *)t148) + (uintptr_t)t150 * 56) + 40))[4] != 0);
                                    if (t151) {
                                        goto gm_lb32;
                                    }
                                    gm_l34 = ((uint8_t)1);
                                    goto gm_lb31;
                                }
gm_lb32:;
                                {
                                    gm_l34 = ((uint8_t)0);
                                    goto gm_lb31;
                                }
gm_lb33:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 660, 12);
                            }
gm_lb31:;
                            uint8_t t152 = gm_l34;
                            if (t152) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 659, 5);
                    }
gm_lb29:;
                }
gm_lb28:;
                uint64_t t153 = gm_l15;
                uint64_t r154; bool o155 = __builtin_add_overflow(t153, ((uint64_t)1ULL), &r154);
                uint64_t t156 = r154;
                gm_l15 = t156;
            }
        }
gm_lb26:;
        void * t157 = gm_l1;
        gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)t157) + 40));
        gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&t158));
        gm_l17 = t159;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t161 = gm_l18;
                uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t163 = (t161 < t162);
                if (!t163) {
                    goto gm_lb34;
                }
                {
                    {
                        uint64_t t164 = gm_l18;
                        void * t165 = GM_LD(void *, ((uint8_t *)&gm_l17));
                        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                        uint64_t t167 = gm_l18;
                        gm_t5v0c8ia6a5mo t168 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t165) + (uintptr_t)t167 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l35 + 0), t164);
                        GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l35 + 8), t168);
                    }
                    {
                        {
                            uint64_t t169 = GM_LD(uint64_t, ((uint8_t *)&gm_l35));
                            gm_l19 = t169;
                            memmove(((uint8_t *)&F.l20), (((uint8_t *)&gm_l35) + 8), 56);
                            {
                                {
                                    {
                                        {
                                            uint8_t t170 = (uint8_t)(((((uint8_t *)&F.l20) + 40))[4] != 0);
                                            if (t170) {
                                                goto gm_lb42;
                                            }
                                            gm_l36 = ((uint8_t)0);
                                            goto gm_lb41;
                                        }
gm_lb42:;
                                        {
                                            gm_l36 = ((uint8_t)1);
                                            goto gm_lb41;
                                        }
gm_lb43:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 663, 12);
                                    }
gm_lb41:;
                                    uint8_t t171 = gm_l36;
                                    if (!t171) {
                                        goto gm_lb40;
                                    }
                                    gm_closure t172 = gm_l4;
                                    void * t173 = (void *)((uint8_t *)&F.l20);
                                    gm_closure t174 = t172;
                                    gm_node *ccx175 = t174.cx;
                                    void * t176 = t174.code;
                                    uint8_t t177;
                                    if (GM_PTR_TAGGED(t176)) {
                                        t177 = ((uint8_t (*)(void *))GM_PTR_UNTAG(t176))(t173);
                                    } else {
                                        t177 = ((uint8_t (*)(void *, gm_node *, gm_node *, void *))t176)(t174.env, ccx175, NULL, t173);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll160;
                                    }
                                    uint8_t t178 = (uint8_t)!t177;
                                    if (!t178) {
                                        goto gm_lb40;
                                    }
                                    uint64_t t179 = gm_l19;
                                    void * t180 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t183 = (uintptr_t)((uint64_t)0ULL);
                                    uint64_t t184 = (uintptr_t)t182;
                                    if (t183 > t184 || t184 > (uintptr_t)t181) gm_trap_slice(t183, t184, t181, gm_srcrorgjlg51brd, 663, 73);
                                    uint64_t t185 = ((uintptr_t)t182) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t186;
                                    GM_ST(void *, (uint8_t *)&t186, (void *)(((uint8_t *)t180 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                    GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(t185));
                                    uint8_t t187 = 0;
                                    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t186) + 8)); i++) if (gm_eq6groq37ram(((uint8_t *)GM_LD(void *, ((uint8_t *)&t186))) + i * 8, ((uint8_t *)&t179))) { t187 = 1; break; }
                                    uint8_t t188 = (uint8_t)(!t187);
                                    if (!t188) {
                                        goto gm_lb40;
                                    }
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
gm_lb40:;
                            }
gm_lb39:;
                            goto gm_lb37;
                        }
gm_lb38:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 662, 5);
                    }
gm_lb37:;
                }
gm_lb36:;
                uint64_t t189 = gm_l18;
                uint64_t r190; bool o191 = __builtin_add_overflow(t189, ((uint64_t)1ULL), &r190);
                uint64_t t192 = r190;
                gm_l18 = t192;
            }
        }
        goto gm_ls193;
gm_ll160:;
        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb34; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb36; }
        }
        goto gm_lad;
gm_ls193:;
gm_lb34:;
    }
    {
        gm_b16_8 t194 = gm_l3;
        gm_l21 = t194;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t196 = gm_l22;
                uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t198 = (t196 < t197);
                if (!t198) {
                    goto gm_lb44;
                }
                {
                    {
                        uint64_t t199 = gm_l22;
                        void * t200 = GM_LD(void *, ((uint8_t *)&gm_l21));
                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint64_t t202 = gm_l22;
                        gm_tcgeu322d6b2e t203 = GM_LD(gm_tcgeu322d6b2e, (((uint8_t *)t200) + (uintptr_t)t202 * 88));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l37 + 0), t199);
                        GM_ST(gm_tcgeu322d6b2e, ((uint8_t *)&gm_l37 + 8), t203);
                    }
                    {
                        {
                            uint64_t t204 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                            gm_l23 = t204;
                            {
                                memmove(((uint8_t *)&F.l24), (((uint8_t *)&gm_l37) + 8), 88);
                            }
                            {
                                void * t205 = gm_l1;
                                void * t206 = GM_LD(void *, (((uint8_t *)t205) + 40));
                                uint64_t t207 = GM_LD(uint64_t, ((((uint8_t *)t205) + 40) + 8));
                                void * t208 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                uint64_t t210 = gm_l23;
                                if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_srcrorgjlg51brd, 666, 25);
                                uint64_t t211 = GM_LD(uint64_t, (((uint8_t *)t208) + (uintptr_t)t210 * 8));
                                if ((uintptr_t)t211 >= (uintptr_t)(t207)) gm_trap_index((uintptr_t)t211, t207, gm_srcrorgjlg51brd, 666, 14);
                                memmove(((uint8_t *)&F.l25), (((uint8_t *)t206) + (uintptr_t)t211 * 56), 56);
                            }
                            uint8_t t212 = (uint8_t)(((((uint8_t *)&F.l25) + 40))[4] != 0);
                            if (t212) {
                                uint32_t t213 = GM_LD(uint32_t, (((uint8_t *)&F.l25) + 40));
                                gm_l26 = t213;
                            } else {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            void * t214 = gm_l0;
                            void * t215 = GM_LD(void *, ((uint8_t *)t214));
                            uint32_t t216 = gm_l26;
                            gm_tnnjeerolos0a t217 = gm_f_param_kind_a0aikmb(t215, t216);
                            gm_l38 = t217;
                            {
                                {
                                    uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)2ULL));
                                    if (!t219) {
                                        goto gm_lb50;
                                    }
                                    gm_l27 = ((uint8_t)1);
                                    goto gm_lb49;
                                }
gm_lb50:;
                                {
                                    gm_l27 = ((uint8_t)0);
                                    goto gm_lb49;
                                }
gm_lb51:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 668, 21);
                            }
gm_lb49:;
                            {
                                {
                                    uint8_t t220 = gm_l27;
                                    uint8_t t221 = (uint8_t)!t220;
                                    if (!t221) {
                                        goto gm_lb53;
                                    }
                                    void * t222 = gm_l0;
                                    void * t223 = (void *)((uint8_t *)&F.l24);
                                    uint8_t t224 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t222, t223);
                                    if (gm_unw.kind) {
                                        goto gm_ll195;
                                    }
                                    uint8_t t225 = (uint8_t)!t224;
                                    if (!t225) {
                                        goto gm_lb53;
                                    }
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
gm_lb53:;
                            }
gm_lb52:;
                            goto gm_lb47;
                        }
gm_lb48:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 665, 5);
                    }
gm_lb47:;
                }
gm_lb46:;
                uint64_t t226 = gm_l22;
                uint64_t r227; bool o228 = __builtin_add_overflow(t226, ((uint64_t)1ULL), &r227);
                uint64_t t229 = r227;
                gm_l22 = t229;
            }
        }
        goto gm_ls230;
gm_ll195:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb44; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb46; }
        }
        goto gm_lad;
gm_ls230:;
gm_lb44:;
    }
    {
        F.ret = ((uint8_t)1);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_location_function_thau9ff(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_location_function_thau9ff F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* last */
    uint32_t gm_l2; /* f */
    uint64_t gm_l3; /* k */
    uint32_t gm_l4; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 399u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(0));
    gm_l1 = t7;
    {
        {
            void * t8 = gm_l0;
            uint8_t t9 = (uint8_t)(((((uint8_t *)t8) + 464))[4] != 0);
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t8) + 464));
            gm_l2 = t10;
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, ((uint8_t *)t11));
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 344));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 344) + 8));
            uint32_t t15 = gm_l2;
            if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcrorgjlg51brd, 735, 16);
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t13) + (uintptr_t)t15 * 136));
            gm_l1 = t16;
            gm_b16_8 t17 = gm_l1;
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1f440st4mnkp));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(1));
            uint8_t t19 = gm_f_starts_with_6vvt01e(t17, t18);
            uint8_t t20 = (uint8_t)!t19;
            if (t20) {
                gm_b16_8 t21 = gm_l1;
                F.ret = t21;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t22) + 640) + 8));
    gm_l3 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l3;
            uint8_t t25 = (t24 > ((uint64_t)0ULL));
            if (!t25) {
                goto gm_lb3;
            }
            {
                uint64_t t26 = gm_l3;
                uint64_t r27; bool o28 = __builtin_sub_overflow(t26, ((uint64_t)1ULL), &r27);
                if (o28) gm_trap("integer overflow in `-`", gm_srcrorgjlg51brd, 740, 9);
                uint64_t t29 = r27;
                gm_l3 = t29;
                void * t30 = gm_l0;
                void * t31 = GM_LD(void *, (((uint8_t *)t30) + 640));
                uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 640) + 8));
                uint64_t t33 = gm_l3;
                if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcrorgjlg51brd, 741, 14);
                uint8_t t34 = (uint8_t)((((((uint8_t *)t31) + (uintptr_t)t33 * 384) + 160))[4] != 0);
                if (t34) {
                    uint32_t t35 = GM_LD(uint32_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 384) + 160));
                    gm_l4 = t35;
                } else {
                    goto gm_lb5;
                }
                void * t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)t36));
                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 344));
                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 344) + 8));
                uint32_t t40 = gm_l4;
                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srcrorgjlg51brd, 742, 16);
                gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)t38) + (uintptr_t)t40 * 136));
                gm_l1 = t41;
                gm_b16_8 t42 = gm_l1;
                gm_b16_8 t43;
                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s1f440st4mnkp));
                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(1));
                uint8_t t44 = gm_f_starts_with_6vvt01e(t42, t43);
                uint8_t t45 = (uint8_t)!t44;
                if (t45) {
                    gm_b16_8 t46 = gm_l1;
                    F.ret = t46;
                    goto gm_fret;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_b16_8 t47 = gm_l1;
    F.ret = t47;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_no_inference_from_fn_klvrs5n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_no_inference_from_fn_klvrs5n F;
    void * gm_l0; /* cx */
    void * gm_l1; /* arg */
    void * gm_l2; /* v */
    gm_b16_8 gm_l4; /* name */
    gm_b16_8 gm_l6; /* elems */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 1000u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l10;
    gm_tabb710d9mq2e gm_l11;
    gm_tabb710d9mq2e gm_l12;
    uint8_t gm_l13;
    void * t14 = gm_l2;
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)25ULL));
            if (!t16) {
                goto gm_lb2;
            }
            {
                void * t17 = gm_l0;
                void * t18 = gm_l2;
                gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 72));
                gm_f_fn_name_at_5o2j1h9((void *)&gm_l10, (void *)NULL, cx, NULL, t17, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t20) {
                gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l4 = t21;
            } else {
                {
                    void * t22 = gm_l2;
                    gm_tl874t2atnlh3 t23 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t22) + 72));
                    gm_b16_8 t24;
                    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s6kdis17b15fm));
                    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(113));
                    gm_t4gut2c9fj1kt t25;
                    gm_f_error_s6hn871((void *)&t25, (void *)NULL, cx, NULL, t23, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l3 = t25;
                }
                void * t26 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t27;
                GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sseb1k7dlt7ge));
                GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(66));
                gm_f_add_note_46v502s(t26, t27);
                {
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, ((uint8_t *)t28));
                    gm_b0_1 t30 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t29, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            gm_b16_8 t31 = gm_l4;
            gm_l4 = t31;
            {
                void * t32 = gm_l2;
                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + 72));
                gm_b16_8 t34 = gm_l4;
                gm_tnpifv20irnph t35;
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t34);
                gm_f_format_ldnd7h1((void *)&gm_l11, (void *)NULL, cx, NULL, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                if (!t36) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l11) + 8, gm_srcrorgjlg51brd, 277, 37);
                gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
                gm_t4gut2c9fj1kt t39;
                gm_f_error_s6hn871((void *)&t39, (void *)NULL, cx, NULL, t33, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t39;
            }
            {
                void * t40 = (void *)((uint8_t *)&F.l5);
                gm_b16_8 t41 = gm_l4;
                gm_b16_8 t42 = gm_l4;
                gm_t6j6smj7qoctu t43;
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t41);
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t42);
                gm_f_format_m4otrtu((void *)&gm_l12, (void *)NULL, cx, NULL, &t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t44 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                if (!t44) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 8, gm_srcrorgjlg51brd, 278, 24);
                gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                gm_f_add_note_46v502s(t40, t46);
            }
            {
                void * t47 = gm_l0;
                void * t48 = GM_LD(void *, ((uint8_t *)t47));
                gm_b0_1 t49 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t48, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)34ULL));
            if (!t51) {
                goto gm_lb3;
            }
            gm_b16_8 t52 = GM_LD(gm_b16_8, ((((uint8_t *)t14) + 8) + 8));
            gm_l6 = t52;
            void * t53 = gm_l1;
            {
                {
                    uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t53) + 8) + 0));
                    uint8_t t55 = (uint8_t)(t54 == ((uint8_t)10ULL));
                    if (!t55) {
                        goto gm_lb5;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 281, 33);
            }
gm_lb4:;
            uint8_t t56 = gm_l13;
            if (t56) {
                gm_b16_8 t57 = gm_l6;
                gm_l7 = t57;
                gm_l8 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t58 = gm_l8;
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint8_t t60 = (t58 < t59);
                        if (!t60) {
                            goto gm_lb7;
                        }
                        {
                            void * t61 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t63 = gm_l8;
                            {
                                {
                                    memmove(((uint8_t *)&F.l9), (((uint8_t *)t61) + (uintptr_t)t63 * 88), 88);
                                    void * t64 = gm_l0;
                                    void * t65 = gm_l1;
                                    void * t66 = (void *)((uint8_t *)&F.l9);
                                    gm_b0_1 t67 = gm_f_no_inference_from_fn_klvrs5n((void *)NULL, cx, NULL, t64, t65, t66);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb10;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 282, 13);
                            }
gm_lb10:;
                        }
gm_lb9:;
                        uint64_t t68 = gm_l8;
                        uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
                        uint64_t t71 = r69;
                        gm_l8 = t71;
                    }
                }
gm_lb7:;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 269, 5);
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
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_normalize_value_fgo7ofj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_normalize_value_fgo7ofj F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* v */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_b16_8 gm_l3; /* name */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_t428ue2u3hf5g gm_l6; /* k */
    gm_t428ue2u3hf5g gm_l7; /* x */
    uint32_t gm_l8; /* p */
    gm_t88rcucg1b7uk gm_l9; /* t */
    GM_STACK_CHECK(&F, 1276u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t53at80pfdus3 gm_l11;
    uint8_t gm_l12;
    gm_tnnjeerolos0a gm_l13;
    gm_tabb710d9mq2e gm_l14;
    uint8_t gm_l15;
    gm_t53at80pfdus3 gm_l16;
    gm_tabb710d9mq2e gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_thrdpodrs8pgt gm_l20;
    gm_tabb710d9mq2e gm_l21;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l5 = t17;
    {
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)2ULL));
    }
    {
        void * t18 = gm_l5;
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l11, t18, GM_CONV(gm_csguankko4lmhd, t19));
    }
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)21ULL));
            if (!t21) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l11) + 8), 32);
            }
            {
                memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l7), 32);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)19ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
            gm_l8 = t24;
            void * t25 = gm_l0;
            void * t26 = GM_LD(void *, ((uint8_t *)t25));
            uint32_t t27 = gm_l8;
            gm_tnnjeerolos0a t28 = gm_f_param_kind_a0aikmb(t26, t27);
            gm_l13 = t28;
            {
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)2ULL));
                    if (!t30) {
                        goto gm_lb5;
                    }
                    gm_l12 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l12 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 548, 25);
            }
gm_lb4:;
            uint8_t t31 = gm_l12;
            if (t31) {
                gm_t88rcucg1b7uk t32 = gm_l1;
                gm_tkn42u7na3t81 t33;
                GM_ST(uint8_t, (uint8_t *)&t33 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t33 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33), t32);
                ((uint8_t *)&t33)[4] = 1;
                F.ret = t33;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)22ULL));
            if (!t35) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t36 = gm_l2;
            void * t37 = gm_l5;
            gm_t88rcucg1b7uk t38 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t39 = (gm_eq9m6mvtmgde(((uint8_t *)&t36), ((uint8_t *)&t38)));
            if (t39) {
                gm_t88rcucg1b7uk t40 = gm_l1;
                gm_tkn42u7na3t81 t41;
                GM_ST(uint8_t, (uint8_t *)&t41 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t41 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41), t40);
                ((uint8_t *)&t41)[4] = 1;
                F.ret = t41;
                goto gm_fret;
            }
            {
                void * t42 = gm_l0;
                gm_tl874t2atnlh3 t43 = gm_l4;
                gm_b16_8 t44 = gm_l3;
                void * t45 = gm_l0;
                gm_t88rcucg1b7uk t46 = gm_l1;
                gm_b16_8 t47 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t45, t46);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t48 = gm_l3;
                void * t49 = gm_l0;
                gm_t88rcucg1b7uk t50 = gm_l2;
                gm_b16_8 t51 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t49, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t0uuhaljsf410 t52;
                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t44);
                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 16), t47);
                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 32), t48);
                GM_ST(gm_b16_8, ((uint8_t *)&t52 + 48), t51);
                gm_f_format_kj30rlk((void *)&gm_l14, (void *)NULL, cx, NULL, &t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                if (!t53) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l14) + 8, gm_srcrorgjlg51brd, 552, 28);
                gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
                gm_b0_1 t56 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t42, t43, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_tkn42u7na3t81 t57;
            memset(&t57, 0, sizeof t57);
            F.ret = t57;
            goto gm_fret;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 546, 5);
    }
gm_lb1:;
    {
        void * t58 = gm_l5;
        gm_t88rcucg1b7uk t59 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l16, t58, GM_CONV(gm_csguankko4lmhd, t59));
    }
    {
        {
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)21ULL));
            if (!t61) {
                goto gm_lb10;
            }
            gm_l15 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb10:;
        {
            gm_l15 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 557, 8);
    }
gm_lb9:;
    uint8_t t62 = gm_l15;
    if (t62) {
        void * t63 = gm_l0;
        gm_tl874t2atnlh3 t64 = gm_l4;
        gm_b16_8 t65 = gm_l3;
        gm_tnpifv20irnph t66;
        GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t65);
        gm_f_format_3ifsvek((void *)&gm_l17, (void *)NULL, cx, NULL, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t67 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
        if (!t67) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 8, gm_srcrorgjlg51brd, 558, 24);
        gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
        gm_b0_1 t70 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t63, t64, t69);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tkn42u7na3t81 t71;
        memset(&t71, 0, sizeof t71);
        F.ret = t71;
        goto gm_fret;
    }
    {
        {
            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)0ULL));
            if (!t73) {
                goto gm_lb13;
            }
            gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
            gm_l9 = t74;
            gm_t88rcucg1b7uk t75 = gm_l9;
            gm_t88rcucg1b7uk t76 = gm_l2;
            uint8_t t77 = (gm_eq9m6mvtmgde(((uint8_t *)&t75), ((uint8_t *)&t76)));
            if (t77) {
                gm_l19 = ((uint8_t)1);
            } else {
                void * t78 = gm_l5;
                gm_t88rcucg1b7uk t79 = gm_l9;
                uint8_t t80 = gm_f_is_integer_8d4f9ek(t78, GM_CONV(gm_csguankko4lmhd, t79));
                uint8_t t81 = (uint8_t)!t80;
                gm_l19 = t81;
            }
            uint8_t t82 = gm_l19;
            if (t82) {
                gm_l18 = ((uint8_t)1);
            } else {
                void * t83 = gm_l5;
                gm_t88rcucg1b7uk t84 = gm_l2;
                uint8_t t85 = gm_f_is_integer_8d4f9ek(t83, GM_CONV(gm_csguankko4lmhd, t84));
                uint8_t t86 = (uint8_t)!t85;
                gm_l18 = t86;
            }
            uint8_t t87 = gm_l18;
            if (t87) {
                gm_t88rcucg1b7uk t88 = gm_l1;
                gm_tkn42u7na3t81 t89;
                GM_ST(uint8_t, (uint8_t *)&t89 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t89 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t89), t88);
                ((uint8_t *)&t89)[4] = 1;
                F.ret = t89;
                goto gm_fret;
            }
            {
                void * t90 = gm_l0;
                void * t91 = GM_LD(void *, ((uint8_t *)t90));
                gm_t428ue2u3hf5g t92 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l6));
                gm_f_key_int_pqscuvn((void *)&gm_l20, (void *)NULL, cx, NULL, t91, &t92);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t93 = (uint8_t)((((uint8_t *)&gm_l20))[48] != 0);
            if (t93) {
                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l20), 48);
            } else {
                gm_tkn42u7na3t81 t94;
                memset(&t94, 0, sizeof t94);
                F.ret = t94;
                goto gm_fret;
            }
            {
                void * t95 = gm_l0;
                void * t96 = GM_LD(void *, ((uint8_t *)t95));
                gm_t88rcucg1b7uk t97 = gm_l2;
                uint8_t t98 = gm_f_int_fits_imbqv0c((void *)NULL, cx, NULL, t96, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l10)), t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t99 = (uint8_t)!t98;
                if (t99) {
                    {
                        void * t100 = gm_l0;
                        gm_tl874t2atnlh3 t101 = gm_l4;
                        gm_b16_8 t102 = gm_l3;
                        gm_b16_8 t103 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l10)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t104 = gm_l0;
                        gm_t88rcucg1b7uk t105 = gm_l2;
                        gm_b16_8 t106 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t104, t105);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t107;
                        GM_ST(gm_b16_8, ((uint8_t *)&t107 + 0), t102);
                        GM_ST(gm_b16_8, ((uint8_t *)&t107 + 16), t103);
                        GM_ST(gm_b16_8, ((uint8_t *)&t107 + 32), t106);
                        gm_f_format_r57fu0b((void *)&gm_l21, (void *)NULL, cx, NULL, &t107);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t108 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (!t108) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 8, gm_srcrorgjlg51brd, 565, 24);
                        gm_b16_8 t109 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
                        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                        gm_b0_1 t111 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t100, t101, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_tkn42u7na3t81 t112;
                    memset(&t112, 0, sizeof t112);
                    F.ret = t112;
                    goto gm_fret;
                }
            }
            {
                void * t113 = gm_l5;
                void * t114 = gm_l0;
                void * t115 = GM_LD(void *, ((uint8_t *)t114));
                gm_t88rcucg1b7uk t116 = gm_l2;
                gm_t428ue2u3hf5g t117;
                gm_f_int_key_dmcraup((void *)&t117, (void *)NULL, cx, NULL, t115, t116, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l10)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t53at80pfdus3 t118;
                GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t118 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t118 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t118 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)21ULL));
                GM_ST(gm_t428ue2u3hf5g, ((uint8_t *)&t118 + 8), t117);
                gm_t88rcucg1b7uk t119 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t113, &t118);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t120;
                GM_ST(uint8_t, (uint8_t *)&t120 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t120 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t120), t119);
                ((uint8_t *)&t120)[4] = 1;
                F.ret = t120;
                goto gm_fret;
            }
        }
gm_lb13:;
        gm_t88rcucg1b7uk t121 = gm_l1;
        gm_tkn42u7na3t81 t122;
        GM_ST(uint8_t, (uint8_t *)&t122 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t122 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t122), t121);
        ((uint8_t *)&t122)[4] = 1;
        F.ret = t122;
        goto gm_fret;
    }
gm_lb12:;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_order_generic_args_m8gcs0c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_b16_8 a3, void * a4, gm_b16_8 a5) {
    struct gm_fr_order_generic_args_m8gcs0c F;
    void * gm_l0; /* cx */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* slot */
    gm_b16_8 gm_l3; /* written */
    void * gm_l4; /* iter_pre */
    uint8_t gm_l7; /* reordered */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    gm_b16_8 gm_l11; /* order */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_tf5srh4mp4b3i gm_l15; /* found */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* n */
    gm_tf1bjg81u0glv gm_l19; /* ip */
    uint64_t gm_l20; /* n */
    void * gm_l21; /* v */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* i */
    void * gm_l25; /* v */
    GM_STACK_CHECK(&F, 1433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    gm_td38of7a349nj gm_l26;
    gm_tftb1odc739t5 gm_l27;
    gm_tq7s98ihonkju gm_l28;
    gm_tq7s98ihonkju gm_l29;
    gm_trqfvmjtt4sij t24;
    gm_f_list_ir0h3tc_2((void *)&t24, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t24;
    gm_l7 = ((uint8_t)0);
    gm_l9 = ((uint64_t)1ULL);
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t26 = (t25 > ((uint64_t)1ULL) ? t25 : ((uint64_t)1ULL));
    gm_l8 = t26;
    {
        for (;;) {
            uint64_t t28 = gm_l9;
            uint64_t t29 = gm_l8;
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t31 = gm_l9;
                        gm_l10 = t31;
                        void * t32 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t34 = gm_l10;
                        uint64_t r35; bool o36 = __builtin_sub_overflow(t34, ((uint64_t)1ULL), &r35);
                        if (o36) gm_trap("integer overflow in `-`", gm_srcrorgjlg51brd, 487, 20);
                        uint64_t t37 = r35;
                        if ((uintptr_t)t37 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t37, t33, gm_srcrorgjlg51brd, 487, 12);
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t32) + (uintptr_t)t37 * 8));
                        void * t39 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t41 = gm_l10;
                        if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcrorgjlg51brd, 487, 29);
                        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t39) + (uintptr_t)t41 * 8));
                        uint8_t t43 = (t38 > t42);
                        if (t43) {
                            gm_l7 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 486, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t44 = gm_l9;
            uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
            uint64_t t47 = r45;
            gm_l9 = t47;
        }
    }
gm_lb1:;
    void * t48 = gm_l4;
    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 8));
    uint8_t t50 = (t49 > ((uint64_t)0ULL));
    if (t50) {
        gm_b16_8 t51 = gm_l3;
        gm_l11 = t51;
        gm_b16_8 t52 = gm_l11;
        gm_closure t53 = ((gm_closure){(void *)gm_f_fn_89in8j9, (void *)&F.h, cx});
        gm_f_stable_sort_by_spa1mja(t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t54 = gm_l11;
        gm_l12 = t54;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t56 = gm_l13;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb6;
                }
                {
                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t61 = gm_l13;
                    {
                        {
                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t59) + (uintptr_t)t61 * 8));
                            gm_l14 = t62;
                            gm_tf5srh4mp4b3i t63;
                            memset(&t63, 0, sizeof t63);
                            gm_l15 = t63;
                            void * t64 = gm_l4;
                            gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)t64));
                            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                            gm_l16 = t66;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t68 = gm_l17;
                                    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t70 = (t68 < t69);
                                    if (!t70) {
                                        goto gm_lb11;
                                    }
                                    {
                                        {
                                            uint64_t t71 = gm_l17;
                                            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t74 = gm_l17;
                                            gm_tf1bjg81u0glv t75 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)t72) + (uintptr_t)t74 * 24));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l26 + 0), t71);
                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l26 + 8), t75);
                                        }
                                        {
                                            {
                                                uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
                                                gm_l18 = t76;
                                                memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l26) + 8), 24);
                                                uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                                                uint64_t t78 = gm_l14;
                                                uint8_t t79 = ((t77 == t78));
                                                if (t79) {
                                                    uint64_t t80 = gm_l18;
                                                    gm_tf5srh4mp4b3i t81;
                                                    GM_ST(uint8_t, (uint8_t *)&t81 + 9, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t81 + 10, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t81 + 12, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&t81), t80);
                                                    ((uint8_t *)&t81)[8] = 1;
                                                    gm_l15 = t81;
                                                }
                                                goto gm_lb14;
                                            }
gm_lb15:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 495, 13);
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint64_t t82 = gm_l17;
                                    uint64_t r83; bool o84 = __builtin_add_overflow(t82, ((uint64_t)1ULL), &r83);
                                    uint64_t t85 = r83;
                                    gm_l17 = t85;
                                }
                            }
gm_lb11:;
                            {
                                {
                                    uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                                    if (!t86) {
                                        goto gm_lb17;
                                    }
                                    uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                    gm_l20 = t87;
                                    void * t88 = (void *)((uint8_t *)&F.l6);
                                    void * t89 = gm_l4;
                                    void * t90 = GM_LD(void *, ((uint8_t *)t89));
                                    uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t89) + 8));
                                    uint64_t t92 = gm_l20;
                                    if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srcrorgjlg51brd, 499, 28);
                                    gm_b16_8 t93 = GM_LD(gm_b16_8, ((((uint8_t *)t90) + (uintptr_t)t92 * 24) + 8));
                                    gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
                                    gm_tftb1odc739t5 t95 = gm_f_extend_nkql463(t88, t94);
                                    gm_l27 = t95;
                                    uint8_t t96 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
                                    if (!t96) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l27) + 1, gm_srcrorgjlg51brd, 499, 17);
                                    void * t97 = gm_l4;
                                    uint64_t t98 = gm_l20;
                                    gm_tf1bjg81u0glv t99;
                                    gm_f_remove_iqb0btt((void *)&t99, t97, t98);
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    void * t100 = gm_l1;
                                    void * t101 = GM_LD(void *, ((uint8_t *)t100));
                                    uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)t100) + 8));
                                    void * t103 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t105 = gm_l14;
                                    if ((uintptr_t)t105 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t105, t104, gm_srcrorgjlg51brd, 502, 30);
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)t103) + (uintptr_t)t105 * 8));
                                    if ((uintptr_t)t106 >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)t106, t102, gm_srcrorgjlg51brd, 502, 26);
                                    gm_tq7s98ihonkju t107 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &(*(gm_th7vjdre624ls *)(((uint8_t *)t101) + (uintptr_t)t106 * 88)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ku7f746mra3)));
                                    if (gm_unw.kind) {
                                        goto gm_ll55;
                                    }
                                    gm_l28 = t107;
                                }
                                uint8_t t108 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                if (!t108) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l28) + 8, gm_srcrorgjlg51brd, 502, 22);
                                void * t109 = GM_LD(void *, (((uint8_t *)&gm_l28) + 8));
                                gm_l21 = t109;
                                {
                                    void * t110 = gm_l1;
                                    void * t111 = GM_LD(void *, ((uint8_t *)t110));
                                    uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                                    void * t113 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t115 = gm_l14;
                                    if ((uintptr_t)t115 >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)t115, t114, gm_srcrorgjlg51brd, 503, 21);
                                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)t113) + (uintptr_t)t115 * 8));
                                    if ((uintptr_t)t116 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t116, t112, gm_srcrorgjlg51brd, 503, 17);
                                    void * t117 = gm_l0;
                                    void * t118 = gm_l21;
                                    void * t119 = (void *)((uint8_t *)&F.l6);
                                    void * t120 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t117, t118, t119);
                                    if (gm_unw.kind) {
                                        goto gm_ll55;
                                    }
                                    memmove((((uint8_t *)t111) + (uintptr_t)t116 * 88), ((uint8_t *)t120), 88);
                                }
                            }
gm_lb16:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 493, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t121 = gm_l13;
                uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                uint64_t t124 = r122;
                gm_l13 = t124;
            }
        }
        goto gm_ls125;
gm_ll55:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb6; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls125:;
gm_lb6:;
    } else {
        uint8_t t126 = gm_l7;
        if (t126) {
            gm_b16_8 t127 = gm_l3;
            gm_l22 = t127;
            gm_l23 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t129 = gm_l23;
                    uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t131 = (t129 < t130);
                    if (!t131) {
                        goto gm_lb18;
                    }
                    {
                        void * t132 = GM_LD(void *, ((uint8_t *)&gm_l22));
                        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                        uint64_t t134 = gm_l23;
                        {
                            {
                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)t132) + (uintptr_t)t134 * 8));
                                gm_l24 = t135;
                                {
                                    void * t136 = gm_l1;
                                    void * t137 = GM_LD(void *, ((uint8_t *)t136));
                                    uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)t136) + 8));
                                    void * t139 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t141 = gm_l24;
                                    if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srcrorgjlg51brd, 508, 26);
                                    uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)t139) + (uintptr_t)t141 * 8));
                                    if ((uintptr_t)t142 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t142, t138, gm_srcrorgjlg51brd, 508, 22);
                                    gm_tq7s98ihonkju t143 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &(*(gm_th7vjdre624ls *)(((uint8_t *)t137) + (uintptr_t)t142 * 88)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_krfe2qhfjac)));
                                    if (gm_unw.kind) {
                                        goto gm_ll128;
                                    }
                                    gm_l29 = t143;
                                }
                                uint8_t t144 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                if (!t144) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l29) + 8, gm_srcrorgjlg51brd, 508, 18);
                                void * t145 = GM_LD(void *, (((uint8_t *)&gm_l29) + 8));
                                gm_l25 = t145;
                                {
                                    void * t146 = gm_l1;
                                    void * t147 = GM_LD(void *, ((uint8_t *)t146));
                                    uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)t146) + 8));
                                    void * t149 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t151 = gm_l24;
                                    if ((uintptr_t)t151 >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)t151, t150, gm_srcrorgjlg51brd, 509, 17);
                                    uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)t149) + (uintptr_t)t151 * 8));
                                    if ((uintptr_t)t152 >= (uintptr_t)(t148)) gm_trap_index((uintptr_t)t152, t148, gm_srcrorgjlg51brd, 509, 13);
                                    void * t153 = gm_l0;
                                    void * t154 = gm_l25;
                                    void * t155 = (void *)((uint8_t *)&F.l6);
                                    void * t156 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t153, t154, t155);
                                    if (gm_unw.kind) {
                                        goto gm_ll128;
                                    }
                                    memmove((((uint8_t *)t147) + (uintptr_t)t152 * 88), ((uint8_t *)t156), 88);
                                }
                                goto gm_lb21;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 507, 9);
                        }
gm_lb21:;
                    }
gm_lb20:;
                    uint64_t t157 = gm_l23;
                    uint64_t r158; bool o159 = __builtin_add_overflow(t157, ((uint64_t)1ULL), &r158);
                    uint64_t t160 = r158;
                    gm_l23 = t160;
                }
            }
            goto gm_ls161;
gm_ll128:;
            if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb18; }
                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb20; }
            }
            goto gm_lad;
gm_ls161:;
gm_lb18:;
        }
    }
    gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    F.ret = t162;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_param_default_h93ci1m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_cannot_infer_tor1q4u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_report_cannot_infer_tor1q4u F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    uint32_t gm_l2; /* pid */
    gm_b16_8 gm_l3; /* values */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    uint8_t gm_l6; /* array_for_slice */
    uint8_t gm_l7; /* pointer_for_slice */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    void * gm_l12; /* v */
    gm_b16_8 gm_l13; /* hint */
    gm_b16_8 gm_l14; /* pname */
    gm_b16_8 gm_l15; /* how */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    GM_STACK_CHECK(&F, 1654u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tgsvmddj3e85e gm_l20;
    uint8_t gm_l21;
    gm_t53at80pfdus3 gm_l22;
    uint8_t gm_l23;
    gm_t53at80pfdus3 gm_l24;
    uint8_t gm_l25;
    gm_t53at80pfdus3 gm_l26;
    gm_b16_8 gm_l27;
    gm_b16_8 gm_l28;
    gm_tabb710d9mq2e gm_l29;
    gm_tgsvmddj3e85e gm_l30;
    gm_tabb710d9mq2e gm_l31;
    gm_tabb710d9mq2e gm_l32;
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    void * t25 = (void *)(((uint8_t *)t24) + 8);
    gm_l5 = t25;
    gm_l6 = ((uint8_t)0);
    gm_l7 = ((uint8_t)0);
    void * t26 = gm_l1;
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 40));
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
    gm_l8 = t28;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l9;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t32 = gm_l9;
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t35 = gm_l9;
                    gm_t5v0c8ia6a5mo t36 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t33) + (uintptr_t)t35 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l20 + 0), t32);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l20 + 8), t36);
                }
                {
                    {
                        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                        gm_l10 = t37;
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l20) + 8), 56);
                        }
                        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t40 = gm_l10;
                        if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srcrorgjlg51brd, 413, 14);
                        uint8_t t41 = (uint8_t)(GM_LD(void *, (((uint8_t *)t38) + (uintptr_t)t40 * 8)) != 0);
                        if (t41) {
                            void * t42 = GM_LD(void *, (((uint8_t *)t38) + (uintptr_t)t40 * 8));
                            gm_l12 = t42;
                        } else {
                            goto gm_lb3;
                        }
                        {
                            void * t43 = gm_l5;
                            gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                            gm_f_kind_jcnt4hm((void *)&gm_l22, t43, GM_CONV(gm_csguankko4lmhd, t44));
                        }
                        {
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)10ULL));
                                if (!t46) {
                                    goto gm_lb7;
                                }
                                gm_l21 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l21 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 414, 12);
                        }
gm_lb6:;
                        uint8_t t47 = gm_l21;
                        if (t47) {
                            goto gm_lb3;
                        }
                        {
                            void * t48 = gm_l5;
                            void * t49 = gm_l12;
                            gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t49));
                            gm_f_kind_jcnt4hm((void *)&gm_l24, t48, GM_CONV(gm_csguankko4lmhd, t50));
                        }
                        {
                            {
                                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                                uint8_t t52 = (uint8_t)(t51 == ((uint8_t)11ULL));
                                if (!t52) {
                                    goto gm_lb10;
                                }
                                gm_l23 = ((uint8_t)1);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                gm_l23 = ((uint8_t)0);
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 415, 12);
                        }
gm_lb9:;
                        uint8_t t53 = gm_l23;
                        if (t53) {
                            gm_l6 = ((uint8_t)1);
                        }
                        {
                            void * t54 = gm_l5;
                            void * t55 = gm_l0;
                            void * t56 = (void *)(((uint8_t *)t55) + 96);
                            void * t57 = gm_l0;
                            void * t58 = GM_LD(void *, ((uint8_t *)t57));
                            void * t59 = gm_l12;
                            gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t59));
                            gm_t88rcucg1b7uk t61 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t56, t58, t60);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_kind_jcnt4hm((void *)&gm_l26, t54, GM_CONV(gm_csguankko4lmhd, t61));
                        }
                        {
                            {
                                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
                                if (!t63) {
                                    goto gm_lb13;
                                }
                                gm_l25 = ((uint8_t)1);
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                gm_l25 = ((uint8_t)0);
                                goto gm_lb12;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 416, 12);
                        }
gm_lb12:;
                        uint8_t t64 = gm_l25;
                        if (t64) {
                            gm_l7 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 412, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t65 = gm_l9;
            uint64_t r66; bool o67 = __builtin_add_overflow(t65, ((uint64_t)1ULL), &r66);
            uint64_t t68 = r66;
            gm_l9 = t68;
        }
    }
gm_lb1:;
    uint8_t t69 = gm_l6;
    if (t69) {
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_stl5olh2jfr0d));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(39));
        gm_l13 = t70;
    } else {
        {
            {
                uint8_t t71 = gm_l7;
                if (!t71) {
                    goto gm_lb16;
                }
                void * t72 = gm_l1;
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)t72));
                gm_b16_8 t74;
                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_srv4cua6q51nq));
                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(4));
                uint8_t t75 = (gm_eq0iqiubfm7e(((uint8_t *)&t73), ((uint8_t *)&t74)));
                if (!t75) {
                    goto gm_lb16;
                }
                gm_b16_8 t76;
                GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sg7ronlh5k7js));
                GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(83));
                gm_l27 = t76;
                goto gm_lb15;
            }
gm_lb16:;
            uint8_t t77 = gm_l7;
            if (t77) {
                gm_b16_8 t78;
                GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sgj7bt7nru3s1));
                GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(26));
                gm_l28 = t78;
            } else {
                gm_b16_8 t79;
                GM_ST(void *, (uint8_t *)&t79, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(0));
                gm_l28 = t79;
            }
            gm_b16_8 t80 = gm_l28;
            gm_l27 = t80;
        }
gm_lb15:;
        gm_b16_8 t81 = gm_l27;
        gm_l13 = t81;
    }
    void * t82 = gm_l5;
    uint32_t t83 = gm_l2;
    gm_b16_8 t84 = gm_f_param_name_rbnop5l(t82, t83);
    gm_l14 = t84;
    {
        void * t85 = gm_l1;
        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)t85));
        gm_b16_8 t87 = gm_l14;
        gm_t6j6smj7qoctu t88;
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t86);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 16), t87);
        gm_f_format_vns89mr((void *)&gm_l29, (void *)NULL, cx, NULL, &t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t89 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
    if (!t89) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l29) + 8, gm_srcrorgjlg51brd, 428, 19);
    gm_b16_8 t90 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
    gm_l15 = t91;
    void * t92 = gm_l1;
    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t92) + 40));
    gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
    gm_l16 = t94;
    gm_l17 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t95 = gm_l17;
            uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint8_t t97 = (t95 < t96);
            if (!t97) {
                goto gm_lb17;
            }
            {
                {
                    uint64_t t98 = gm_l17;
                    void * t99 = GM_LD(void *, ((uint8_t *)&gm_l16));
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    uint64_t t101 = gm_l17;
                    gm_t5v0c8ia6a5mo t102 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t99) + (uintptr_t)t101 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l30 + 0), t98);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l30 + 8), t102);
                }
                {
                    {
                        uint64_t t103 = GM_LD(uint64_t, ((uint8_t *)&gm_l30));
                        gm_l18 = t103;
                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&gm_l30) + 8), 56);
                        gm_t9805qtonbsag t104 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&F.l19) + 40));
                        uint32_t t105 = gm_l2;
                        gm_t9805qtonbsag t106;
                        GM_ST(uint8_t, (uint8_t *)&t106 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t106 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t106), t105);
                        ((uint8_t *)&t106)[4] = 1;
                        uint8_t t107 = (!gm_eqkricceou4u(((uint8_t *)&t104), ((uint8_t *)&t106)));
                        if (t107) {
                            goto gm_lb19;
                        }
                        void * t108 = gm_l0;
                        void * t109 = GM_LD(void *, ((uint8_t *)t108));
                        void * t110 = gm_l1;
                        uint64_t t111 = gm_l18;
                        uint8_t t112 = gm_f_inferable_param_f80lrdi(t109, t110, t111);
                        if (t112) {
                            {
                                void * t113 = gm_l1;
                                gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)t113));
                                gm_b16_8 t115 = gm_l14;
                                gm_t6j6smj7qoctu t116;
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 0), t114);
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 16), t115);
                                gm_f_format_9n2qn66((void *)&gm_l31, (void *)NULL, cx, NULL, &t116);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t117 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
                            if (!t117) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l31) + 8, gm_srcrorgjlg51brd, 431, 50);
                            gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l31) + 8));
                            gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&t118));
                            gm_l15 = t119;
                        }
                        goto gm_lb17;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 429, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t120 = gm_l17;
            uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
            uint64_t t123 = r121;
            gm_l17 = t123;
        }
    }
gm_lb17:;
    {
        void * t124 = gm_l0;
        gm_tl874t2atnlh3 t125 = gm_l4;
        gm_b16_8 t126 = gm_l14;
        gm_b16_8 t127 = gm_l15;
        gm_b16_8 t128 = gm_l13;
        gm_tfeab279c16rr t129;
        GM_ST(gm_b16_8, ((uint8_t *)&t129 + 0), t126);
        GM_ST(gm_b16_8, ((uint8_t *)&t129 + 16), t127);
        GM_ST(gm_b16_8, ((uint8_t *)&t129 + 32), t128);
        gm_f_format_obibpjh((void *)&gm_l32, (void *)NULL, cx, NULL, &t129);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t130 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
        if (!t130) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l32) + 8, gm_srcrorgjlg51brd, 434, 20);
        gm_b16_8 t131 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
        gm_b0_1 t133 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t124, t125, t132);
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
inline __attribute__((aligned(4))) uint8_t gm_f_same_int_value_ngrqsok(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_same_int_value_ngrqsok F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    gm_t428ue2u3hf5g gm_l3; /* x */
    gm_t428ue2u3hf5g gm_l4; /* y */
    GM_STACK_CHECK(&F, 433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l7;
    gm_t53at80pfdus3 gm_l8;
    gm_thrdpodrs8pgt gm_l9;
    gm_thrdpodrs8pgt gm_l10;
    {
        {
            {
                void * t6 = gm_l0;
                void * t7 = (void *)(((uint8_t *)t6) + 8);
                gm_t88rcucg1b7uk t8 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l7, t7, GM_CONV(gm_csguankko4lmhd, t8));
            }
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)21ULL));
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l7) + 8), 32);
            }
            {
                {
                    {
                        void * t11 = gm_l0;
                        void * t12 = (void *)(((uint8_t *)t11) + 8);
                        gm_t88rcucg1b7uk t13 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l8, t12, GM_CONV(gm_csguankko4lmhd, t13));
                    }
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)21ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l8) + 8), 32);
                    }
                    {
                        void * t16 = gm_l0;
                        gm_t428ue2u3hf5g t17 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l3));
                        gm_f_key_int_pqscuvn((void *)&gm_l9, (void *)NULL, cx, NULL, t16, &t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l9))[48] != 0);
                    if (t18) {
                        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l9), 48);
                    } else {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    {
                        void * t19 = gm_l0;
                        gm_t428ue2u3hf5g t20 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l4));
                        gm_f_key_int_pqscuvn((void *)&gm_l10, (void *)NULL, cx, NULL, t19, &t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l10))[48] != 0);
                    if (t21) {
                        memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l10), 48);
                    } else {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    {
                        uint8_t t22 = gm_f_eq_60fjn21(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l5)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l6)));
                        F.ret = t22;
                        goto gm_fret;
                    }
                }
gm_lb4:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
gm_lb3:;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_set_bind_nsjnlvq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_set_bind_nsjnlvq F;
    void * gm_l0; /* binds */
    uint32_t gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 203u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tftb1odc739t5 gm_l6;
    gm_l4 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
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
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, ((uint8_t *)t13));
                        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t13) + 8));
                        uint64_t t16 = gm_l5;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcrorgjlg51brd, 574, 12);
                        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t16 * 8));
                        uint32_t t18 = gm_l1;
                        uint8_t t19 = ((t17 == t18));
                        if (t19) {
                            void * t20 = gm_l0;
                            void * t21 = GM_LD(void *, ((uint8_t *)t20));
                            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t20) + 8));
                            uint64_t t23 = gm_l5;
                            if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcrorgjlg51brd, 575, 13);
                            gm_t88rcucg1b7uk t24 = gm_l2;
                            GM_ST(gm_t88rcucg1b7uk, ((((uint8_t *)t21) + (uintptr_t)t23 * 8) + 4), t24);
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 573, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l4;
            uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
            uint64_t t28 = r26;
            gm_l4 = t28;
        }
    }
gm_lb1:;
    void * t29 = gm_l0;
    uint32_t t30 = gm_l1;
    gm_t88rcucg1b7uk t31 = gm_l2;
    gm_tplpbqf3duvn3 t32;
    GM_ST(uint32_t, ((uint8_t *)&t32 + 0), t30);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 4), t31);
    gm_tftb1odc739t5 t33 = gm_f_push_h69n5fi(t29, GM_CONV(gm_cs7e9ppsd384bj, t32));
    gm_l6 = t33;
    uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (!t34) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l6) + 1, gm_srcrorgjlg51brd, 579, 5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_source_location_nc1oola(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_source_location_nc1oola F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* tys */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* file */
    gm_tcc1rq4n1avb2 gm_l5; /* lc */
    gm_b16_8 gm_l6; /* function */
    GM_STACK_CHECK(&F, 1041u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tkn42u7na3t81 gm_l8;
    gm_tftb1odc739t5 gm_l9;
    gm_tftb1odc739t5 gm_l10;
    gm_tftb1odc739t5 gm_l11;
    gm_tftb1odc739t5 gm_l12;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    gm_tkn42u7na3t81 t7 = gm_f_source_location_ty_slllard((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t8) {
        gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l8));
        gm_l3 = t9;
    } else {
        void * t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l1;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s8pjuqfuormq3));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(50));
        gm_b0_1 t13 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t10, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        gm_tl874t2atnlh3 t16 = gm_l1;
        void * t17 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint32_t t22 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    void * t23 = gm_f_file_o15fqku(t21, t22);
    gm_l4 = t23;
    void * t24 = gm_l4;
    uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    gm_tcc1rq4n1avb2 t26 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t24, t25));
    gm_l5 = t26;
    void * t27 = gm_l0;
    gm_b16_8 t28 = gm_f_location_function_thau9ff(t27);
    gm_l6 = t28;
    {
        gm_trqfvmjtt4sij t29;
        gm_f_list_vp1djv1_2((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t29;
    }
    {
        void * t30 = (void *)((uint8_t *)&F.l7);
        void * t31 = gm_l2;
        gm_t88rcucg1b7uk t32 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t33 = gm_l4;
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
        gm_tl874t2atnlh3 t35 = gm_l1;
        gm_tmun1frmr8p8u t36;
        memset(&t36, 0, sizeof t36);
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)4ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t36 + 8), t34);
        void * t37 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t32, &t36, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tftb1odc739t5 t38 = gm_f_push_d943vgp_2(t30, &(*(gm_th7vjdre624ls *)((uint8_t *)t37)));
        gm_l9 = t38;
    }
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (!t39) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l9) + 1, gm_srcrorgjlg51brd, 766, 5);
    {
        void * t40 = (void *)((uint8_t *)&F.l7);
        void * t41 = gm_l2;
        gm_t88rcucg1b7uk t42 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t41, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        uint64_t t44 = (uint64_t)t43;
        gm_tbci5ospk5nnn t45;
        gm_f_from_u64_ud13q5v((void *)&t45, (void *)NULL, cx, NULL, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t46 = gm_l1;
        gm_tmun1frmr8p8u t47;
        GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t47 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t47 + 8), t45);
        void * t48 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t42, &t47, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tftb1odc739t5 t49 = gm_f_push_d943vgp_2(t40, &(*(gm_th7vjdre624ls *)((uint8_t *)t48)));
        gm_l10 = t49;
    }
    uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (!t50) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l10) + 1, gm_srcrorgjlg51brd, 767, 5);
    {
        void * t51 = (void *)((uint8_t *)&F.l7);
        void * t52 = gm_l2;
        gm_t88rcucg1b7uk t53 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t52, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
        uint64_t t55 = (uint64_t)t54;
        gm_tbci5ospk5nnn t56;
        gm_f_from_u64_ud13q5v((void *)&t56, (void *)NULL, cx, NULL, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t57 = gm_l1;
        gm_tmun1frmr8p8u t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t58 + 8), t56);
        void * t59 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t53, &t58, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tftb1odc739t5 t60 = gm_f_push_d943vgp_2(t51, &(*(gm_th7vjdre624ls *)((uint8_t *)t59)));
        gm_l11 = t60;
    }
    uint8_t t61 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (!t61) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l11) + 1, gm_srcrorgjlg51brd, 768, 5);
    {
        void * t62 = (void *)((uint8_t *)&F.l7);
        void * t63 = gm_l2;
        gm_t88rcucg1b7uk t64 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t65 = gm_l6;
        gm_tl874t2atnlh3 t66 = gm_l1;
        gm_tmun1frmr8p8u t67;
        memset(&t67, 0, sizeof t67);
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)4ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 8), t65);
        void * t68 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t64, &t67, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tftb1odc739t5 t69 = gm_f_push_d943vgp_2(t62, &(*(gm_th7vjdre624ls *)((uint8_t *)t68)));
        gm_l12 = t69;
    }
    uint8_t t70 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (!t70) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 1, gm_srcrorgjlg51brd, 769, 5);
    {
        gm_t88rcucg1b7uk t71 = gm_l3;
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_tl874t2atnlh3 t73 = gm_l1;
        gm_tmun1frmr8p8u t74;
        memset(&t74, 0, sizeof t74);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)34ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 8), t72);
        void * t75 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t71, &t74, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t75;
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
inline __attribute__((aligned(4))) uint64_t gm_f_source_position_taggjb0(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_source_position_taggjb0 F;
    gm_b16_8 gm_l0; /* order */
    uint64_t gm_l1; /* i */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    uint64_t gm_l5; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 250u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t2lqu8jsj511d gm_l6;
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
                uint64_t t11 = gm_l3;
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
                gm_t2lqu8jsj511d t16;
                GM_ST(uint64_t, ((uint8_t *)&t16 + 0), t11);
                GM_ST(uint64_t, ((uint8_t *)&t16 + 8), t15);
                gm_l6 = t16;
                {
                    {
                        uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t17;
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t18;
                        uint64_t t19 = gm_l5;
                        uint64_t t20 = gm_l1;
                        uint8_t t21 = ((t19 == t20));
                        if (t21) {
                            uint64_t t22 = gm_l4;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_srcrorgjlg51brd, 526, 28);
                            uint64_t t25 = r23;
                            F.ret = t25;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 525, 5);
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
    F.ret = ((uint64_t)0ULL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_span_text_sv6qv18(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_too_many_generic_args_bs99n7s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_b16_8 a3, gm_b16_8 a4, uint64_t a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_too_many_generic_args_bs99n7s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* sig */
    uint8_t gm_l2; /* has_receiver */
    gm_b16_8 gm_l3; /* named */
    gm_b16_8 gm_l4; /* positional */
    uint64_t gm_l5; /* ntargets */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_b16_8 gm_l7; /* what */
    gm_b16_8 gm_l8; /* msg */
    void * gm_l9; /* first */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 839u);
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
    gm_tabb710d9mq2e gm_l14;
    gm_tgsvmddj3e85e gm_l15;
    gm_tabb710d9mq2e gm_l16;
    uint8_t t11 = gm_l2;
    if (t11) {
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s26emr7fhbmjr));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(21));
        gm_l7 = t12;
    } else {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(0));
        gm_l7 = t13;
    }
    {
        uint64_t t14 = gm_l5;
        gm_b16_8 t15 = gm_l7;
        gm_tf1bjg81u0glv t16;
        GM_ST(uint64_t, ((uint8_t *)&t16 + 0), t14);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 8), t15);
        gm_f_format_dvcvfgj((void *)&gm_l14, (void *)NULL, cx, NULL, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (!t17) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l14) + 8, gm_srcrorgjlg51brd, 292, 12);
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
    gm_l8 = t18;
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t20, gm_srcrorgjlg51brd, 294, 15);
    void * t21 = (void *)(((uint8_t *)t19) + (uintptr_t)((uint64_t)0ULL) * 88);
    gm_l9 = t21;
    {
        {
            void * t22 = gm_l0;
            void * t23 = gm_l9;
            uint8_t t24 = gm_f_clearly_value_f7icrt5(t22, t23);
            uint8_t t25 = (uint8_t)!t24;
            if (!t25) {
                goto gm_lb2;
            }
            void * t26 = gm_l0;
            void * t27 = gm_l9;
            uint8_t t28 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t28) {
                goto gm_lb2;
            }
            void * t29 = gm_l1;
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t29) + 40));
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_l10 = t31;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t32 = gm_l11;
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t34 = (t32 < t33);
                    if (!t34) {
                        goto gm_lb3;
                    }
                    {
                        {
                            uint64_t t35 = gm_l11;
                            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t38 = gm_l11;
                            gm_t5v0c8ia6a5mo t39 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t36) + (uintptr_t)t38 * 56));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l15 + 0), t35);
                            GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l15 + 8), t39);
                        }
                        {
                            {
                                uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                gm_l12 = t40;
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l15) + 8), 56);
                                {
                                    {
                                        void * t41 = gm_l0;
                                        void * t42 = GM_LD(void *, ((uint8_t *)t41));
                                        void * t43 = gm_l1;
                                        uint64_t t44 = gm_l12;
                                        uint8_t t45 = gm_f_inferable_param_f80lrdi(t42, t43, t44);
                                        if (!t45) {
                                            goto gm_lb9;
                                        }
                                        gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t47 = gm_l3;
                                        uint8_t t48 = 0;
                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t47) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t47))) + i * 16, ((uint8_t *)&t46))) { t48 = 1; break; }
                                        uint8_t t49 = (uint8_t)(!t48);
                                        if (!t49) {
                                            goto gm_lb9;
                                        }
                                        {
                                            gm_b16_8 t50 = gm_l8;
                                            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                            void * t52 = gm_l0;
                                            void * t53 = gm_l9;
                                            gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t53) + 72));
                                            gm_b16_8 t55 = gm_f_span_text_sv6qv18(t52, GM_CONV(gm_cseahvg8v7p0vs, t54));
                                            gm_tfeab279c16rr t56;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t50);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t51);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t56 + 32), t55);
                                            gm_f_format_41hm2he((void *)&gm_l16, (void *)NULL, cx, NULL, &t56);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                        if (!t57) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 8, gm_srcrorgjlg51brd, 298, 23);
                                        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                                        gm_l8 = t58;
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcrorgjlg51brd, 296, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t59 = gm_l11;
                    uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                    uint64_t t62 = r60;
                    gm_l11 = t62;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t63 = gm_l0;
    gm_tl874t2atnlh3 t64 = gm_l6;
    gm_b16_8 t65 = gm_l8;
    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
    gm_b0_1 t67 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t63, t64, t66);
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
