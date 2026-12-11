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
typedef struct gm_cs3cuou245tr5f { _Bool f0; _Bool f1; _Bool f2; } gm_cs3cuou245tr5f;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint64_t a[3]; } gm_tc0nbpdhofi37;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t p1[7]; uint64_t f1; } gm_tphtgnn9vgkcv;
_Static_assert(sizeof(gm_cs3cuou245tr5f) == 3 && _Alignof(gm_cs3cuou245tr5f) == 1 && offsetof(gm_cs3cuou245tr5f, f0) == 0 && offsetof(gm_cs3cuou245tr5f, f1) == 1 && offsetof(gm_cs3cuou245tr5f, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tl874t2atnlh3 v1; } f1; } gm_t0u0j6voh3loe;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t p3[6]; gm_b16_8 f3; void * f4; void * f5; gm_tl874t2atnlh3 f6; uint8_t pe[4]; } gm_t24301fas1b2a;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { void * f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t63o49kghhc9t;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; } gm_t9rbkbpjtolar;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tc0nbpdhofi37) == 24 && _Alignof(gm_tc0nbpdhofi37) == 8 && offsetof(gm_tc0nbpdhofi37, a) == 0, "layout of `[3]usize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_tl874t2atnlh3 f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tfsuoomh8f1m3;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { void * f0; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tiacef8jroje2;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint64_t f0; uint32_t f1; uint8_t p2[4]; gm_tf5srh4mp4b3i f2; uint64_t f3; uint32_t f4; uint8_t p5[4]; uint64_t f5; gm_toh0ootodhjue f6; uint8_t pe[5]; } gm_tjhb0nuou5gid;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tndsf0a4f4lj0;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
_Static_assert(sizeof(gm_tphtgnn9vgkcv) == 16 && _Alignof(gm_tphtgnn9vgkcv) == 8 && offsetof(gm_tphtgnn9vgkcv, f0) == 0 && offsetof(gm_tphtgnn9vgkcv, f1) == 8, "layout of `(found: bool, at: usize)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v1; } f1; } gm_tt7ek1a8bopcl;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t0u0j6voh3loe) == 16 && _Alignof(gm_t0u0j6voh3loe) == 4 && offsetof(gm_t0u0j6voh3loe, f0) == 0 && offsetof(gm_t0u0j6voh3loe, f1) == 4, "layout of `Abort!Span`");
typedef struct { gm_tbgd14esf0jvi a[2]; } gm_t0vh9i8m50f41;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t24301fas1b2a) == 72 && _Alignof(gm_t24301fas1b2a) == 8 && offsetof(gm_t24301fas1b2a, f0) == 0 && offsetof(gm_t24301fas1b2a, f1) == 16 && offsetof(gm_t24301fas1b2a, f2) == 17 && offsetof(gm_t24301fas1b2a, f3) == 24 && offsetof(gm_t24301fas1b2a, f4) == 40 && offsetof(gm_t24301fas1b2a, f5) == 48 && offsetof(gm_t24301fas1b2a, f6) == 56, "layout of `FieldDecl`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v1; } f1; } gm_t4jn8fl3lmk5k;
_Static_assert(sizeof(gm_t63o49kghhc9t) == 24 && _Alignof(gm_t63o49kghhc9t) == 8 && offsetof(gm_t63o49kghhc9t, f0) == 0 && offsetof(gm_t63o49kghhc9t, f1) == 8, "layout of `Spread`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t9rbkbpjtolar) == 6 && _Alignof(gm_t9rbkbpjtolar) == 1 && offsetof(gm_t9rbkbpjtolar, f0) == 0 && offsetof(gm_t9rbkbpjtolar, f1) == 1 && offsetof(gm_t9rbkbpjtolar, f2) == 2 && offsetof(gm_t9rbkbpjtolar, f3) == 3 && offsetof(gm_t9rbkbpjtolar, f4) == 4 && offsetof(gm_t9rbkbpjtolar, f5) == 5, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword, Keyword)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v1; } f1; } gm_ta8qa3lgiolvh;
typedef struct { gm_tfsuoomh8f1m3 f0; uint8_t f1; uint8_t pe[7]; } gm_ta8ukqal7r82a;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?Punct`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_b16_8 f0; gm_tv2uf4leil5hq f1; } gm_taiafe1jasg4m;
typedef struct { gm_tndsf0a4f4lj0 f0; uint8_t f1; uint8_t pe[7]; } gm_taotsjen1vpbb;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; void * v1; } f1; } gm_tapdr2ag17fh7;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tfsuoomh8f1m3) == 40 && _Alignof(gm_tfsuoomh8f1m3) == 8 && offsetof(gm_tfsuoomh8f1m3, f0) == 0 && offsetof(gm_tfsuoomh8f1m3, f1) == 12 && offsetof(gm_tfsuoomh8f1m3, f2) == 16 && offsetof(gm_tfsuoomh8f1m3, f3) == 24, "layout of `AmbiguousTry`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; gm_b16_8 f2; gm_b16_8 f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tg8732ngbnf0p;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiacef8jroje2) == 40 && _Alignof(gm_tiacef8jroje2) == 8 && offsetof(gm_tiacef8jroje2, f0) == 0 && offsetof(gm_tiacef8jroje2, f1) == 8 && offsetof(gm_tiacef8jroje2, f2) == 24, "layout of `MatchExpr`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tjhb0nuou5gid) == 64 && _Alignof(gm_tjhb0nuou5gid) == 8 && offsetof(gm_tjhb0nuou5gid, f0) == 0 && offsetof(gm_tjhb0nuou5gid, f1) == 8 && offsetof(gm_tjhb0nuou5gid, f2) == 16 && offsetof(gm_tjhb0nuou5gid, f3) == 32 && offsetof(gm_tjhb0nuou5gid, f4) == 40 && offsetof(gm_tjhb0nuou5gid, f5) == 48 && offsetof(gm_tjhb0nuou5gid, f6) == 56, "layout of `Snapshot`");
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tndsf0a4f4lj0) == 48 && _Alignof(gm_tndsf0a4f4lj0) == 8 && offsetof(gm_tndsf0a4f4lj0, f0) == 0 && offsetof(gm_tndsf0a4f4lj0, f1) == 16 && offsetof(gm_tndsf0a4f4lj0, f2) == 24 && offsetof(gm_tndsf0a4f4lj0, f3) == 32, "layout of `Arm`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tnljbma3s3h16;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v1; } f1; } gm_toc4mrkn2e7o9;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt7ek1a8bopcl) == 24 && _Alignof(gm_tt7ek1a8bopcl) == 8 && offsetof(gm_tt7ek1a8bopcl, f0) == 0 && offsetof(gm_tt7ek1a8bopcl, f1) == 8, "layout of `Abort![]Attribute`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t f1; } gm_tt7vn9ehj0acr;
typedef struct { gm_b16_8 f0; gm_t08olq97rscn3 f1; } gm_tttd8uv612cnc;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t0vh9i8m50f41) == 64 && _Alignof(gm_t0vh9i8m50f41) == 8 && offsetof(gm_t0vh9i8m50f41, a) == 0, "layout of `[2]Edit`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; } gm_t41cj6gvba3r8;
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
typedef struct { gm_b16_8 f0; gm_tjsp7bhdn2e8j f1; uint8_t p2[5]; void * f2; } gm_t4d1qrgh0vnq1;
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4jn8fl3lmk5k) == 40 && _Alignof(gm_t4jn8fl3lmk5k) == 8 && offsetof(gm_t4jn8fl3lmk5k, f0) == 0 && offsetof(gm_t4jn8fl3lmk5k, f1) == 8, "layout of `Abort!Ident`");
typedef struct { gm_tjsp7bhdn2e8j f0; uint8_t f1; } gm_t6k157sild47t;
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; } gm_t72hb7duiv9b4;
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_ta8qa3lgiolvh) == 72 && _Alignof(gm_ta8qa3lgiolvh) == 8 && offsetof(gm_ta8qa3lgiolvh, f0) == 0 && offsetof(gm_ta8qa3lgiolvh, f1) == 8, "layout of `Abort!Binding`");
_Static_assert(sizeof(gm_ta8ukqal7r82a) == 48 && _Alignof(gm_ta8ukqal7r82a) == 8 && offsetof(gm_ta8ukqal7r82a, f0) == 0 && offsetof(gm_ta8ukqal7r82a, f1) == 40, "layout of `?AmbiguousTry`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taotsjen1vpbb v1; } f1; } gm_tad5e93bv0e6n;
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_taiafe1jasg4m) == 80 && _Alignof(gm_taiafe1jasg4m) == 8 && offsetof(gm_taiafe1jasg4m, f0) == 0 && offsetof(gm_taiafe1jasg4m, f1) == 16, "layout of `(attrs: []Attribute, binding: Binding)`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; gm_t3fcbuehh3bs2 f4; } gm_tak1k6bk5qcen;
_Static_assert(sizeof(gm_taotsjen1vpbb) == 56 && _Alignof(gm_taotsjen1vpbb) == 8 && offsetof(gm_taotsjen1vpbb, f0) == 0 && offsetof(gm_taotsjen1vpbb, f1) == 48, "layout of `ParsedArm`");
_Static_assert(sizeof(gm_tapdr2ag17fh7) == 48 && _Alignof(gm_tapdr2ag17fh7) == 8 && offsetof(gm_tapdr2ag17fh7, f0) == 0 && offsetof(gm_tapdr2ag17fh7, f1) == 8, "layout of `WhenElse`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tttd8uv612cnc v1; } f1; } gm_tb74r8q5tp5pa;
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t24301fas1b2a v0; gm_t7bjbmukv26e7 v1; } f1; } gm_tfc3oljlofib6;
_Static_assert(sizeof(gm_tg8732ngbnf0p) == 80 && _Alignof(gm_tg8732ngbnf0p) == 8 && offsetof(gm_tg8732ngbnf0p, f0) == 0 && offsetof(gm_tg8732ngbnf0p, f1) == 8 && offsetof(gm_tg8732ngbnf0p, f2) == 32 && offsetof(gm_tg8732ngbnf0p, f3) == 48 && offsetof(gm_tg8732ngbnf0p, f4) == 64, "layout of `UnionLit`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_t08olq97rscn3 v1; void * v2; gm_tlcl4u558l6p5 v3; void * v4; void * v5; void * v6; gm_tagc77imt2chm v7; gm_b16_8 v8; } f1; } gm_tjh3d0vamiv89;
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnljbma3s3h16 v0; gm_t7bjbmukv26e7 v1; gm_t63o49kghhc9t v2; } f1; } gm_tnc9an6m64suj;
_Static_assert(sizeof(gm_tnljbma3s3h16) == 64 && _Alignof(gm_tnljbma3s3h16) == 8 && offsetof(gm_tnljbma3s3h16, f0) == 0 && offsetof(gm_tnljbma3s3h16, f1) == 32 && offsetof(gm_tnljbma3s3h16, f2) == 40 && offsetof(gm_tnljbma3s3h16, f3) == 48, "layout of `Variant`");
_Static_assert(sizeof(gm_toc4mrkn2e7o9) == 48 && _Alignof(gm_toc4mrkn2e7o9) == 8 && offsetof(gm_toc4mrkn2e7o9, f0) == 0 && offsetof(gm_toc4mrkn2e7o9, f1) == 8, "layout of `Abort!Block`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
_Static_assert(sizeof(gm_tt7vn9ehj0acr) == 3 && _Alignof(gm_tt7vn9ehj0acr) == 1 && offsetof(gm_tt7vn9ehj0acr, f0) == 0 && offsetof(gm_tt7vn9ehj0acr, f1) == 2, "layout of `?BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_ttja7ii61nila;
typedef struct { gm_tapdr2ag17fh7 f0; uint8_t f1; uint8_t pe[7]; } gm_ttrm2ubqha4nn;
_Static_assert(sizeof(gm_tttd8uv612cnc) == 48 && _Alignof(gm_tttd8uv612cnc) == 8 && offsetof(gm_tttd8uv612cnc, f0) == 0 && offsetof(gm_tttd8uv612cnc, f1) == 16, "layout of `ParsedCond`");
_Static_assert(sizeof(gm_t41cj6gvba3r8) == 96 && _Alignof(gm_t41cj6gvba3r8) == 8 && offsetof(gm_t41cj6gvba3r8, f0) == 0 && offsetof(gm_t41cj6gvba3r8, f1) == 32 && offsetof(gm_t41cj6gvba3r8, f2) == 64, "layout of `(TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tjh3d0vamiv89 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t473rhe80jeqp;
_Static_assert(sizeof(gm_t4d1qrgh0vnq1) == 32 && _Alignof(gm_t4d1qrgh0vnq1) == 8 && offsetof(gm_t4d1qrgh0vnq1, f0) == 0 && offsetof(gm_t4d1qrgh0vnq1, f1) == 16 && offsetof(gm_t4d1qrgh0vnq1, f2) == 24, "layout of `(places: []Expr, op: AssignOp, value: ^Expr)`");
_Static_assert(sizeof(gm_t6k157sild47t) == 4 && _Alignof(gm_t6k157sild47t) == 1 && offsetof(gm_t6k157sild47t, f0) == 0 && offsetof(gm_t6k157sild47t, f1) == 3, "layout of `?AssignOp`");
_Static_assert(sizeof(gm_t72hb7duiv9b4) == 128 && _Alignof(gm_t72hb7duiv9b4) == 8 && offsetof(gm_t72hb7duiv9b4, f0) == 0 && offsetof(gm_t72hb7duiv9b4, f1) == 32 && offsetof(gm_t72hb7duiv9b4, f2) == 64 && offsetof(gm_t72hb7duiv9b4, f3) == 96, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind)`");
typedef struct { gm_ttja7ii61nila f0; uint8_t f1; uint8_t pe[7]; } gm_t9t5bnrf784qu;
_Static_assert(sizeof(gm_tad5e93bv0e6n) == 64 && _Alignof(gm_tad5e93bv0e6n) == 8 && offsetof(gm_tad5e93bv0e6n, f0) == 0 && offsetof(gm_tad5e93bv0e6n, f1) == 8, "layout of `Abort!ParsedArm`");
_Static_assert(sizeof(gm_tak1k6bk5qcen) == 160 && _Alignof(gm_tak1k6bk5qcen) == 8 && offsetof(gm_tak1k6bk5qcen, f0) == 0 && offsetof(gm_tak1k6bk5qcen, f1) == 32 && offsetof(gm_tak1k6bk5qcen, f2) == 64 && offsetof(gm_tak1k6bk5qcen, f3) == 96 && offsetof(gm_tak1k6bk5qcen, f4) == 128, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_tb74r8q5tp5pa) == 56 && _Alignof(gm_tb74r8q5tp5pa) == 8 && offsetof(gm_tb74r8q5tp5pa, f0) == 0 && offsetof(gm_tb74r8q5tp5pa, f1) == 8, "layout of `Abort!ParsedCond`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tfc3oljlofib6) == 80 && _Alignof(gm_tfc3oljlofib6) == 8 && offsetof(gm_tfc3oljlofib6, f0) == 0 && offsetof(gm_tfc3oljlofib6, f1) == 8, "layout of `StructMember`");
_Static_assert(sizeof(gm_tjh3d0vamiv89) == 40 && _Alignof(gm_tjh3d0vamiv89) == 8 && offsetof(gm_tjh3d0vamiv89, f0) == 0 && offsetof(gm_tjh3d0vamiv89, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; void * v13; void * v14; gm_t3mf58gv9kf3n v15; void * v16; gm_tlljg61a2ctgq v17; gm_t3mf58gv9kf3n v18; gm_tao63pk3r18v5 v19; gm_tioie2ju3q4ul v20; gm_tupk62cr6lbdu v21; void * v22; gm_tgtub0v94d5u5 v23; gm_tgtub0v94d5u5 v24; gm_tgtub0v94d5u5 v25; gm_t3mf58gv9kf3n v26; gm_t3mf58gv9kf3n v27; void * v28; void * v29; void * v30; void * v31; void * v32; gm_tpe1hv3fekn05 v33; void * v34; void * v35; gm_tibupt4dmcqai v36; void * v37; void * v38; void * v39; void * v40; void * v41; gm_t79rbdv4rafe5 v42; void * v43; gm_tchr52g0ema53 v44; gm_t1s75i08qtptd v45; gm_t3mf58gv9kf3n v46; gm_tet9guhev5r4u v47; } f1; } gm_tkb7965eurue0;
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
_Static_assert(sizeof(gm_tnc9an6m64suj) == 72 && _Alignof(gm_tnc9an6m64suj) == 8 && offsetof(gm_tnc9an6m64suj, f0) == 0 && offsetof(gm_tnc9an6m64suj, f1) == 8, "layout of `UnionMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnc9an6m64suj v1; } f1; } gm_tqkrpoda7f1eu;
typedef struct { void * f0; gm_t79rbdv4rafe5 f1; gm_ttrm2ubqha4nn f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tt2g4r14evejs;
_Static_assert(sizeof(gm_ttja7ii61nila) == 48 && _Alignof(gm_ttja7ii61nila) == 8 && offsetof(gm_ttja7ii61nila, f0) == 0 && offsetof(gm_ttja7ii61nila, f1) == 8, "layout of `IfElse`");
_Static_assert(sizeof(gm_ttrm2ubqha4nn) == 56 && _Alignof(gm_ttrm2ubqha4nn) == 8 && offsetof(gm_ttrm2ubqha4nn, f0) == 0 && offsetof(gm_ttrm2ubqha4nn, f1) == 48, "layout of `?WhenElse`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t473rhe80jeqp v1; } f1; } gm_t1tajo3o764rd;
typedef struct { gm_t473rhe80jeqp f0; void * f1; } gm_t3aktd3erfnkj;
_Static_assert(sizeof(gm_t473rhe80jeqp) == 64 && _Alignof(gm_t473rhe80jeqp) == 8 && offsetof(gm_t473rhe80jeqp, f0) == 0 && offsetof(gm_t473rhe80jeqp, f1) == 8 && offsetof(gm_t473rhe80jeqp, f2) == 48, "layout of `Pattern`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tt2g4r14evejs v1; } f1; } gm_t5q7g12jsm3oo;
typedef struct { gm_b16_8 f0; gm_t9t5bnrf784qu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t99g4dkn8rrfb;
_Static_assert(sizeof(gm_t9t5bnrf784qu) == 56 && _Alignof(gm_t9t5bnrf784qu) == 8 && offsetof(gm_t9t5bnrf784qu, f0) == 0 && offsetof(gm_t9t5bnrf784qu, f1) == 48, "layout of `?IfElse`");
typedef struct { gm_t1s75i08qtptd f0; gm_t473rhe80jeqp f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ta5f112mc5ooq;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tkb7965eurue0 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tjvju1g01nmsh;
_Static_assert(sizeof(gm_tkb7965eurue0) == 72 && _Alignof(gm_tkb7965eurue0) == 8 && offsetof(gm_tkb7965eurue0, f0) == 0 && offsetof(gm_tkb7965eurue0, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t473rhe80jeqp f0; void * f1; void * f2; } gm_tl63sg7qvj9at;
_Static_assert(sizeof(gm_tqkrpoda7f1eu) == 80 && _Alignof(gm_tqkrpoda7f1eu) == 8 && offsetof(gm_tqkrpoda7f1eu, f0) == 0 && offsetof(gm_tqkrpoda7f1eu, f1) == 8, "layout of `Abort!UnionMember`");
_Static_assert(sizeof(gm_tt2g4r14evejs) == 120 && _Alignof(gm_tt2g4r14evejs) == 8 && offsetof(gm_tt2g4r14evejs, f0) == 0 && offsetof(gm_tt2g4r14evejs, f1) == 8 && offsetof(gm_tt2g4r14evejs, f2) == 48 && offsetof(gm_tt2g4r14evejs, f3) == 104, "layout of `WhenStmt`");
typedef struct { gm_t473rhe80jeqp f0; uint8_t f1; uint8_t pe[7]; } gm_tu9pbadek2rhj;
_Static_assert(sizeof(gm_t1tajo3o764rd) == 72 && _Alignof(gm_t1tajo3o764rd) == 8 && offsetof(gm_t1tajo3o764rd, f0) == 0 && offsetof(gm_t1tajo3o764rd, f1) == 8, "layout of `Abort!Pattern`");
typedef struct { gm_t1s75i08qtptd f0; gm_tjvju1g01nmsh f1; uint8_t f2; uint8_t pe[7]; } gm_t210hqmf9borq;
_Static_assert(sizeof(gm_t3aktd3erfnkj) == 72 && _Alignof(gm_t3aktd3erfnkj) == 8 && offsetof(gm_t3aktd3erfnkj, f0) == 0 && offsetof(gm_t3aktd3erfnkj, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
_Static_assert(sizeof(gm_t5q7g12jsm3oo) == 128 && _Alignof(gm_t5q7g12jsm3oo) == 8 && offsetof(gm_t5q7g12jsm3oo, f0) == 0 && offsetof(gm_t5q7g12jsm3oo, f1) == 8, "layout of `Abort!WhenStmt`");
_Static_assert(sizeof(gm_t99g4dkn8rrfb) == 88 && _Alignof(gm_t99g4dkn8rrfb) == 8 && offsetof(gm_t99g4dkn8rrfb, f0) == 0 && offsetof(gm_t99g4dkn8rrfb, f1) == 16 && offsetof(gm_t99g4dkn8rrfb, f2) == 72, "layout of `IfExpr`");
_Static_assert(sizeof(gm_ta5f112mc5ooq) == 120 && _Alignof(gm_ta5f112mc5ooq) == 8 && offsetof(gm_ta5f112mc5ooq, f0) == 0 && offsetof(gm_ta5f112mc5ooq, f1) == 40 && offsetof(gm_ta5f112mc5ooq, f2) == 104, "layout of `PatArg`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t3aktd3erfnkj v0; void * v1; } f1; } gm_tbt8l7se91k63;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjvju1g01nmsh v1; } f1; } gm_tghfakulimdv5;
_Static_assert(sizeof(gm_tjvju1g01nmsh) == 96 && _Alignof(gm_tjvju1g01nmsh) == 8 && offsetof(gm_tjvju1g01nmsh, f0) == 0 && offsetof(gm_tjvju1g01nmsh, f1) == 8 && offsetof(gm_tjvju1g01nmsh, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_tl63sg7qvj9at) == 80 && _Alignof(gm_tl63sg7qvj9at) == 8 && offsetof(gm_tl63sg7qvj9at, f0) == 0 && offsetof(gm_tl63sg7qvj9at, f1) == 64 && offsetof(gm_tl63sg7qvj9at, f2) == 72, "layout of `(pat: Pattern, value: ^Expr, fallback: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taiafe1jasg4m v0; gm_t4d1qrgh0vnq1 v1; void * v2; gm_tgtub0v94d5u5 v3; void * v4; gm_t43d6nbdfap6p v5; gm_tl63sg7qvj9at v6; gm_t79rbdv4rafe5 v7; } f1; } gm_tlkcd2an9gatb;
_Static_assert(sizeof(gm_tu9pbadek2rhj) == 72 && _Alignof(gm_tu9pbadek2rhj) == 8 && offsetof(gm_tu9pbadek2rhj, f0) == 0 && offsetof(gm_tu9pbadek2rhj, f1) == 64, "layout of `?Pattern`");
_Static_assert(sizeof(gm_t210hqmf9borq) == 144 && _Alignof(gm_t210hqmf9borq) == 8 && offsetof(gm_t210hqmf9borq, f0) == 0 && offsetof(gm_t210hqmf9borq, f1) == 40 && offsetof(gm_t210hqmf9borq, f2) == 136, "layout of `TupleElem`");
_Static_assert(sizeof(gm_tbt8l7se91k63) == 80 && _Alignof(gm_tbt8l7se91k63) == 8 && offsetof(gm_tbt8l7se91k63, f0) == 0 && offsetof(gm_tbt8l7se91k63, f1) == 8, "layout of `CondPart`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlkcd2an9gatb f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_te4hbpnf5nka0;
_Static_assert(sizeof(gm_tghfakulimdv5) == 104 && _Alignof(gm_tghfakulimdv5) == 8 && offsetof(gm_tghfakulimdv5, f0) == 0 && offsetof(gm_tghfakulimdv5, f1) == 8, "layout of `Abort!Expr`");
_Static_assert(sizeof(gm_tlkcd2an9gatb) == 120 && _Alignof(gm_tlkcd2an9gatb) == 8 && offsetof(gm_tlkcd2an9gatb, f0) == 0 && offsetof(gm_tlkcd2an9gatb, f1) == 8, "layout of `StmtKind`");
typedef struct { gm_tlkcd2an9gatb f0; uint8_t f1; uint8_t pe[7]; } gm_tn7kidprbh6i3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tlkcd2an9gatb v1; } f1; } gm_togpcjmf3fvtg;
_Static_assert(sizeof(gm_te4hbpnf5nka0) == 144 && _Alignof(gm_te4hbpnf5nka0) == 8 && offsetof(gm_te4hbpnf5nka0, f0) == 0 && offsetof(gm_te4hbpnf5nka0, f1) == 8 && offsetof(gm_te4hbpnf5nka0, f2) == 128, "layout of `Stmt`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn7kidprbh6i3 v1; } f1; } gm_tikd80p3n6gev;
_Static_assert(sizeof(gm_tn7kidprbh6i3) == 128 && _Alignof(gm_tn7kidprbh6i3) == 8 && offsetof(gm_tn7kidprbh6i3, f0) == 0 && offsetof(gm_tn7kidprbh6i3, f1) == 120, "layout of `?StmtKind`");
_Static_assert(sizeof(gm_togpcjmf3fvtg) == 128 && _Alignof(gm_togpcjmf3fvtg) == 8 && offsetof(gm_togpcjmf3fvtg, f0) == 0 && offsetof(gm_togpcjmf3fvtg, f1) == 8, "layout of `Abort!StmtKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_te4hbpnf5nka0 v1; } f1; } gm_tp2ggrdijaa14;
_Static_assert(sizeof(gm_tikd80p3n6gev) == 136 && _Alignof(gm_tikd80p3n6gev) == 8 && offsetof(gm_tikd80p3n6gev, f0) == 0 && offsetof(gm_tikd80p3n6gev, f1) == 8, "layout of `Abort!?StmtKind`");
_Static_assert(sizeof(gm_tp2ggrdijaa14) == 152 && _Alignof(gm_tp2ggrdijaa14) == 8 && offsetof(gm_tp2ggrdijaa14, f0) == 0 && offsetof(gm_tp2ggrdijaa14, f1) == 8, "layout of `Abort!Stmt`");
struct gm_fr_add_fix_edits_em0b48a {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b0_1 ret;
};
struct gm_fr_after_brace_899jftv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_54906rm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_eof_ebcpkv0 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_kw_p0r3sr9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_word_18dnh5f {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_attributed_binding_ahead_k9noef4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_block_of_svjcjuv {
    gm_frame h;
    gm_tjvju1g01nmsh l1; /* e */
    gm_t79rbdv4rafe5 l2; /* b */
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_t79rbdv4rafe5 ret;
};
struct gm_fr_box_j4urmed {
    gm_frame h;
    gm_tjvju1g01nmsh l0; /* e */
    void * ret;
};
struct gm_fr_bump_q2i40re {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* t */
    gm_tm4pc0emhrv1g ret;
};
struct gm_fr_case_block_ahead_aoragsv {
    gm_frame h;
    gm_tjhb0nuou5gid l1; /* snap */
    uint8_t ret;
};
struct gm_fr_closer_kind_hthnvd4 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_cond_seq_last_semi_dg5dnnc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_cond_seq_last_semi_from_u5uv59c {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_deny_in_head_06d9o22 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_eat_kw_tvv0v3e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_eat_qmock9g {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_empty_slice_3jt8vgk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3v2gjd4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_65q32rn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7t4k5u0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8ckfo47 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_atlcs4j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d53jqcq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dgpnm3t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ojer7i1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s801pu6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_u4e74ha {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_end_member_14ofua7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_expr_dhdi86k {
    gm_frame h;
    gm_tjvju1g01nmsh ret;
};
struct gm_fr_expected_5famfb9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_1eek7pr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_nkql463 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fail_e5kqpus {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_da992gp {
    gm_frame h;
    gm_t473rhe80jeqp l0; /* pat */
    gm_t1tajo3o764rd ret;
};
struct gm_fr_fn_ea33ol4 {
    gm_frame h;
    gm_t473rhe80jeqp l0; /* pat */
    gm_t1tajo3o764rd ret;
};
struct gm_fr_fn_tu3vj8s {
    gm_frame h;
    gm_tnc9an6m64suj l0; /* m */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_format_3nkc0o4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_681ria4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_77urtpo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97n5glo {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_a4tb3dj {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_l794u8n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rr0bp0v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_generic_type_function_r93le2n {
    gm_frame h;
    void * ret;
};
struct gm_fr_has_offset_9nleua7 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_in_first_column_9a683qs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_k239kpg {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_leave_rb20u32 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_line_break_in_78l5b4t {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_18sm81j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_3odrho7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_58nr42v {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fvvkq82 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_g2q4cds {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jekodor {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jfj8aoh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_mho6jfm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_taqq58r {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v5d1o9b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lo_fp82gt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_missing_semi_ovd1mee {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_b0_1 ret;
};
struct gm_fr_mk_expr_53qj7nd {
    gm_frame h;
    gm_tkb7965eurue0 l1; /* k */
    gm_tjvju1g01nmsh ret;
};
struct gm_fr_next_id_a7upaf4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_nth_c0r2nvs {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_nth_is_3fgqmcb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_nth_is_kw_4i9ruj5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_opener_kind_va0a5au {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_paren_has_colon_oeh66f1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_parse_arm_revised_ndkgrfu {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l2; /* pats */
    gm_t473rhe80jeqp l4; /* alt */
    gm_tjvju1g01nmsh l6; /* body */
    gm_tad5e93bv0e6n ret;
};
struct gm_fr_parse_arms_24fl9da {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* arms */
    gm_b16_8 ret;
};
struct gm_fr_parse_body_ceee9qv {
    gm_frame h;
    gm_te4hbpnf5nka0 l1; /* s */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_branch_cq0ln75 {
    gm_frame h;
    gm_toc4mrkn2e7o9 ret;
};
struct gm_fr_parse_case_block_qu5q0eo {
    gm_frame h;
    gm_tjvju1g01nmsh l1; /* lhs */
    gm_tjvju1g01nmsh l8; /* m */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_cond_revised_f06crea {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_tb74r8q5tp5pa ret;
};
struct gm_fr_parse_elem_0jqgk59 {
    gm_frame h;
    gm_tlkcd2an9gatb l2; /* k */
    gm_tp2ggrdijaa14 ret;
};
struct gm_fr_parse_elem_kind_fblajg1 {
    gm_frame h;
    gm_te4hbpnf5nka0 l3; /* body */
    gm_tlkcd2an9gatb l5; /* k */
    gm_tjvju1g01nmsh l6; /* lhs */
    gm_trqfvmjtt4sij l9; /* places */
    gm_t210hqmf9borq l13; /* e */
    gm_togpcjmf3fvtg ret;
};
struct gm_fr_parse_enum_lit_mkbb9c6 {
    gm_frame h;
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_enum_member_14c8lv3 {
    gm_frame h;
    gm_tqkrpoda7f1eu ret;
};
struct gm_fr_parse_enum_members_ghjk74u {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_parse_if_revised_2gdqb93 {
    gm_frame h;
    gm_tttd8uv612cnc l2; /* c */
    gm_trqfvmjtt4sij l3; /* branches */
    gm_t9t5bnrf784qu l4; /* else_ */
    gm_tjvju1g01nmsh l8; /* e */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_logic_revised_l8koitp {
    gm_frame h;
    gm_tjvju1g01nmsh l2; /* lhs */
    gm_ta8ukqal7r82a l5; /* try_x */
    gm_tjvju1g01nmsh l8; /* body */
    gm_tjvju1g01nmsh l10; /* rhs */
    gm_tjvju1g01nmsh l11; /* rhs */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_operand_o8cn39s {
    gm_frame h;
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_pattern_binding_llafqnj {
    gm_frame h;
    void * l0; /* p */
    gm_t473rhe80jeqp l1; /* pat */
    gm_tjvju1g01nmsh l5; /* value */
    gm_tjvju1g01nmsh l6; /* fallback */
    gm_tv2uf4leil5hq l9; /* b */
    gm_tikd80p3n6gev ret;
};
struct gm_fr_parse_payload_vjr72b5 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* elems */
    gm_trqfvmjtt4sij l5; /* names */
    gm_tjvju1g01nmsh l6; /* ty */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_resume_revised_3sehked {
    gm_frame h;
    gm_tjvju1g01nmsh l3; /* k */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_seq_expr_6up60aa {
    gm_frame h;
    gm_te4hbpnf5nka0 l2; /* first */
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_seq_until_4te5n7g {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_te4hbpnf5nka0 l7; /* s */
    gm_b16_8 ret;
};
struct gm_fr_parse_struct_members_rj26glk {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_parse_top_destructuring_d6r08d8 {
    gm_frame h;
    gm_tn7kidprbh6i3 l2; /* k */
    gm_tv2uf4leil5hq l3; /* b */
    gm_ta8qa3lgiolvh ret;
};
struct gm_fr_parse_untagged_union_6vrru2r {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* ms */
    gm_tfc3oljlofib6 l8; /* f */
    gm_t24301fas1b2a l9; /* fd */
    gm_t7bjbmukv26e7 l13; /* w */
    gm_tjvju1g01nmsh l15; /* u */
    gm_trqfvmjtt4sij l16; /* attrs */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_parse_while_revised_hqpdp79 {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_tttd8uv612cnc l4; /* c */
    gm_t79rbdv4rafe5 l5; /* body */
    gm_tjvju1g01nmsh l7; /* brk */
    gm_trqfvmjtt4sij l8; /* branches */
    gm_tjvju1g01nmsh l9; /* test */
    gm_t79rbdv4rafe5 l10; /* loop_body */
    gm_tjvju1g01nmsh l11; /* always */
    gm_trqfvmjtt4sij l12; /* parts */
    gm_togpcjmf3fvtg ret;
};
struct gm_fr_pattern_binds_ahead_o32bumc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_plain_names_j487325 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* names */
    gm_ta5f112mc5ooq l5; /* a */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_push_0ie7e7i {
    gm_frame h;
    gm_tcuumjkg5eni6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_0o3323p {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_9cfi95o {
    gm_frame h;
    gm_tkacitepg5fk0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud {
    gm_frame h;
    gm_te4hbpnf5nka0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_tjvju1g01nmsh l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp {
    gm_frame h;
    gm_tbt8l7se91k63 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_imcrlr1 {
    gm_frame h;
    gm_tnc9an6m64suj l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_l8mrumu {
    gm_frame h;
    gm_t210hqmf9borq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_nnonkr8 {
    gm_frame h;
    gm_t473rhe80jeqp l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s5rtia7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_recover_revised_from_cf0d58n {
    gm_frame h;
    gm_tm4pc0emhrv1g l6; /* t */
    gm_b0_1 ret;
};
struct gm_fr_recover_revised_ijo1rj5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_recover_to_declaration_vusmie8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_47d6kh3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4bta8ne {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_58vn30g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_igbb8pf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j84rt9h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_jjvqg83 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ljd0ph4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_mpcpo9p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_urfcki5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_ambiguous_try_9uehp8h {
    gm_frame h;
    gm_ta8ukqal7r82a l1; /* a */
    gm_tfsuoomh8f1m3 l3; /* t */
    gm_t4gut2c9fj1kt l5; /* d */
    gm_t0vh9i8m50f41 l6; /* <temporary array> */
    gm_t0vh9i8m50f41 l7; /* <temporary array> */
    gm_b0_1 ret;
};
struct gm_fr_report_diag_big1nsf {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_report_djvi2hf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_restore_12su1qd {
    gm_frame h;
    gm_tjhb0nuou5gid l1; /* s */
    gm_b0_1 ret;
};
struct gm_fr_set_restr_p85qqmv {
    gm_frame h;
    gm_toh0ootodhjue ret;
};
struct gm_fr_shrink_to_lo_iok07dh {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_bm4ll8d {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_from_1sqap0o {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_starts_block_like_8e0988t {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmt_expr_vt80l79 {
    gm_frame h;
    gm_te4hbpnf5nka0 l1; /* s */
    gm_t79rbdv4rafe5 l3; /* b */
    gm_trqfvmjtt4sij l4; /* stmts */
    gm_tjvju1g01nmsh ret;
};
struct gm_fr_suppress_sdgq6qj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tok_ai6sc12 {
    gm_frame h;
    void * ret;
};
struct gm_fr_truncate_vir0vu7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsuppress_722t1fb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_while_expr_9jutp78 {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_tlkcd2an9gatb l4; /* k */
    gm_trqfvmjtt4sij l6; /* stmts */
    gm_tghfakulimdv5 ret;
};
struct gm_fr_with_type_params_dmc83ba {
    gm_frame h;
    void * ret;
};
struct gm_fr_wrap_prefix_1ubklhi {
    gm_frame h;
    gm_tjvju1g01nmsh l2; /* e */
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_tjvju1g01nmsh ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqcdhc1ipuua(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b);
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b);
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_after_brace_899jftv(void * a0);
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_eof_ebcpkv0(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint8_t gm_f_at_reported_kw_name_it872te(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_attributed_binding_ahead_k9noef4(void * a0);
__attribute__((aligned(4))) void gm_f_binary_41fr5r5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3);
__attribute__((aligned(4))) gm_tphtgnn9vgkcv gm_f_binary_search_qri8aft(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_binding_ahead_cjedtav(void * a0);
__attribute__((aligned(4))) void gm_f_block_of_svjcjuv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_case_block_ahead_aoragsv(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_closer_kind_hthnvd4(const void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_closer_kind_hthnvd4_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_dg5dnnc(void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_from_u5uv59c(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7t4k5u0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d53jqcq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojer7i1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u4e74ha(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_member_14ofua7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_taari1s0m51a7 a1, uint8_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_enter_5bf793b(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_error_expr_dhdi86k(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_expect_terminator_f7kp9sk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_fn_da992gp(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_fn_ea33ol4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_mgo9rj5(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_pehop12(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_tu3vj8s(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3nkc0o4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_77urtpo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4tb3dj(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l794u8n(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rr0bp0v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void * gm_f_generic_type_function_r93le2n(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_offset_9nleua7(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_in_first_column_9a683qs(void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_line_break_in_78l5b4t(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_list_18sm81j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_3odrho7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g2q4cds(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_taqq58r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_missing_semi_ovd1mee(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2);
__attribute__((aligned(4))) void * gm_f_new_0oj2e9g(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_jpqes5m(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lrokjci(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_qlsqbft(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ulodmu9(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0);
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_kw_4i9ruj5(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) uint8_t gm_f_nth_is_name_oqhoobd(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_opener_kind_va0a5au(const void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_opener_kind_va0a5au_c(gm_t3fcbuehh3bs2 a0);
__attribute__((aligned(4))) uint8_t gm_f_paren_has_colon_oeh66f1(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_paren_is_param_list_0bbahvv(void * a0);
__attribute__((aligned(4))) void gm_f_parens_0pje0fd(void *gm_out, uint32_t a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_parse_arm_revised_ndkgrfu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_binding_ojaae7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_expr_0j6b78q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_body_ceee9qv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_branch_cq0ln75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_case_block_qu5q0eo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_ts6oqppjh0ba3 a2);
__attribute__((aligned(4))) void gm_f_parse_cond_6sk4htm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_revised_f06crea(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_decl_ident_31rb1id(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_decl_params_ftnplpo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_elem_0jqgk59(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_elem_kind_fblajg1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_enum_member_14c8lv3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_for_q8vk3da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_head_expr_6sofdhn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_ident_n2c6b75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_if_revised_2gdqb93(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_labeled_block_s1cpmi0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_logic_revised_l8koitp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_not_a8b3gjf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_operand_o8cn39s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_pattern_binding_llafqnj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_pattern_mggn9o4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_payload_vjr72b5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_primary_1vvr4ji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_resume_revised_3sehked(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_seq_until_4te5n7g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_top_destructuring_d6r08d8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_when_stmt_a9ra0gh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_where_opt_a5p2ja6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_while_revised_hqpdp79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_pattern_binds_ahead_o32bumc(void * a0);
__attribute__((aligned(4))) void gm_f_plain_names_j487325(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_punct_text_ov4r40u(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_imcrlr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_recover_revised_from_cf0d58n(void * a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) void gm_f_recover_revised_ijo1rj5(void * a0);
__attribute__((aligned(4))) void gm_f_recover_to_declaration_vusmie8(void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mpcpo9p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_reject_assign_after_cond_utj4j69(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_ambiguous_try_9uehp8h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_restore_12su1qd(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_lo_iok07dh(gm_cseahvg8v7p0vs a0);
__attribute__((aligned(4))) void gm_f_snapshot_g4eb69q(void *gm_out, void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_speculate_j6q99ri(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_starts_block_like_8e0988t(void * a0);
__attribute__((aligned(4))) void gm_f_stmt_expr_vt80l79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_suppress_sdgq6qj(void * a0);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_vir0vu7(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_unsuppress_722t1fb(void * a0);
__attribute__((aligned(4))) void gm_f_while_expr_9jutp78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_with_type_params_dmc83ba(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_wrap_prefix_1ubklhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
extern uint8_t gm_kaipv6bq7ni[40] __attribute__((aligned(8)));
extern uint8_t gm_kdar3pau1ak[40] __attribute__((aligned(8)));
extern uint8_t gm_kh2p6djtm8j[40] __attribute__((aligned(8)));
extern uint8_t gm_kidl9jriqcl[40] __attribute__((aligned(8)));
extern uint8_t gm_kng8rs5fl5g[40] __attribute__((aligned(8)));
extern uint8_t gm_kr9l279gtl5[40] __attribute__((aligned(8)));
extern uint8_t gm_ktgrr8g0dl5[40] __attribute__((aligned(8)));
extern uint8_t gm_ktm1jjocrqq[40] __attribute__((aligned(8)));
extern const uint8_t gm_s007q61b9uph0[33];
extern const uint8_t gm_s12o1r7qdgr7d[32];
extern const uint8_t gm_s1757p1g7h4me[42];
extern const uint8_t gm_s1pvh8pfrs3ir[7];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_s2pa39hqq5hrk[12];
extern const uint8_t gm_s81l5nfn343vd[49];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_s8qn6r2vquv2d[24];
extern const uint8_t gm_s920dpvvv6cej[4];
extern const uint8_t gm_s97q11qpdjac4[16];
extern const uint8_t gm_sa4plaoqbs4lg[21];
extern const uint8_t gm_sapag1m4a00vt[16];
extern const uint8_t gm_sb4luagqqd8ft[68];
extern const uint8_t gm_sci97eob80e74[11];
extern const uint8_t gm_scnb11g2ghrd0[35];
extern const uint8_t gm_scr7nb74j7vhg[41];
extern const uint8_t gm_scvbgrionqh1g[75];
extern const uint8_t gm_se7h6nse0tc33[26];
extern const uint8_t gm_sesv28ieetg4r[32];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfuh3dki1la7r[32];
extern const uint8_t gm_sh4j9m5v9u1gn[34];
extern const uint8_t gm_shvmhnpf30fnm[33];
extern const uint8_t gm_si5ddoul1aupc[46];
extern const uint8_t gm_sil55316v69r8[23];
extern const uint8_t gm_sitbu884cbr46[96];
extern const uint8_t gm_skprsag8qovlp[22];
extern const uint8_t gm_skusvrbuvvp37[13];
extern const uint8_t gm_sl4ar79uq2fob[99];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_snemlnnsbdb13[46];
extern const uint8_t gm_sngjtfmf0m9iv[21];
extern const uint8_t gm_so7em1q8clnib[8];
extern const uint8_t gm_sombnbe01pd71[10];
extern const uint8_t gm_sp37n01cv12uv[31];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const uint8_t gm_sq5grn4267090[63];
extern const uint8_t gm_sqi8p231a61h6[12];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcgfglnv8p059r[];
extern const char gm_srcjul7t27t93fh[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_srde9g7jkr6t8[19];
extern const uint8_t gm_srk1d80eamfhd[15];
extern const uint8_t gm_ss17pl6c176vq[21];
extern const uint8_t gm_st92e02eptd2q[50];
extern const uint8_t gm_stiq93pl2lh51[112];
extern const uint8_t gm_stjafkt8gs4e7[13];
extern const uint8_t gm_su5aphvk91ma7[44];
extern const uint8_t gm_suuv0qpi4v4e4[8];
extern const gm_tmpl gm_tpl7jcipkfrf2s5;
extern const gm_tmpl gm_tplee1qkrn1cq16;
extern const gm_tmpl gm_tplg2qlrjk1sunc;
extern const gm_tmpl gm_tpljtd2ora02kne;
extern const gm_tmpl gm_tplng9oodjda6bg;
extern const gm_tmpl gm_tplp6jg18c6b0t9;
extern const gm_tmpl gm_tplpqhpj0im1h7j;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqbihgc69jv3(a + 0, b + 0)) return false;
    if (!gm_eqk7n1cdvnss(a + 16, b + 16)) return false;
    return true;
}
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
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
inline bool gm_eqcdhc1ipuua(const uint8_t *a, const uint8_t *b) {
    if (a[2] != b[2]) return false;
    return !a[2] || gm_eqbqb4gb1d92(a, b);
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)2) return gm_eq2ceic3f8rp(a + 8, b + 8);
    if (ta == (uint8_t)3) return gm_eqrv7v3j3o54(a + 8, b + 8);
    if (ta == (uint8_t)4) return gm_eqpa2btif7eh(a + 8, b + 8);
    if (ta == (uint8_t)5) return gm_eqbdg26q4aml(a + 8, b + 8);
    if (ta == (uint8_t)6) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)7) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)8) return gm_eqv3tj1pu43g(a + 8, b + 8);
    return true;
}
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_edits_em0b48a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_add_fix_edits_em0b48a F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* message */
    gm_b16_8 gm_l2; /* edits */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_jekodor((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t4 = gm_l2;
    gm_b0_1 t5 = gm_f_extend_1eek7pr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t6 = gm_l0;
        void * t7 = (void *)(((uint8_t *)t6) + 120);
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
        gm_tl7hpf5nlilqq t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t10 + 16), t9);
        gm_b0_1 t11 = gm_f_push_0o3323p((void *)NULL, cx, NULL, t7, &t10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_54906rm F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)8ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_eof_ebcpkv0(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_eof_ebcpkv0 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)((t4 == ((uint8_t)10ULL)));
    gm_t3fcbuehh3bs2 t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_kw_p0r3sr9 F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)2ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_word_18dnh5f F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* word */
    gm_b16_8 gm_l2; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    void * t5 = gm_l0;
    gm_f_nth_c0r2nvs((void *)&gm_l4, t5, ((uint64_t)0ULL));
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_b16_8 t9 = gm_l2;
            gm_b16_8 t10 = gm_l1;
            uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcuiab49hlgv7g, 179, 58);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kng8rs5fl5g)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bump_q2i40re F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_f_tok_ai6sc12(t2);
        memmove(((uint8_t *)&F.l1), ((uint8_t *)t3), 48);
    }
    {
        uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t5 = (uint8_t)(!(t4 == ((uint8_t)10ULL)));
        gm_t3fcbuehh3bs2 t6 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
        gm_t3fcbuehh3bs2 t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)10ULL));
        if (t5) {
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 72));
            uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 145, 9);
            uint64_t t13 = r11;
            GM_ST(uint64_t, (((uint8_t *)t8) + 72), t13);
            {
                uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t15 = (uint8_t)(!(t14 == ((uint8_t)9ULL)));
                gm_t3fcbuehh3bs2 t16 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
                gm_t3fcbuehh3bs2 t17;
                GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t17 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t17 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t17 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)9ULL));
                if (t15) {
                    void * t18 = gm_l0;
                    uint32_t t19 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 32) + 8));
                    GM_ST(uint32_t, (((uint8_t *)t18) + 80), t19);
                }
            }
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_dg5dnnc(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cond_seq_last_semi_dg5dnnc F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 72));
    gm_tf5srh4mp4b3i t5 = gm_f_cond_seq_last_semi_from_u5uv59c(t2, t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_deny_in_head_06d9o22(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_deny_in_head_06d9o22 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 128));
    if (t3) {
        void * t4 = gm_l0;
        void * t5 = gm_l0;
        gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t5));
        gm_b16_8 t7 = gm_l1;
        gm_tnpifv20irnph t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
        gm_b16_8 t9 = gm_f_format_3nkc0o4((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t4, t6, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9qkh0rsooc8d t12;
        ((uint8_t *)&t12)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t12 + 1), GM_ZERO(gm_b0_1));
        F.ret = t12;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t13;
    ((uint8_t *)&t13)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t13 + 1), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_kw_tvv0v3e F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_kw_p0r3sr9(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_qmock9g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3jt8vgk F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3v2gjd4 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_65q32rn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7t4k5u0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7t4k5u0 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8ckfo47 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atlcs4j F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d53jqcq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d53jqcq F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dgpnm3t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dgpnm3t F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s801pu6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_u4e74ha(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_u4e74ha F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
inline __attribute__((aligned(4))) void gm_f_error_expr_dhdi86k(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_error_expr_dhdi86k F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_tkb7965eurue0 t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)51ULL));
    gm_f_mk_expr_53qj7nd((void *)&(*(gm_tjvju1g01nmsh *)gm_out), t2, &t4, GM_CONV(gm_cseahvg8v7p0vs, t3));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t2, t4, t11);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_1eek7pr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_1eek7pr F;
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
        gm_b0_1 t15 = gm_f_regrow_urfcki5((void *)NULL, cx, NULL, t12, t13, t14);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463 F;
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
        gm_b0_1 t15 = gm_f_regrow_h08har5((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 144)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 144);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3nkc0o4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3nkc0o4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1757p1g7h4me));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplg2qlrjk1sunc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_77urtpo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_77urtpo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sngjtfmf0m9iv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpqhpj0im1h7j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97n5glo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_97n5glo F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scvbgrionqh1g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(74));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplp6jg18c6b0t9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4tb3dj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_a4tb3dj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shvmhnpf30fnm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplng9oodjda6bg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l794u8n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l794u8n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s81l5nfn343vd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplee1qkrn1cq16), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rr0bp0v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rr0bp0v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss17pl6c176vq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7jcipkfrf2s5), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_offset_9nleua7(gm_b16_8 a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_offset_9nleua7 F;
    gm_b16_8 gm_l0; /* xs */
    uint32_t gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tphtgnn9vgkcv gm_l2;
    gm_b16_8 t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_tphtgnn9vgkcv t4 = gm_f_binary_search_qri8aft(t2, t3);
    gm_l2 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_k239kpg F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    memmove(gm_out, ((uint8_t *)t3), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_leave_rb20u32 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 132));
    uint32_t r5; bool o6 = __builtin_sub_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 446, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 132), t7);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_18sm81j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_18sm81j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_atlcs4j();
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
inline __attribute__((aligned(4))) void gm_f_list_3odrho7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_3odrho7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d53jqcq();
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4();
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
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fvvkq82 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8ckfo47();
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
inline __attribute__((aligned(4))) void gm_f_list_g2q4cds(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g2q4cds F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_u4e74ha();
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
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jekodor F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s801pu6();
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
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jfj8aoh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7t4k5u0();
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
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mho6jfm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_65q32rn();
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
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lo_fp82gt4 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 gm_l1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l1 = t3;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mk_expr_53qj7nd F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = GM_CONV(gm_tl874t2atnlh3, a2);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_next_id_a7upaf4(t2);
    gm_tl874t2atnlh3 t4 = gm_l2;
    gm_tkb7965eurue0 t5 = GM_LD(gm_tkb7965eurue0, ((uint8_t *)&F.l1));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 92, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 0), t3);
    GM_ST(gm_tkb7965eurue0, ((uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 8), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_tjvju1g01nmsh *)gm_out) + 80), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_id_a7upaf4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* id */
    void * gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)t3));
    gm_l1 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 56));
    void * t7 = (void *)((uint8_t *)t6);
    gm_l2 = t7;
    void * t8 = gm_l2;
    void * t9 = gm_l2;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint32_t r11; bool o12 = __builtin_add_overflow(t10, ((uint32_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 455, 5);
    uint32_t t13 = r11;
    GM_ST(uint32_t, ((uint8_t *)t8), t13);
    uint32_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_c0r2nvs F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_add_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 134, 70);
    uint64_t t10 = r8;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 134, 85);
    uint64_t t15 = r13;
    uint64_t t16 = (t10 < t15 ? t10 : t15);
    if ((uintptr_t)t16 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t16, t4, gm_srcuiab49hlgv7g, 134, 62);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t16 * 48), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_3fgqmcb F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t3fcbuehh3bs2 t4;
    gm_f_nth_c0r2nvs((void *)&t4, t2, t3);
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t8), ((uint8_t *)&t5));
    }
    uint8_t t9 = (uint8_t)(t7);
    gm_t3fcbuehh3bs2 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t5);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_kw_4i9ruj5(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_kw_4i9ruj5 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t3fcbuehh3bs2 t4;
    gm_f_nth_c0r2nvs((void *)&t4, t2, t3);
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t8), ((uint8_t *)&t5));
    }
    uint8_t t9 = (uint8_t)(t7);
    gm_t3fcbuehh3bs2 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t5);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arms_24fl9da F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_58nr42v((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s8m5q4i8uoe5j));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_pehop12, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_members_ghjk74u F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_g2q4cds((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sombnbe01pd71));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_tu3vj8s, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) void gm_f_parse_operand_o8cn39s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_operand_o8cn39s F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 33u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 216));
    if (t3) {
        void * t4 = gm_l0;
        gm_f_parse_body_ceee9qv((void *)&(*(gm_tghfakulimdv5 *)gm_out), (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t5 = gm_l0;
    gm_f_parse_expr_bkb2n6e((void *)&(*(gm_tghfakulimdv5 *)gm_out), (void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_struct_members_rj26glk(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_struct_members_rj26glk F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_3odrho7((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s2pa39hqq5hrk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_mgo9rj5, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0o3323p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0o3323p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dgpnm3t();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_58vn30g((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9cfi95o(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9cfi95o F;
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
        gm_b16_8 t9 = gm_f_empty_slice_atlcs4j();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_jjvqg83((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud F;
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
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)&F.l1), 144);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_imcrlr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_imcrlr1 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_u4e74ha();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_mpcpo9p((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)&F.l1), 72);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l8mrumu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8ckfo47();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_47d6kh3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nnonkr8 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7t4k5u0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j84rt9h((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)&F.l1), 64);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5rtia7 F;
    void * gm_l0; /* l */
    gm_t08olq97rscn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_65q32rn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ljd0ph4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) void gm_f_recover_revised_ijo1rj5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_recover_revised_ijo1rj5 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 72));
    gm_f_recover_revised_from_cf0d58n(t2, t4, ((uint8_t)1));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_47d6kh3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_58vn30g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_58vn30g F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j84rt9h F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_jjvqg83(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_jjvqg83 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ljd0ph4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_mpcpo9p(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_mpcpo9p F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_urfcki5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_urfcki5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_diag_big1nsf F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 268, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_b0_1 t10 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t9, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 262, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07((void *)NULL, cx, NULL, t9, t10, t11);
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
inline __attribute__((aligned(4))) void gm_f_restore_12su1qd(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_12su1qd F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)a1));
    GM_ST(uint64_t, (((uint8_t *)t2) + 72), t3);
    void * t4 = gm_l0;
    uint32_t t5 = GM_LD(uint32_t, (((uint8_t *)a1) + 8));
    GM_ST(uint32_t, (((uint8_t *)t4) + 80), t5);
    void * t6 = gm_l0;
    gm_tf5srh4mp4b3i t7 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)a1) + 16));
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t6) + 144), t7);
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)a1) + 32));
    GM_ST(uint64_t, (((uint8_t *)t8) + 136), t9);
    void * t10 = gm_l0;
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)a1) + 40));
    GM_ST(uint32_t, (((uint8_t *)t10) + 132), t11);
    void * t12 = gm_l0;
    void * t13 = (void *)(((uint8_t *)t12) + 88);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)a1) + 48));
    gm_f_truncate_vir0vu7(t13, t14);
    void * t15 = gm_l0;
    gm_toh0ootodhjue t16 = GM_LD(gm_toh0ootodhjue, (((uint8_t *)a1) + 56));
    GM_ST(gm_toh0ootodhjue, (((uint8_t *)t15) + 128), t16);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_set_restr_p85qqmv F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* r */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_toh0ootodhjue, a1);
    void * t2 = gm_l0;
    gm_toh0ootodhjue t3 = GM_LD(gm_toh0ootodhjue, (((uint8_t *)t2) + 128));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_toh0ootodhjue t5 = gm_l1;
    GM_ST(gm_toh0ootodhjue, (((uint8_t *)t4) + 128), t5);
    gm_toh0ootodhjue t6 = gm_l2;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
gm_fprop:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_lo_iok07dh(gm_cseahvg8v7p0vs a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shrink_to_lo_iok07dh F;
    gm_tl874t2atnlh3 gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tl874t2atnlh3, a0);
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    gm_tl874t2atnlh3 t5;
    GM_ST(uint32_t, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 4), t3);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_bm4ll8d F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 32));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_from_1sqap0o F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 80));
    uint32_t t7 = gm_l1;
    uint32_t t8 = (t6 > t7 ? t6 : t7);
    gm_tl874t2atnlh3 t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t3);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 4), t4);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 8), t8);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_suppress_sdgq6qj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_suppress_sdgq6qj F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 56));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcgfglnv8p059r, 156, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 56), t7);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tok_ai6sc12 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
    uint64_t r9; bool o10 = __builtin_sub_overflow(t8, ((uint64_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 130, 73);
    uint64_t t11 = r9;
    uint64_t t12 = (t6 < t11 ? t6 : t11);
    if ((uintptr_t)t12 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t12, t4, gm_srcuiab49hlgv7g, 130, 56);
    void * t13 = (void *)(((uint8_t *)t3) + (uintptr_t)t12 * 48);
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_vir0vu7(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_vir0vu7 F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) void gm_f_unsuppress_722t1fb(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unsuppress_722t1fb F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 56));
    uint8_t t4 = (t3 > ((uint32_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = gm_l0;
        uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)t6) + 56));
        uint32_t r8; bool o9 = __builtin_sub_overflow(t7, ((uint32_t)1ULL), &r8);
        if (o9) gm_trap("integer overflow in `-`", gm_srcgfglnv8p059r, 160, 28);
        uint32_t t10 = r8;
        GM_ST(uint32_t, (((uint8_t *)t5) + 56), t10);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_after_brace_899jftv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_after_brace_899jftv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 146u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 72));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, (((uint8_t *)t5) + 8));
        uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 8) + 8));
        void * t8 = gm_l0;
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 72));
        uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 28, 69);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t12, t7, gm_srcjul7t27t93fh, 28, 62);
        gm_t9qkh0rsooc8d t13;
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)67ULL));
        uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t6) + (uintptr_t)t12 * 48) + 0));
        uint8_t t15 = (uint8_t)(t14 == ((uint8_t)8ULL));
        if (t15) {
            gm_t9qkh0rsooc8d t16 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t6) + (uintptr_t)t12 * 48) + 8));
            t15 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t16), ((uint8_t *)&t13));
        }
        uint8_t t17 = (uint8_t)(t15);
        gm_t3fcbuehh3bs2 t18 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t6) + (uintptr_t)t12 * 48));
        gm_t3fcbuehh3bs2 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t19 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t19 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t19 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 8), t13);
        gm_l1 = t17;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t20 = gm_l1;
    F.ret = t20;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_attributed_binding_ahead_k9noef4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_attributed_binding_ahead_k9noef4 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* save */
    uint64_t gm_l2; /* depth */
    GM_STACK_CHECK_SHALLOW(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 72));
        gm_l1 = t14;
        {
            for (;;) {
                void * t15 = gm_l0;
                gm_f_kind_k239kpg((void *)&gm_l4, t15);
                {
                    {
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                        uint8_t t17 = (uint8_t)(t16 == ((uint8_t)7ULL));
                        if (!t17) {
                            goto gm_lb6;
                        }
                        gm_l3 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l3 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 264, 11);
                }
gm_lb5:;
                uint8_t t18 = gm_l3;
                if (!t18) {
                    goto gm_lb2;
                }
                {
                    void * t19 = gm_l0;
                    void * t20 = gm_l0;
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 72));
                    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                    if (o23) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 265, 9);
                    uint64_t t24 = r22;
                    GM_ST(uint64_t, (((uint8_t *)t19) + 72), t24);
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)62ULL));
                    uint8_t t27 = gm_f_at_54906rm(t25, t26);
                    if (t27) {
                        gm_l2 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                {
                                    void * t28 = gm_l0;
                                    gm_t3fcbuehh3bs2 t29;
                                    gm_f_kind_k239kpg((void *)&t29, t28);
                                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
                                    uint8_t t31 = (uint8_t)(!(t30 == ((uint8_t)10ULL)));
                                    if (!t31) {
                                        goto gm_lb8;
                                    }
                                }
                                {
                                    void * t32 = gm_l0;
                                    gm_t9qkh0rsooc8d t33;
                                    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)62ULL));
                                    uint8_t t34 = gm_f_at_54906rm(t32, t33);
                                    if (t34) {
                                        uint64_t t35 = gm_l2;
                                        uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)1ULL), &r36);
                                        if (o37) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 269, 36);
                                        uint64_t t38 = r36;
                                        gm_l2 = t38;
                                    }
                                    void * t39 = gm_l0;
                                    gm_t9qkh0rsooc8d t40;
                                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)63ULL));
                                    uint8_t t41 = gm_f_at_54906rm(t39, t40);
                                    if (t41) {
                                        uint64_t t42 = gm_l2;
                                        uint64_t r43; bool o44 = __builtin_sub_overflow(t42, ((uint64_t)1ULL), &r43);
                                        if (o44) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 270, 36);
                                        uint64_t t45 = r43;
                                        gm_l2 = t45;
                                    }
                                    void * t46 = gm_l0;
                                    void * t47 = gm_l0;
                                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 72));
                                    uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                                    if (o50) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 271, 17);
                                    uint64_t t51 = r49;
                                    GM_ST(uint64_t, (((uint8_t *)t46) + 72), t51);
                                    uint64_t t52 = gm_l2;
                                    uint8_t t53 = ((t52 == ((uint64_t)0ULL)));
                                    if (t53) {
                                        goto gm_lb8;
                                    }
                                }
gm_lb10:;
                            }
                        }
gm_lb8:;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t54 = gm_l0;
        uint8_t t55 = gm_f_binding_ahead_cjedtav(t54);
        F.ret = t55;
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
        goto gm_ld12_1;
    }
    {
        void * t56 = gm_l0;
        uint64_t t57 = gm_l1;
        GM_ST(uint64_t, (((uint8_t *)t56) + 72), t57);
    }
    goto gm_ls58;
gm_ld12_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t59 = gm_l0;
        uint64_t t60 = gm_l1;
        GM_ST(uint64_t, (((uint8_t *)t59) + 72), t60);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls58:;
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
inline __attribute__((aligned(4))) void gm_f_block_of_svjcjuv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_block_of_svjcjuv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        {
            uint8_t t4 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 8) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)45ULL));
            if (!t5) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)&F.l1) + 8) + 8), 40);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 40);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ir0h3tc((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l3);
        void * t8 = gm_l0;
        uint32_t t9 = gm_f_next_id_a7upaf4(t8);
        void * t10 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t11 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        gm_tlkcd2an9gatb t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t12 + 8), t10);
        gm_te4hbpnf5nka0 t13;
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t9);
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t13 + 8), t12);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t13 + 128), t11);
        gm_b0_1 t14 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t7, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t15 = gm_l0;
        uint32_t t16 = gm_f_next_id_a7upaf4(t15);
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 0), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 8), t17);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 24), t18);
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
inline __attribute__((aligned(4))) uint8_t gm_f_case_block_ahead_aoragsv(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_case_block_ahead_aoragsv F;
    void * gm_l0; /* p */
    uint64_t gm_l2; /* before */
    uint8_t gm_l3; /* found */
    GM_STACK_CHECK(&F, 287u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    gm_t1tajo3o764rd gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    {
        void * t5 = gm_l0;
        gm_f_snapshot_g4eb69q((void *)&F.l1, t5);
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 64));
    gm_f_suppress_sdgq6qj(t7);
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 136));
    gm_l2 = t9;
    {
        void * t10 = gm_l0;
        gm_tm4pc0emhrv1g t11;
        gm_f_bump_q2i40re((void *)&t11, t10);
    }
    gm_l3 = ((uint8_t)0);
    {
        void * t12 = gm_l0;
        gm_f_parse_pattern_mggn9o4((void *)&gm_l5, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (t13) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 458, 8);
    }
gm_lb1:;
    uint8_t t14 = gm_l4;
    if (t14) {
        void * t15 = gm_l0;
        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 136));
        uint64_t t17 = gm_l2;
        uint8_t t18 = ((t16 == t17));
        if (t18) {
            void * t19 = gm_l0;
            gm_t9qkh0rsooc8d t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)60ULL));
            uint8_t t21 = gm_f_at_54906rm(t19, t20);
            if (t21) {
                gm_l7 = ((uint8_t)1);
            } else {
                void * t22 = gm_l0;
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_smglbbtmdmip2));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(5));
                uint8_t t24 = gm_f_at_word_18dnh5f(t22, t23);
                gm_l7 = t24;
            }
            uint8_t t25 = gm_l7;
            gm_l6 = t25;
        } else {
            gm_l6 = ((uint8_t)0);
        }
        uint8_t t26 = gm_l6;
        gm_l3 = t26;
    }
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, (((uint8_t *)t27) + 64));
    gm_f_unsuppress_722t1fb(t28);
    {
        void * t29 = gm_l0;
        gm_f_restore_12su1qd(t29, &(*(gm_tjhb0nuou5gid *)((uint8_t *)&F.l1)));
    }
    uint8_t t30 = gm_l3;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_closer_kind_hthnvd4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_closer_kind_hthnvd4 F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf5srh4mp4b3i gm_l1;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)8ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)63ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_tf5srh4mp4b3i t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t11 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t11), ((uint64_t)0ULL));
            ((uint8_t *)&t11)[8] = 1;
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)8ULL));
            if (!t13) {
                goto gm_lb3;
            }
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)65ULL));
            if (!t15) {
                goto gm_lb3;
            }
            gm_tf5srh4mp4b3i t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t16), ((uint64_t)1ULL));
            ((uint8_t *)&t16)[8] = 1;
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)8ULL));
            if (!t18) {
                goto gm_lb4;
            }
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)67ULL));
            if (!t20) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t21;
            GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t21), ((uint64_t)2ULL));
            ((uint8_t *)&t21)[8] = 1;
            gm_l1 = t21;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_tf5srh4mp4b3i t22;
            memset(&t22, 0, sizeof t22);
            gm_l1 = t22;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 71, 53);
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t23 = gm_l1;
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_closer_kind_hthnvd4_c(gm_t3fcbuehh3bs2 a0) { return gm_f_closer_kind_hthnvd4(&a0); }
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_dg5dnnc(void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_from_u5uv59c(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cond_seq_last_semi_from_u5uv59c F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* depth */
    gm_tf5srh4mp4b3i gm_l3; /* last */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 473u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint64_t t19 = gm_l1;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
    uint8_t t22 = (t19 >= t21);
    if (t22) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 8));
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 8) + 8));
        uint64_t t26 = gm_l1;
        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcjul7t27t93fh, 545, 31);
        gm_t9qkh0rsooc8d t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)62ULL));
        uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t24) + (uintptr_t)t26 * 48) + 0));
        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)8ULL));
        if (t29) {
            gm_t9qkh0rsooc8d t30 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t24) + (uintptr_t)t26 * 48) + 8));
            t29 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t30), ((uint8_t *)&t27));
        }
        uint8_t t31 = (uint8_t)(!t29);
        gm_t3fcbuehh3bs2 t32 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t24) + (uintptr_t)t26 * 48));
        gm_t3fcbuehh3bs2 t33;
        GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t33 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t33 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t33 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 8), t27);
        gm_l5 = t31;
    }
    uint8_t t34 = gm_l5;
    if (t34) {
        gm_tf5srh4mp4b3i t35;
        memset(&t35, 0, sizeof t35);
        F.ret = t35;
        goto gm_fret;
    }
    gm_l2 = ((uint64_t)0ULL);
    gm_tf5srh4mp4b3i t36;
    memset(&t36, 0, sizeof t36);
    gm_l3 = t36;
    uint64_t t37 = gm_l1;
    gm_l4 = t37;
    {
        for (;;) {
            uint64_t t38 = gm_l4;
            void * t39 = gm_l0;
            uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
            uint8_t t41 = (t38 < t40);
            if (!t41) {
                goto gm_lb1;
            }
            {
                void * t42 = gm_l0;
                void * t43 = GM_LD(void *, (((uint8_t *)t42) + 8));
                uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 8) + 8));
                uint64_t t45 = gm_l4;
                if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcjul7t27t93fh, 550, 15);
                {
                    {
                        {
                            {
                                uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
                                if (!t47) {
                                    goto gm_lb7;
                                }
                                uint8_t t48 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)62ULL));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t51 = (uint8_t)(t50 == ((uint8_t)8ULL));
                                if (!t51) {
                                    goto gm_lb8;
                                }
                                uint8_t t52 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)64ULL));
                                if (!t53) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
                                if (!t55) {
                                    goto gm_lb9;
                                }
                                uint8_t t56 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)66ULL));
                                if (!t57) {
                                    goto gm_lb9;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        uint64_t t58 = gm_l2;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 551, 74);
                        uint64_t t61 = r59;
                        gm_l2 = t61;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            {
                                uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
                                if (!t63) {
                                    goto gm_lb12;
                                }
                                uint8_t t64 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)63ULL));
                                if (!t65) {
                                    goto gm_lb12;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t67 = (uint8_t)(t66 == ((uint8_t)8ULL));
                                if (!t67) {
                                    goto gm_lb13;
                                }
                                uint8_t t68 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t69 = (uint8_t)(t68 == ((uint8_t)65ULL));
                                if (!t69) {
                                    goto gm_lb13;
                                }
                                goto gm_lb11;
                            }
gm_lb13:;
                            {
                                uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
                                if (!t71) {
                                    goto gm_lb14;
                                }
                                uint8_t t72 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t73 = (uint8_t)(t72 == ((uint8_t)67ULL));
                                if (!t73) {
                                    goto gm_lb14;
                                }
                                goto gm_lb11;
                            }
gm_lb14:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        uint64_t t74 = gm_l2;
                        uint64_t r75; bool o76 = __builtin_sub_overflow(t74, ((uint64_t)1ULL), &r75);
                        if (o76) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 553, 17);
                        uint64_t t77 = r75;
                        gm_l2 = t77;
                        uint64_t t78 = gm_l2;
                        uint8_t t79 = ((t78 == ((uint64_t)0ULL)));
                        if (t79) {
                            gm_tf5srh4mp4b3i t80 = gm_l3;
                            F.ret = t80;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                        uint8_t t82 = (uint8_t)(t81 == ((uint8_t)8ULL));
                        if (!t82) {
                            goto gm_lb15;
                        }
                        uint8_t t83 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)58ULL));
                        if (!t84) {
                            goto gm_lb15;
                        }
                        uint64_t t85 = gm_l2;
                        uint8_t t86 = ((t85 == ((uint64_t)1ULL)));
                        if (t86) {
                            uint64_t t87 = gm_l4;
                            gm_tf5srh4mp4b3i t88;
                            GM_ST(uint8_t, (uint8_t *)&t88 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t88 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t88 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t88), t87);
                            ((uint8_t *)&t88)[8] = 1;
                            gm_l3 = t88;
                        }
                        goto gm_lb4;
                    }
gm_lb15:;
                    {
                        uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                        uint8_t t90 = (uint8_t)(t89 == ((uint8_t)10ULL));
                        if (!t90) {
                            goto gm_lb16;
                        }
                        gm_tf5srh4mp4b3i t91;
                        memset(&t91, 0, sizeof t91);
                        F.ret = t91;
                        goto gm_fret;
                    }
gm_lb16:;
                    {
                        goto gm_lb4;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 550, 9);
                }
gm_lb4:;
                uint64_t t92 = gm_l4;
                uint64_t r93; bool o94 = __builtin_add_overflow(t92, ((uint64_t)1ULL), &r93);
                if (o94) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 560, 9);
                uint64_t t95 = r93;
                gm_l4 = t95;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t96;
    memset(&t96, 0, sizeof t96);
    F.ret = t96;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_member_14ofua7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_taari1s0m51a7 a1, uint8_t a2, gm_b16_8 a3) {
    struct gm_fr_end_member_14ofua7 F;
    void * gm_l0; /* p */
    gm_taari1s0m51a7 gm_l1; /* sep */
    uint8_t gm_l2; /* block_like */
    gm_b16_8 gm_l3; /* what */
    gm_t9qkh0rsooc8d gm_l4; /* s */
    GM_STACK_CHECK(&F, 590u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t4 = gm_l0;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 216));
    uint8_t t6 = (uint8_t)!t5;
    if (t6) {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l3;
        gm_b0_1 t9 = gm_f_expect_terminator_f7kp9sk((void *)NULL, cx, NULL, t7, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l1))[1] != 0);
    if (t10) {
        gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l1));
        gm_l4 = t11;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t12 = gm_l0;
    gm_t9qkh0rsooc8d t13 = gm_l4;
    uint8_t t14 = gm_f_eat_qmock9g(t12, t13);
    if (t14) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t15 = gm_l0;
        gm_t3fcbuehh3bs2 t16;
        gm_f_kind_k239kpg((void *)&t16, t15);
        gm_t9qkh0rsooc8d t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)67ULL));
        gm_t9qkh0rsooc8d t18;
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)63ULL));
        gm_t9qkh0rsooc8d t19;
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)65ULL));
        gm_t3fcbuehh3bs2 t20;
        GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t20 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t20 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t20 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)10ULL));
        gm_t3fcbuehh3bs2 t21;
        GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t21 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t21 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 8), t17);
        gm_t3fcbuehh3bs2 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t22 + 8), t18);
        gm_t3fcbuehh3bs2 t23;
        GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t23 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t23 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t23 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t23 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t23 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 8), t19);
        gm_t72hb7duiv9b4 t24;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t24 + 0), t20);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t24 + 32), t21);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t24 + 64), t22);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t24 + 96), t23);
        uint8_t t25 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t24) + 0, ((uint8_t *)&t16))) t25 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t24) + 32, ((uint8_t *)&t16))) t25 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t24) + 64, ((uint8_t *)&t16))) t25 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t24) + 96, ((uint8_t *)&t16))) t25 = 1;
        uint8_t t26 = (uint8_t)(t25);
        if (t26) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        {
            uint8_t t27 = gm_l2;
            if (!t27) {
                goto gm_lb2;
            }
            void * t28 = gm_l0;
            uint8_t t29 = gm_f_after_brace_899jftv(t28);
            if (!t29) {
                goto gm_lb2;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t30 = gm_l0;
        void * t31 = gm_l0;
        gm_tl874t2atnlh3 t32 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t31));
        gm_t9qkh0rsooc8d t33 = gm_l4;
        gm_b16_8 t34 = gm_f_punct_text_ov4r40u(t33);
        gm_b16_8 t35 = gm_l3;
        void * t36 = gm_l0;
        gm_t3fcbuehh3bs2 t37;
        gm_f_kind_k239kpg((void *)&t37, t36);
        gm_b16_8 t38 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tfeab279c16rr t39;
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t35);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t38);
        gm_b16_8 t40 = gm_f_format_a4tb3dj((void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_b0_1 t42 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t30, t32, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t43 = gm_l0;
    gm_f_recover_revised_ijo1rj5(t43);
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
inline __attribute__((aligned(4))) void gm_f_fn_da992gp(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_da992gp F;
    GM_STACK_CHECK(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t1tajo3o764rd gm_l1;
    uint8_t gm_l2;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arm_revised_ndkgrfu *)((&F.h)->up))->l0));
        gm_f_parse_pattern_mggn9o4((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 64);
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arm_revised_ndkgrfu *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)60ULL));
    uint8_t t6 = gm_f_at_54906rm(t4, t5);
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arm_revised_ndkgrfu *)((&F.h)->up))->l0));
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_smglbbtmdmip2));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
        uint8_t t9 = gm_f_at_word_18dnh5f(t7, t8);
        gm_l2 = t9;
    }
    uint8_t t10 = gm_l2;
    if (t10) {
        gm_t473rhe80jeqp t11 = GM_LD(gm_t473rhe80jeqp, ((uint8_t *)&F.l0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 0;
        GM_ST(gm_t473rhe80jeqp, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), t11);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_fn_ea33ol4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_ea33ol4 F;
    GM_STACK_CHECK(&F, 179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t1tajo3o764rd gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_pattern_binding_llafqnj *)((&F.h)->up))->l0));
        gm_f_parse_pattern_mggn9o4((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 64);
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_pattern_binding_llafqnj *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)55ULL));
    uint8_t t6 = gm_f_at_54906rm(t4, t5);
    if (t6) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_pattern_binding_llafqnj *)((&F.h)->up))->l0));
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)54ULL));
        uint8_t t9 = gm_f_at_54906rm(t7, t8);
        gm_l3 = t9;
    }
    uint8_t t10 = gm_l3;
    if (t10) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_pattern_binding_llafqnj *)((&F.h)->up))->l0));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)56ULL));
        uint8_t t13 = gm_f_at_54906rm(t11, t12);
        gm_l2 = t13;
    }
    uint8_t t14 = gm_l2;
    if (t14) {
        gm_t473rhe80jeqp t15 = GM_LD(gm_t473rhe80jeqp, ((uint8_t *)&F.l0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 0;
        GM_ST(gm_t473rhe80jeqp, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_t1tajo3o764rd *)gm_out), 0, sizeof (*(gm_t1tajo3o764rd *)gm_out));
        ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t1tajo3o764rd *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_tu3vj8s(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_tu3vj8s F;
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tqkrpoda7f1eu gm_l1;
    uint8_t gm_l2;
    {
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_enum_members_ghjk74u *)((&F.h)->up))->l0));
        gm_f_parse_enum_member_14c8lv3((void *)&gm_l1, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t6) {
    } else {
        gm_t9qkh0rsooc8d t7;
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t7 + 1), GM_ZERO(gm_b0_1));
        F.ret = t7;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 72);
    }
    {
        void * t8 = (void *)((uint8_t *)&((struct gm_fr_parse_enum_members_ghjk74u *)((&F.h)->up))->l1);
        gm_b0_1 t9 = gm_f_push_imcrlr1((void *)NULL, cx, NULL, t8, &(*(gm_tnc9an6m64suj *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_enum_members_ghjk74u *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)57ULL));
    gm_taari1s0m51a7 t12;
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12), t11);
    ((uint8_t *)&t12)[1] = 1;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)1ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 669, 30);
    }
gm_lb1:;
    uint8_t t15 = gm_l2;
    gm_b16_8 t16;
    GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sqi8p231a61h6));
    GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(11));
    gm_b0_1 t17 = gm_f_end_member_14ofua7((void *)NULL, cx, NULL, t10, t12, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t18;
    ((uint8_t *)&t18)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t18 + 1), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void * gm_f_generic_type_function_r93le2n(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_generic_type_function_r93le2n F;
    void * gm_l0; /* init */
    void * gm_l1; /* f */
    void * gm_l2; /* ret */
    gm_t08olq97rscn3 gm_l3; /* r */
    void * gm_l4; /* body */
    void * gm_l5; /* t */
    gm_b16_8 gm_l6; /* attrs */
    void * gm_l7; /* inner */
    void * gm_l8; /* t */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l9;
    void * gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    void * gm_l14;
    void * gm_l15;
    void * gm_l16;
    {
        {
            void * t15 = gm_l0;
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)37ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
            gm_l1 = t18;
            void * t19 = gm_l1;
            uint8_t t20 = (uint8_t)(GM_LD(void *, (((uint8_t *)t19) + 24)) != 0);
            if (t20) {
                void * t21 = GM_LD(void *, (((uint8_t *)t19) + 24));
                gm_l2 = t21;
            } else {
                void * t22 = gm_l0;
                F.ret = t22;
                goto gm_fret;
            }
            {
                {
                    void * t23 = gm_l2;
                    uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)6ULL));
                    if (!t25) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t23) + 8) + 8), 32);
                    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_b16_8 t27;
                    GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s2737i1iq57nf));
                    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(4));
                    uint8_t t28 = (!gm_eq0iqiubfm7e(((uint8_t *)&t26), ((uint8_t *)&t27)));
                    if (t28) {
                        gm_l12 = ((uint8_t)1);
                    } else {
                        void * t29 = gm_l1;
                        {
                            {
                                uint8_t t30 = (uint8_t)(((((uint8_t *)t29) + 32))[16] != 0);
                                if (t30) {
                                    goto gm_lb6;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb5;
                            }
gm_lb6:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb5;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 818, 32);
                        }
gm_lb5:;
                        uint8_t t31 = gm_l13;
                        gm_l12 = t31;
                    }
                    uint8_t t32 = gm_l12;
                    if (t32) {
                        gm_l11 = ((uint8_t)1);
                    } else {
                        void * t33 = gm_l1;
                        uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)t33) + 16));
                        gm_l11 = t34;
                    }
                    uint8_t t35 = gm_l11;
                    if (t35) {
                        void * t36 = gm_l0;
                        F.ret = t36;
                        goto gm_fret;
                    }
                    {
                        {
                            void * t37 = gm_l1;
                            uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 88) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                            if (!t39) {
                                goto gm_lb9;
                            }
                            void * t40 = GM_LD(void *, ((((uint8_t *)t37) + 88) + 8));
                            gm_l4 = t40;
                            {
                                {
                                    void * t41 = gm_l4;
                                    void * t42 = gm_l1;
                                    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)t42));
                                    void * t44 = gm_l1;
                                    gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t44) + 72));
                                    void * t46 = gm_f_with_type_params_dmc83ba((void *)NULL, cx, NULL, t41, t43, t45);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l15 = t46;
                                    uint8_t t47 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l15)) != 0);
                                    if (!t47) {
                                        goto gm_lb11;
                                    }
                                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                    gm_l5 = t48;
                                    void * t49 = gm_l5;
                                    F.ret = t49;
                                    goto gm_fret;
                                }
gm_lb11:;
                            }
gm_lb10:;
                            {
                                {
                                    void * t50 = gm_l4;
                                    uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t50) + 8) + 0));
                                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)36ULL));
                                    if (!t52) {
                                        goto gm_lb13;
                                    }
                                    gm_b16_8 t53 = GM_LD(gm_b16_8, ((((uint8_t *)t50) + 8) + 8));
                                    gm_l6 = t53;
                                    void * t54 = GM_LD(void *, (((((uint8_t *)t50) + 8) + 8) + 16));
                                    gm_l7 = t54;
                                    void * t55 = gm_l7;
                                    void * t56 = gm_l1;
                                    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)t56));
                                    void * t58 = gm_l1;
                                    gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)t58) + 72));
                                    void * t60 = gm_f_with_type_params_dmc83ba((void *)NULL, cx, NULL, t55, t57, t59);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l16 = t60;
                                    uint8_t t61 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
                                    if (!t61) {
                                        goto gm_lb13;
                                    }
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                    gm_l8 = t62;
                                    {
                                        void * t63 = gm_l4;
                                        uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)t63));
                                        gm_b16_8 t65 = gm_l6;
                                        void * t66 = gm_l8;
                                        gm_tpe1hv3fekn05 t67;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t65);
                                        GM_ST(void *, ((uint8_t *)&t67 + 16), t66);
                                        void * t68 = gm_l4;
                                        gm_tl874t2atnlh3 t69 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t68) + 80));
                                        gm_tkb7965eurue0 t70;
                                        memset(&t70, 0, sizeof t70);
                                        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)36ULL));
                                        GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t70 + 8), t67);
                                        gm_tjvju1g01nmsh t71;
                                        GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t71 + 92, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t64);
                                        GM_ST(gm_tkb7965eurue0, ((uint8_t *)&t71 + 8), t70);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t71 + 80), t69);
                                        void * t72 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t71);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t72;
                                        goto gm_fret;
                                    }
                                }
gm_lb13:;
                            }
gm_lb12:;
                            void * t73 = gm_l0;
                            F.ret = t73;
                            goto gm_fret;
                            gm_l14 = ((void *)0);
                            goto gm_lb8;
                        }
gm_lb9:;
                        void * t74 = gm_l0;
                        F.ret = t74;
                        goto gm_fret;
                        gm_l14 = ((void *)0);
                    }
gm_lb8:;
                    void * t75 = gm_l14;
                    gm_l10 = t75;
                    goto gm_lb3;
                }
gm_lb4:;
                void * t76 = gm_l0;
                F.ret = t76;
                goto gm_fret;
                gm_l10 = ((void *)0);
            }
gm_lb3:;
            void * t77 = gm_l10;
            gm_l9 = t77;
            goto gm_lb1;
        }
gm_lb2:;
        void * t78 = gm_l0;
        F.ret = t78;
        goto gm_fret;
        gm_l9 = ((void *)0);
    }
gm_lb1:;
    void * t79 = gm_l9;
    F.ret = t79;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_has_offset_9nleua7(gm_b16_8 a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_in_first_column_9a683qs(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_in_first_column_9a683qs F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* lo */
    GM_STACK_CHECK_SHALLOW(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    uint32_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint32_t)0ULL)));
    if (t5) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 40));
    uint32_t t8 = gm_l1;
    uint32_t r9; bool o10 = __builtin_sub_overflow(t8, ((uint32_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 93, 39);
    uint32_t t11 = r9;
    uint8_t t12 = gm_f_has_offset_9nleua7(t7, t11);
    if (t12) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint32_t t13 = gm_l1;
        uint8_t t14 = (t13 >= ((uint32_t)2ULL));
        if (t14) {
            void * t15 = gm_l0;
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)t15) + 40));
            uint32_t t17 = gm_l1;
            uint32_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint32_t)2ULL), &r18);
            if (o19) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 93, 90);
            uint32_t t20 = r18;
            uint8_t t21 = gm_f_has_offset_9nleua7(t16, t20);
            gm_l3 = t21;
        } else {
            gm_l3 = ((uint8_t)0);
        }
        uint8_t t22 = gm_l3;
        gm_l2 = t22;
    }
    uint8_t t23 = gm_l2;
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_line_break_in_78l5b4t(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_line_break_in_78l5b4t F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    uint64_t gm_l3; /* i */
    uint32_t gm_l4; /* o */
    GM_STACK_CHECK_SHALLOW(&F, 191u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tphtgnn9vgkcv gm_l5;
    uint8_t gm_l6;
    gm_t9805qtonbsag gm_l7;
    gm_t9805qtonbsag gm_l8;
    void * t4 = gm_l0;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 40));
    uint32_t t6 = gm_l1;
    gm_tphtgnn9vgkcv t7 = gm_f_binary_search_qri8aft(t5, t6);
    gm_l5 = t7;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    gm_l3 = t8;
    {
        {
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 40));
            uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 40) + 8));
            uint64_t t12 = gm_l3;
            uint8_t t13 = (t12 < t11);
            if (t13) {
                uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t10) + (uintptr_t)t12 * 4));
                gm_t9805qtonbsag t15;
                GM_ST(uint8_t, (uint8_t *)&t15 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t15 + 6, 0);
                GM_ST(uint32_t, ((uint8_t *)&t15), t14);
                ((uint8_t *)&t15)[4] = 1;
                gm_l7 = t15;
            } else {
                gm_t9805qtonbsag t16;
                memset(&t16, 0, sizeof t16);
                gm_l7 = t16;
            }
            gm_t9805qtonbsag t17 = gm_l7;
            gm_l8 = t17;
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
            gm_l4 = t19;
            uint32_t t20 = gm_l4;
            uint32_t t21 = gm_l2;
            uint8_t t22 = (t20 < t21);
            gm_l6 = t22;
            goto gm_lb1;
        }
gm_lb2:;
        gm_l6 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t23 = gm_l6;
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_missing_semi_ovd1mee(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_missing_semi_ovd1mee F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* close */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK(&F, 480u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)6ULL));
    uint8_t t6 = gm_f_at_kw_p0r3sr9(t4, t5);
    if (t6) {
        {
            gm_tl874t2atnlh3 t7 = gm_l2;
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sl4ar79uq2fob));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(98));
            gm_t4gut2c9fj1kt t9;
            gm_f_error_s6hn871((void *)&t9, (void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t9;
        }
        void * t10 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sci97eob80e74));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(10));
        gm_tl874t2atnlh3 t12 = gm_l2;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_spi47lg4tr80j));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(2));
        gm_b0_1 t14 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t10, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t15 = gm_l0;
            gm_b0_1 t16 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t15, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t17 = gm_l0;
        gm_tl874t2atnlh3 t18 = gm_l2;
        gm_t9qkh0rsooc8d t19 = gm_l1;
        gm_b16_8 t20 = gm_f_punct_text_ov4r40u(t19);
        void * t21 = gm_l0;
        gm_t3fcbuehh3bs2 t22;
        gm_f_kind_k239kpg((void *)&t22, t21);
        gm_b16_8 t23 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 16), t23);
        gm_b16_8 t25 = gm_f_format_l794u8n((void *)NULL, cx, NULL, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_b0_1 t27 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t17, t18, t26);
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_opener_kind_va0a5au(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_opener_kind_va0a5au F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf5srh4mp4b3i gm_l1;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)8ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)62ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_tf5srh4mp4b3i t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t11 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t11), ((uint64_t)0ULL));
            ((uint8_t *)&t11)[8] = 1;
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)8ULL));
            if (!t13) {
                goto gm_lb3;
            }
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)64ULL));
            if (!t15) {
                goto gm_lb3;
            }
            gm_tf5srh4mp4b3i t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t16 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t16), ((uint64_t)1ULL));
            ((uint8_t *)&t16)[8] = 1;
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)8ULL));
            if (!t18) {
                goto gm_lb4;
            }
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)66ULL));
            if (!t20) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t21;
            GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t21), ((uint64_t)2ULL));
            ((uint8_t *)&t21)[8] = 1;
            gm_l1 = t21;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_tf5srh4mp4b3i t22;
            memset(&t22, 0, sizeof t22);
            gm_l1 = t22;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 63, 53);
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t23 = gm_l1;
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_opener_kind_va0a5au_c(gm_t3fcbuehh3bs2 a0) { return gm_f_opener_kind_va0a5au(&a0); }
__attribute__((aligned(4))) uint8_t gm_f_paren_has_colon_oeh66f1(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_paren_has_colon_oeh66f1 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3fcbuehh3bs2 gm_l3;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                uint64_t t20 = gm_l2;
                gm_f_nth_c0r2nvs((void *)&gm_l3, t19, t20);
                {
                    {
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)62ULL));
                                if (!t24) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t26 = (uint8_t)(t25 == ((uint8_t)8ULL));
                                if (!t26) {
                                    goto gm_lb8;
                                }
                                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)64ULL));
                                if (!t28) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
                                if (!t30) {
                                    goto gm_lb9;
                                }
                                uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t32 = (uint8_t)(t31 == ((uint8_t)66ULL));
                                if (!t32) {
                                    goto gm_lb9;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        uint64_t t33 = gm_l1;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 734, 74);
                        uint64_t t36 = r34;
                        gm_l1 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)8ULL));
                                if (!t38) {
                                    goto gm_lb12;
                                }
                                uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)63ULL));
                                if (!t40) {
                                    goto gm_lb12;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)8ULL));
                                if (!t42) {
                                    goto gm_lb13;
                                }
                                uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)65ULL));
                                if (!t44) {
                                    goto gm_lb13;
                                }
                                goto gm_lb11;
                            }
gm_lb13:;
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)8ULL));
                                if (!t46) {
                                    goto gm_lb14;
                                }
                                uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                                uint8_t t48 = (uint8_t)(t47 == ((uint8_t)67ULL));
                                if (!t48) {
                                    goto gm_lb14;
                                }
                                goto gm_lb11;
                            }
gm_lb14:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        uint64_t t49 = gm_l1;
                        uint64_t r50; bool o51 = __builtin_sub_overflow(t49, ((uint64_t)1ULL), &r50);
                        if (o51) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 736, 17);
                        uint64_t t52 = r50;
                        gm_l1 = t52;
                        uint64_t t53 = gm_l1;
                        uint8_t t54 = ((t53 == ((uint64_t)0ULL)));
                        if (t54) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                        uint8_t t56 = (uint8_t)(t55 == ((uint8_t)8ULL));
                        if (!t56) {
                            goto gm_lb15;
                        }
                        uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
                        uint8_t t58 = (uint8_t)(t57 == ((uint8_t)56ULL));
                        if (!t58) {
                            goto gm_lb15;
                        }
                        uint64_t t59 = gm_l1;
                        uint8_t t60 = ((t59 == ((uint64_t)1ULL)));
                        if (t60) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb15:;
                    {
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                        uint8_t t62 = (uint8_t)(t61 == ((uint8_t)10ULL));
                        if (!t62) {
                            goto gm_lb16;
                        }
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
gm_lb16:;
                    {
                        goto gm_lb4;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 733, 9);
                }
gm_lb4:;
                uint64_t t63 = gm_l2;
                uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
                if (o65) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 743, 9);
                uint64_t t66 = r64;
                gm_l2 = t66;
            }
gm_lb3:;
        }
    }
gm_lb1:;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_arm_revised_ndkgrfu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arm_revised_ndkgrfu F;
    uint32_t gm_l1; /* start */
    void * gm_l3; /* guard */
    uint8_t gm_l5; /* block_like */
    GM_STACK_CHECK(&F, 892u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t1tajo3o764rd gm_l7;
    gm_tghfakulimdv5 gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_tu9pbadek2rhj gm_l11;
    gm_tghfakulimdv5 gm_l12;
    void * t5 = F.l0;
    uint32_t t6 = gm_f_lo_fp82gt4(t5);
    gm_l1 = t6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_jfj8aoh((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l2);
        void * t9 = F.l0;
        gm_f_parse_pattern_mggn9o4((void *)&gm_l7, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (t10) {
        } else {
            memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
            ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t11 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t8, &(*(gm_t473rhe80jeqp *)(((uint8_t *)&gm_l7) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l3 = ((void *)0);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t13 = F.l0;
                gm_b16_8 t14;
                GM_ST(void *, (uint8_t *)&t14, (void *)(gm_smglbbtmdmip2));
                GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(5));
                uint8_t t15 = gm_f_at_word_18dnh5f(t13, t14);
                if (t15) {
                    {
                        void * t16 = F.l0;
                        gm_tm4pc0emhrv1g t17;
                        gm_f_bump_q2i40re((void *)&t17, t16);
                    }
                    {
                        void * t18 = F.l0;
                        gm_f_parse_expr_bkb2n6e((void *)&gm_l8, (void *)NULL, cx, NULL, t18);
                        if (gm_unw.kind) {
                            goto gm_ll12;
                        }
                    }
                    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                    if (t19) {
                    } else {
                        memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
                        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t20 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l8) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ll12;
                        }
                        gm_l3 = t20;
                    }
                    void * t21 = F.l0;
                    gm_b16_8 t22;
                    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s007q61b9uph0));
                    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(32));
                    gm_t9qkh0rsooc8d t23;
                    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)60ULL));
                    gm_t0u0j6voh3loe t24 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t21, t23, t22);
                    if (gm_unw.kind) {
                        goto gm_ll12;
                    }
                    gm_l9 = t24;
                    uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t25) {
                    } else {
                        memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
                        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
                    goto gm_lb1;
                }
                void * t27 = F.l0;
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_scnb11g2ghrd0));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(34));
                gm_t9qkh0rsooc8d t29;
                GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)60ULL));
                gm_t0u0j6voh3loe t30 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t27, t29, t28);
                if (gm_unw.kind) {
                    goto gm_ll12;
                }
                gm_l10 = t30;
                uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (t31) {
                } else {
                    memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
                    ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
                {
                    void * t33 = F.l0;
                    gm_closure t34 = ((gm_closure){(void *)gm_f_fn_da992gp, (void *)&F.h, cx});
                    gm_f_speculate_j6q99ri((void *)&gm_l11, (void *)NULL, cx, NULL, t33, t34);
                    if (gm_unw.kind) {
                        goto gm_ll12;
                    }
                }
                uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l11))[64] != 0);
                if (t35) {
                    memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l11), 64);
                } else {
                    goto gm_lb1;
                }
                {
                    void * t36 = (void *)((uint8_t *)&F.l2);
                    gm_b0_1 t37 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t36, &(*(gm_t473rhe80jeqp *)((uint8_t *)&F.l4)));
                    if (gm_unw.kind) {
                        goto gm_ll12;
                    }
                }
            }
gm_lb3:;
        }
    }
    goto gm_ls38;
gm_ll12:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls38:;
gm_lb1:;
    void * t39 = F.l0;
    uint8_t t40 = gm_f_starts_block_like_8e0988t(t39);
    gm_l5 = t40;
    {
        void * t41 = F.l0;
        gm_f_parse_seq_expr_6up60aa((void *)&gm_l12, (void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t42) {
    } else {
        memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l12) + 8), 96);
    }
    {
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t44 = gm_l3;
        void * t45 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t46 = F.l0;
        uint32_t t47 = gm_l1;
        gm_tl874t2atnlh3 t48 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t46, t47));
        gm_tndsf0a4f4lj0 t49;
        GM_ST(uint32_t, (uint8_t *)&t49 + 44, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t43);
        GM_ST(void *, ((uint8_t *)&t49 + 16), t44);
        GM_ST(void *, ((uint8_t *)&t49 + 24), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t49 + 32), t48);
        uint8_t t50 = gm_l5;
        gm_taotsjen1vpbb t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 52, 0);
        GM_ST(gm_tndsf0a4f4lj0, ((uint8_t *)&t51 + 0), t49);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 48), t50);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 0;
        GM_ST(gm_taotsjen1vpbb, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), t51);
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
inline __attribute__((aligned(4))) void gm_f_parse_body_ceee9qv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_body_ceee9qv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tp2ggrdijaa14 gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_elem_0jqgk59((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 144);
    }
    {
        void * t4 = gm_l0;
        gm_tjvju1g01nmsh t5;
        gm_f_stmt_expr_vt80l79((void *)&t5, (void *)NULL, cx, NULL, t4, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t5);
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
inline __attribute__((aligned(4))) void gm_f_parse_branch_cq0ln75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_branch_cq0ln75 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tghfakulimdv5 gm_l1;
    gm_t9qkh0rsooc8d gm_l2;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)66ULL));
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    if (t4) {
        void * t5 = gm_l0;
        gm_f_parse_block_tpg3f1i((void *)&(*(gm_toc4mrkn2e7o9 *)gm_out), (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)60ULL));
    uint8_t t8 = gm_f_eat_qmock9g(t6, t7);
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = gm_l0;
        gm_f_parse_body_ceee9qv((void *)&gm_l1, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
        if (t11) {
        } else {
            memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
            ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t79rbdv4rafe5 t12;
        gm_f_block_of_svjcjuv((void *)&t12, (void *)NULL, cx, NULL, t9, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l1) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 0;
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), t12);
        goto gm_fdone;
    }
    void * t13 = gm_l0;
    gm_t9qkh0rsooc8d t14 = gm_f_reject_assign_after_cond_utj4j69((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s12o1r7qdgr7d));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(31));
    gm_b0_1 t18 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
    ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_parse_case_block_qu5q0eo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_ts6oqppjh0ba3 a2) {
    struct gm_fr_parse_case_block_qu5q0eo F;
    void * gm_l0; /* p */
    gm_ts6oqppjh0ba3 gm_l2; /* op */
    uint32_t gm_l3; /* start */
    gm_b16_8 gm_l4; /* arms */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    gm_t08olq97rscn3 gm_l6; /* name */
    void * gm_l7; /* scrutinee */
    GM_STACK_CHECK(&F, 1085u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t9qkh0rsooc8d gm_l9;
    gm_b16_8 gm_l10;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l3 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    void * t6 = gm_l0;
    gm_t9qkh0rsooc8d t7 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10 = gm_f_parse_arms_24fl9da((void *)NULL, cx, NULL, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t10;
    void * t11 = gm_l0;
    gm_f_leave_rb20u32(t11);
    void * t12 = gm_l0;
    uint32_t t13 = gm_l3;
    gm_tl874t2atnlh3 t14 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t12, t13));
    gm_l5 = t14;
    gm_ts6oqppjh0ba3 t15 = gm_l2;
    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&t15) + 0));
    uint8_t t17 = (uint8_t)((t16 == ((uint8_t)21ULL)));
    gm_ts6oqppjh0ba3 t18;
    GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
    GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)21ULL));
    if (t17) {
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_spi47lg4tr80j));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(2));
        gm_l10 = t19;
    } else {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s920dpvvv6cej));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(3));
        gm_l10 = t20;
    }
    {
        gm_b16_8 t21 = gm_l10;
        gm_tl874t2atnlh3 t22 = gm_l5;
        gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t22)));
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l6 + 0), t21);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l6 + 16), t23);
    }
    {
        void * t24 = gm_l0;
        gm_t08olq97rscn3 t25 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 16));
        gm_tkb7965eurue0 t27;
        memset(&t27, 0, sizeof t27);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)6ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t27 + 8), t25);
        gm_tjvju1g01nmsh t28;
        gm_f_mk_expr_53qj7nd((void *)&t28, t24, &t27, GM_CONV(gm_cseahvg8v7p0vs, t26));
        void * t29 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t29;
    }
    {
        void * t30 = gm_l0;
        void * t31 = gm_l7;
        gm_b16_8 t32 = gm_l4;
        gm_tl874t2atnlh3 t33 = gm_l5;
        gm_tiacef8jroje2 t34;
        GM_ST(uint32_t, (uint8_t *)&t34 + 36, 0);
        GM_ST(void *, ((uint8_t *)&t34 + 0), t31);
        GM_ST(gm_b16_8, ((uint8_t *)&t34 + 8), t32);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t34 + 24), t33);
        void * t35 = gm_f_new_lrokjci((void *)NULL, cx, NULL, &t34, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktgrr8g0dl5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t36 = gm_l5;
        gm_tkb7965eurue0 t37;
        memset(&t37, 0, sizeof t37);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)42ULL));
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        gm_f_mk_expr_53qj7nd((void *)&F.l8, t30, &t37, GM_CONV(gm_cseahvg8v7p0vs, t36));
    }
    {
        void * t38 = gm_l0;
        void * t39 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t08olq97rscn3 t40 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
        gm_t1s75i08qtptd t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 36, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t41), t40);
        ((uint8_t *)&t41)[32] = 1;
        void * t42 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts6oqppjh0ba3 t43 = gm_l2;
        uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&t43) + 0));
        uint8_t t45 = (uint8_t)((t44 == ((uint8_t)20ULL)));
        gm_tjmgfr376jbv2 t46;
        GM_ST(uint8_t, (uint8_t *)&t46 + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&t46 + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&t46 + 60, 0);
        GM_ST(void *, ((uint8_t *)&t46 + 0), t39);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t46 + 8), t41);
        GM_ST(void *, ((uint8_t *)&t46 + 48), t42);
        GM_ST(uint8_t, ((uint8_t *)&t46 + 56), t45);
        gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        gm_tl874t2atnlh3 t48 = gm_l5;
        gm_ts6oqppjh0ba3 t49;
        GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)20ULL));
        gm_tkb7965eurue0 t50;
        GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)14ULL));
        GM_ST(gm_tjmgfr376jbv2, ((uint8_t *)&t50 + 8), t46);
        gm_tl874t2atnlh3 t51 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t47), GM_CONV(gm_cseahvg8v7p0vs, t48)));
        gm_tjvju1g01nmsh t52;
        gm_f_mk_expr_53qj7nd((void *)&t52, t38, &t50, GM_CONV(gm_cseahvg8v7p0vs, t51));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t52);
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_revised_f06crea(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_revised_f06crea F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* last */
    gm_toh0ootodhjue gm_l2; /* old */
    gm_t08olq97rscn3 gm_l4; /* cond */
    GM_STACK_CHECK(&F, 856u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l5;
    gm_t4jn8fl3lmk5k gm_l6;
    gm_tp2ggrdijaa14 gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    gm_t4jn8fl3lmk5k gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    {
        void * t7 = gm_l0;
        gm_tf5srh4mp4b3i t8 = gm_f_cond_seq_last_semi_dg5dnnc(t7);
        gm_l5 = t8;
        uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l5))[8] != 0);
        if (t9) {
            uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
            gm_l1 = t10;
        } else {
            gm_b16_8 t11 = gm_f_empty_slice_vj3ckdj();
            void * t12 = gm_l0;
            gm_f_parse_cond_6sk4htm((void *)&gm_l6, (void *)NULL, cx, NULL, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
            if (t13) {
            } else {
                memset(&(*(gm_tb74r8q5tp5pa *)gm_out), 0, sizeof (*(gm_tb74r8q5tp5pa *)gm_out));
                ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_t08olq97rscn3 t14 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l6) + 8));
            gm_tttd8uv612cnc t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t11);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t15 + 16), t14);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 0;
            GM_ST(gm_tttd8uv612cnc, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), t15);
            goto gm_fdone;
        }
        {
            void * t16 = gm_l0;
            gm_tm4pc0emhrv1g t17;
            gm_f_bump_q2i40re((void *)&t17, t16);
        }
        void * t18 = gm_l0;
        gm_toh0ootodhjue t19;
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t19 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t19 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t20 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t18, GM_CONV(gm_cs3cuou245tr5f, t19)));
        gm_l2 = t20;
        {
            gm_trqfvmjtt4sij t21;
            gm_f_list_ir0h3tc((void *)&t21, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
            F.l3 = t21;
        }
        {
            for (;;) {
                void * t22 = gm_l0;
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 72));
                uint64_t t24 = gm_l1;
                uint8_t t25 = (t23 < t24);
                if (!t25) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t26 = (void *)((uint8_t *)&F.l3);
                        void * t27 = gm_l0;
                        gm_f_parse_elem_0jqgk59((void *)&gm_l7, (void *)NULL, cx, NULL, t27);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                        if (t28) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t29 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t26, &(*(gm_te4hbpnf5nka0 *)(((uint8_t *)&gm_l7) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t30 = gm_l0;
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_su5aphvk91ma7));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(43));
                    gm_t9qkh0rsooc8d t32;
                    GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)58ULL));
                    gm_t0u0j6voh3loe t33 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t30, t32, t31);
                    if (gm_unw.kind) {
                        goto gm_ld6_1;
                    }
                    gm_l8 = t33;
                    uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                    if (t34) {
                    } else {
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld6_1;
                    }
                    gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
                }
gm_lb4:;
            }
        }
gm_lb2:;
        {
            void * t36 = gm_l0;
            gm_f_parse_cond_6sk4htm((void *)&gm_l9, (void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
        }
        uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t37) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        {
            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l9) + 8), 32);
        }
        void * t38 = gm_l0;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sesv28ieetg4r));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(31));
        gm_t9qkh0rsooc8d t40;
        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t41 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t38, t40, t39);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l10 = t41;
        uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t42) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
        {
            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_t08olq97rscn3 t45 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
            gm_tttd8uv612cnc t46;
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t44);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t46 + 16), t45);
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_tttd8uv612cnc, ((uint8_t *)&F.ret + 8), t46);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
    }
    {
        void * t47 = gm_l0;
        gm_toh0ootodhjue t48 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t47) + 128), t48);
    }
    goto gm_ls49;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t50 = gm_l0;
        gm_toh0ootodhjue t51 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t50) + 128), t51);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls49:;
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
inline __attribute__((aligned(4))) void gm_f_parse_elem_0jqgk59(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_elem_0jqgk59 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 488u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l3;
    gm_togpcjmf3fvtg gm_l4;
    {
        void * t4 = gm_l0;
        uint32_t t5 = gm_f_lo_fp82gt4(t4);
        gm_l1 = t5;
        void * t6 = gm_l0;
        gm_t9qkh0rsooc8d t7 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t7;
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t8) {
        } else {
            memset(&(*(gm_tp2ggrdijaa14 *)gm_out), 0, sizeof (*(gm_tp2ggrdijaa14 *)gm_out));
            ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tp2ggrdijaa14 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t9 = gm_l0;
            gm_f_parse_elem_kind_fblajg1((void *)&gm_l4, (void *)NULL, cx, NULL, t9);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t10) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l4) + 8), 120);
        }
        {
            void * t11 = gm_l0;
            uint32_t t12 = gm_f_next_id_a7upaf4(t11);
            void * t13 = gm_l0;
            uint32_t t14 = gm_l1;
            gm_tlkcd2an9gatb t15 = GM_LD(gm_tlkcd2an9gatb, ((uint8_t *)&F.l2));
            gm_tl874t2atnlh3 t16 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t13, t14));
            gm_te4hbpnf5nka0 t17;
            GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t17 + 140, 0);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 0), t12);
            GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t17 + 8), t15);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t17 + 128), t16);
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_te4hbpnf5nka0, ((uint8_t *)&F.ret + 8), t17);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
    }
    {
        void * t18 = gm_l0;
        gm_f_leave_rb20u32(t18);
    }
    goto gm_ls19;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t20 = gm_l0;
        gm_f_leave_rb20u32(t20);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls19:;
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
__attribute__((aligned(4))) void gm_f_parse_elem_kind_fblajg1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_elem_kind_fblajg1 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* attrs */
    uint8_t gm_l2; /* is_err */
    gm_t08olq97rscn3 gm_l4; /* label */
    gm_tjsp7bhdn2e8j gm_l7; /* op */
    void * gm_l8; /* value */
    gm_b16_8 gm_l10; /* elems */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 4515u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3fcbuehh3bs2 gm_l14;
    gm_tt7ek1a8bopcl gm_l15;
    gm_ta8qa3lgiolvh gm_l16;
    gm_tp2ggrdijaa14 gm_l17;
    gm_t5q7g12jsm3oo gm_l18;
    gm_toc4mrkn2e7o9 gm_l19;
    gm_tghfakulimdv5 gm_l20;
    gm_t4jn8fl3lmk5k gm_l21;
    gm_tghfakulimdv5 gm_l22;
    gm_tghfakulimdv5 gm_l23;
    gm_ta8qa3lgiolvh gm_l24;
    gm_tikd80p3n6gev gm_l25;
    gm_tn7kidprbh6i3 gm_l26;
    gm_tghfakulimdv5 gm_l27;
    gm_t6k157sild47t gm_l28;
    gm_tghfakulimdv5 gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    {
        void * t36 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l14, t36);
        {
            {
                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)2ULL));
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint8_t t40 = gm_f_at_reported_kw_name_it872te(t39);
                if (!t40) {
                    goto gm_lb2;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)7ULL));
                if (!t42) {
                    goto gm_lb3;
                }
                void * t43 = gm_l0;
                uint8_t t44 = gm_f_attributed_binding_ahead_k9noef4(t43);
                if (t44) {
                    {
                        void * t45 = gm_l0;
                        gm_f_parse_attrs_imvfdlq((void *)&gm_l15, (void *)NULL, cx, NULL, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                    if (t46) {
                    } else {
                        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                    gm_l1 = t47;
                    {
                        gm_b16_8 t48 = gm_l1;
                        void * t49 = gm_l0;
                        gm_f_parse_binding_ojaae7v((void *)&gm_l16, (void *)NULL, cx, NULL, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                        if (t50) {
                        } else {
                            memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        gm_tv2uf4leil5hq t51 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l16) + 8));
                        gm_taiafe1jasg4m t52;
                        GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t48);
                        GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t52 + 16), t51);
                        gm_tlkcd2an9gatb t53;
                        memset(&t53, 0, sizeof t53);
                        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t53 + 8), t52);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t53);
                        goto gm_fdone;
                    }
                }
                goto gm_lb1;
            }
gm_lb3:;
            {
                {
                    {
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t55 = (uint8_t)(t54 == ((uint8_t)2ULL));
                        if (!t55) {
                            goto gm_lb6;
                        }
                        uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
                        if (!t57) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t59 = (uint8_t)(t58 == ((uint8_t)2ULL));
                        if (!t59) {
                            goto gm_lb7;
                        }
                        uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t61 = (uint8_t)(t60 == ((uint8_t)8ULL));
                        if (!t61) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    goto gm_lb4;
                }
gm_lb5:;
                void * t62 = gm_l0;
                gm_t9qkh0rsooc8d t63;
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)8ULL));
                uint8_t t64 = gm_f_at_kw_p0r3sr9(t62, t63);
                gm_l2 = t64;
                {
                    void * t65 = gm_l0;
                    gm_tm4pc0emhrv1g t66;
                    gm_f_bump_q2i40re((void *)&t66, t65);
                }
                {
                    void * t67 = gm_l0;
                    gm_f_parse_elem_0jqgk59((void *)&gm_l17, (void *)NULL, cx, NULL, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                if (t68) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l17) + 8), 144);
                }
                {
                    uint8_t t69 = gm_l2;
                    void * t70 = gm_f_new_0oj2e9g((void *)NULL, cx, NULL, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktm1jjocrqq)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tgtub0v94d5u5 t71;
                    GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), t69);
                    GM_ST(void *, ((uint8_t *)&t71 + 8), t70);
                    gm_tlkcd2an9gatb t72;
                    memset(&t72, 0, sizeof t72);
                    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t72 + 8), t71);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                    GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t72);
                    goto gm_fdone;
                }
            }
gm_lb4:;
            {
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
                if (!t74) {
                    goto gm_lb8;
                }
                uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)29ULL));
                if (!t76) {
                    goto gm_lb8;
                }
                {
                    void * t77 = gm_l0;
                    gm_f_parse_when_stmt_a9ra0gh((void *)&gm_l18, (void *)NULL, cx, NULL, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t78 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                if (t78) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t79 = gm_f_new_qlsqbft((void *)NULL, cx, NULL, &(*(gm_tt2g4r14evejs *)(((uint8_t *)&gm_l18) + 8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kidl9jriqcl)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tlkcd2an9gatb t80;
                    memset(&t80, 0, sizeof t80);
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)4ULL));
                    GM_ST(void *, ((uint8_t *)&t80 + 8), t79);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                    GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t80);
                    goto gm_fdone;
                }
            }
gm_lb8:;
            {
                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t82 = (uint8_t)(t81 == ((uint8_t)2ULL));
                if (!t82) {
                    goto gm_lb9;
                }
                uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t84 = (uint8_t)(t83 == ((uint8_t)30ULL));
                if (!t84) {
                    goto gm_lb9;
                }
                {
                    void * t85 = gm_l0;
                    gm_t1s75i08qtptd t86;
                    memset(&t86, 0, sizeof t86);
                    gm_f_parse_while_revised_hqpdp79((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t85, &t86);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb9:;
            {
                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t88 = (uint8_t)(t87 == ((uint8_t)8ULL));
                if (!t88) {
                    goto gm_lb10;
                }
                uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t90 = (uint8_t)(t89 == ((uint8_t)66ULL));
                if (!t90) {
                    goto gm_lb10;
                }
                {
                    void * t91 = gm_l0;
                    gm_f_parse_block_tpg3f1i((void *)&gm_l19, (void *)NULL, cx, NULL, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t92 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                if (t92) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    gm_t79rbdv4rafe5 t93 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l19) + 8));
                    gm_tlkcd2an9gatb t94;
                    memset(&t94, 0, sizeof t94);
                    GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)7ULL));
                    GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t94 + 8), t93);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                    GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t94);
                    goto gm_fdone;
                }
            }
gm_lb10:;
            {
                {
                    {
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                        if (!t96) {
                            goto gm_lb13;
                        }
                        uint8_t t97 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t98 = (uint8_t)(t97 == ((uint8_t)13ULL));
                        if (!t98) {
                            goto gm_lb13;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t100 = (uint8_t)(t99 == ((uint8_t)2ULL));
                        if (!t100) {
                            goto gm_lb14;
                        }
                        uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t102 = (uint8_t)(t101 == ((uint8_t)17ULL));
                        if (!t102) {
                            goto gm_lb14;
                        }
                        goto gm_lb12;
                    }
gm_lb14:;
                    {
                        uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                        if (!t104) {
                            goto gm_lb15;
                        }
                        uint8_t t105 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t106 = (uint8_t)(t105 == ((uint8_t)12ULL));
                        if (!t106) {
                            goto gm_lb15;
                        }
                        goto gm_lb12;
                    }
gm_lb15:;
                    {
                        uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)2ULL));
                        if (!t108) {
                            goto gm_lb16;
                        }
                        uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t110 = (uint8_t)(t109 == ((uint8_t)31ULL));
                        if (!t110) {
                            goto gm_lb16;
                        }
                        goto gm_lb12;
                    }
gm_lb16:;
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    void * t111 = gm_l0;
                    gm_f_parse_primary_1vvr4ji((void *)&gm_l20, (void *)NULL, cx, NULL, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                if (t112) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t113 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l20) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tlkcd2an9gatb t114;
                    memset(&t114, 0, sizeof t114);
                    GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)2ULL));
                    GM_ST(void *, ((uint8_t *)&t114 + 8), t113);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                    GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t114);
                    goto gm_fdone;
                }
            }
gm_lb11:;
            {
                uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t116 = (uint8_t)(t115 == ((uint8_t)0ULL));
                if (!t116) {
                    goto gm_lb17;
                }
                {
                    {
                        void * t117 = gm_l0;
                        gm_t9qkh0rsooc8d t118;
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)56ULL));
                        uint8_t t119 = gm_f_nth_is_3fgqmcb(t117, ((uint64_t)1ULL), t118);
                        if (!t119) {
                            goto gm_lb19;
                        }
                        {
                            void * t120 = gm_l0;
                            gm_t3fcbuehh3bs2 t121;
                            gm_f_nth_c0r2nvs((void *)&t121, t120, ((uint64_t)2ULL));
                            gm_t9qkh0rsooc8d t122;
                            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)12ULL));
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)30ULL));
                            gm_t9qkh0rsooc8d t124;
                            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)31ULL));
                            gm_t3fcbuehh3bs2 t125;
                            GM_ST(uint8_t, (uint8_t *)&t125 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t125 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t125 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t125 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t125 + 8), t122);
                            gm_t3fcbuehh3bs2 t126;
                            GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t126 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t126 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t126 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t126 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t126 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t126 + 8), t123);
                            gm_t3fcbuehh3bs2 t127;
                            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t127 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t127 + 8), t124);
                            gm_t41cj6gvba3r8 t128;
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 0), t125);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 32), t126);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 64), t127);
                            uint8_t t129 = 0;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 0, ((uint8_t *)&t121))) t129 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 32, ((uint8_t *)&t121))) t129 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 64, ((uint8_t *)&t121))) t129 = 1;
                            uint8_t t130 = (uint8_t)(t129);
                            if (!t130) {
                                goto gm_lb19;
                            }
                        }
                        {
                            void * t131 = gm_l0;
                            gm_b16_8 t132;
                            GM_ST(void *, (uint8_t *)&t132, (void *)(gm_so7em1q8clnib));
                            GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(7));
                            gm_f_parse_ident_n2c6b75((void *)&gm_l21, (void *)NULL, cx, NULL, t131, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t133 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (t133) {
                        } else {
                            memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l21) + 8), 32);
                        }
                        {
                            void * t134 = gm_l0;
                            gm_tm4pc0emhrv1g t135;
                            gm_f_bump_q2i40re((void *)&t135, t134);
                        }
                        void * t136 = gm_l0;
                        gm_t9qkh0rsooc8d t137;
                        GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)30ULL));
                        uint8_t t138 = gm_f_at_kw_p0r3sr9(t136, t137);
                        if (t138) {
                            void * t139 = gm_l0;
                            gm_t08olq97rscn3 t140 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_t1s75i08qtptd t141;
                            GM_ST(uint8_t, (uint8_t *)&t141 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t141 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t141 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t141), t140);
                            ((uint8_t *)&t141)[32] = 1;
                            gm_f_parse_while_revised_hqpdp79((void *)&(*(gm_togpcjmf3fvtg *)gm_out), (void *)NULL, cx, NULL, t139, &t141);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        void * t142 = gm_l0;
                        gm_t9qkh0rsooc8d t143;
                        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)12ULL));
                        uint8_t t144 = gm_f_at_kw_p0r3sr9(t142, t143);
                        if (t144) {
                            {
                                void * t145 = gm_l0;
                                gm_t08olq97rscn3 t146 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                                gm_t1s75i08qtptd t147;
                                GM_ST(uint8_t, (uint8_t *)&t147 + 33, 0);
                                GM_ST(uint16_t, (uint8_t *)&t147 + 34, 0);
                                GM_ST(uint32_t, (uint8_t *)&t147 + 36, 0);
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t147), t146);
                                ((uint8_t *)&t147)[32] = 1;
                                gm_f_parse_for_q8vk3da((void *)&gm_l22, (void *)NULL, cx, NULL, t145, &t147);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t148 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                            if (t148) {
                            } else {
                                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                void * t149 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l22) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tlkcd2an9gatb t150;
                                memset(&t150, 0, sizeof t150);
                                GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)2ULL));
                                GM_ST(void *, ((uint8_t *)&t150 + 8), t149);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t150);
                                goto gm_fdone;
                            }
                        }
                        {
                            void * t151 = gm_l0;
                            gm_t08olq97rscn3 t152 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_t1s75i08qtptd t153;
                            GM_ST(uint8_t, (uint8_t *)&t153 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t153 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t153 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t153), t152);
                            ((uint8_t *)&t153)[32] = 1;
                            gm_f_parse_with_hlmj8pt((void *)&gm_l23, (void *)NULL, cx, NULL, t151, &t153);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                        if (t154) {
                        } else {
                            memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            void * t155 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l23) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tlkcd2an9gatb t156;
                            memset(&t156, 0, sizeof t156);
                            GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t156 + 8), t155);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                            GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t156);
                            goto gm_fdone;
                        }
                    }
gm_lb19:;
                }
gm_lb18:;
                goto gm_lb1;
            }
gm_lb17:;
            {
                goto gm_lb1;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 209, 5);
        }
gm_lb1:;
    }
    {
        void * t157 = gm_l0;
        uint8_t t158 = gm_f_binding_ahead_cjedtav(t157);
        if (t158) {
            gm_b16_8 t159 = gm_f_empty_slice_atlcs4j();
            void * t160 = gm_l0;
            gm_f_parse_binding_ojaae7v((void *)&gm_l24, (void *)NULL, cx, NULL, t160);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t161 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
            if (t161) {
            } else {
                memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tv2uf4leil5hq t162 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l24) + 8));
            gm_taiafe1jasg4m t163;
            GM_ST(gm_b16_8, ((uint8_t *)&t163 + 0), t159);
            GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t163 + 16), t162);
            gm_tlkcd2an9gatb t164;
            memset(&t164, 0, sizeof t164);
            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)0ULL));
            GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t164 + 8), t163);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
            GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t164);
            goto gm_fdone;
        }
        {
            {
                {
                    void * t165 = gm_l0;
                    gm_f_parse_pattern_binding_llafqnj((void *)&gm_l25, (void *)NULL, cx, NULL, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t166 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                if (t166) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l26), (((uint8_t *)&gm_l25) + 8), 128);
                }
                uint8_t t167 = (uint8_t)((((uint8_t *)&gm_l26))[120] != 0);
                if (!t167) {
                    goto gm_lb22;
                }
                {
                    memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l26), 120);
                }
                {
                    gm_tlkcd2an9gatb t168 = GM_LD(gm_tlkcd2an9gatb, ((uint8_t *)&F.l5));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                    GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t168);
                    goto gm_fdone;
                }
            }
gm_lb22:;
        }
gm_lb21:;
        void * t169 = gm_l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l27, (void *)NULL, cx, NULL, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t170 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
        if (t170) {
        } else {
            memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l27) + 8), 96);
        {
            {
                {
                    void * t171 = gm_l0;
                    gm_t3fcbuehh3bs2 t172;
                    gm_f_kind_k239kpg((void *)&t172, t171);
                    gm_t6k157sild47t t173 = gm_f_assign_op_0s1u8tb(&t172);
                    gm_l28 = t173;
                }
                uint8_t t174 = (uint8_t)((((uint8_t *)&gm_l28))[3] != 0);
                if (!t174) {
                    goto gm_lb24;
                }
                gm_tjsp7bhdn2e8j t175 = GM_LD(gm_tjsp7bhdn2e8j, ((uint8_t *)&gm_l28));
                gm_l7 = t175;
                {
                    void * t176 = gm_l0;
                    gm_tm4pc0emhrv1g t177;
                    gm_f_bump_q2i40re((void *)&t177, t176);
                }
                {
                    void * t178 = gm_l0;
                    gm_f_parse_expr_bkb2n6e((void *)&gm_l29, (void *)NULL, cx, NULL, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t179 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                if (t179) {
                } else {
                    memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t180 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l29) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t180;
                }
                {
                    gm_trqfvmjtt4sij t181;
                    gm_f_list_vp1djv1((void *)&t181, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l9 = t181;
                }
                {
                    {
                        uint8_t t182 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 8) + 0));
                        uint8_t t183 = (uint8_t)(t182 == ((uint8_t)10ULL));
                        if (!t183) {
                            goto gm_lb26;
                        }
                        gm_b16_8 t184 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l6) + 8) + 8));
                        gm_l10 = t184;
                        gm_b16_8 t185 = gm_l10;
                        gm_l11 = t185;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t186 = gm_l12;
                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t188 = (t186 < t187);
                                if (!t188) {
                                    goto gm_lb27;
                                }
                                {
                                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t191 = gm_l12;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t189) + (uintptr_t)t191 * 144), 144);
                                            }
                                            {
                                                {
                                                    uint8_t t192 = (uint8_t)((((uint8_t *)&F.l13))[32] != 0);
                                                    if (t192) {
                                                        goto gm_lb33;
                                                    }
                                                    gm_l31 = ((uint8_t)0);
                                                    goto gm_lb32;
                                                }
gm_lb33:;
                                                {
                                                    gm_l31 = ((uint8_t)1);
                                                    goto gm_lb32;
                                                }
gm_lb34:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 246, 20);
                                            }
gm_lb32:;
                                            uint8_t t193 = gm_l31;
                                            if (t193) {
                                                gm_l30 = ((uint8_t)1);
                                            } else {
                                                uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 136));
                                                gm_l30 = t194;
                                            }
                                            uint8_t t195 = gm_l30;
                                            if (t195) {
                                                void * t196 = gm_l0;
                                                gm_tl874t2atnlh3 t197 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l13) + 40) + 80));
                                                gm_b16_8 t198;
                                                GM_ST(void *, (uint8_t *)&t198, (void *)(gm_sq5grn4267090));
                                                GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(62));
                                                gm_b0_1 t199 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t196, t197, t198);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                void * t200 = (void *)((uint8_t *)&F.l9);
                                                gm_b0_1 t201 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t200, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&F.l13) + 40)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb30;
                                        }
gm_lb31:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 245, 13);
                                    }
gm_lb30:;
                                }
gm_lb29:;
                                uint64_t t202 = gm_l12;
                                uint64_t r203; bool o204 = __builtin_add_overflow(t202, ((uint64_t)1ULL), &r203);
                                uint64_t t205 = r203;
                                gm_l12 = t205;
                            }
                        }
gm_lb27:;
                        goto gm_lb25;
                    }
gm_lb26:;
                    void * t206 = (void *)((uint8_t *)&F.l9);
                    gm_b0_1 t207 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t206, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb25:;
                {
                    gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                    gm_tjsp7bhdn2e8j t209 = gm_l7;
                    void * t210 = gm_l8;
                    gm_t4d1qrgh0vnq1 t211;
                    GM_ST(uint8_t, (uint8_t *)&t211 + 19, 0);
                    GM_ST(uint32_t, (uint8_t *)&t211 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t211 + 0), t208);
                    GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t211 + 16), t209);
                    GM_ST(void *, ((uint8_t *)&t211 + 24), t210);
                    gm_tlkcd2an9gatb t212;
                    memset(&t212, 0, sizeof t212);
                    GM_ST(uint8_t, ((uint8_t *)&t212 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t4d1qrgh0vnq1, ((uint8_t *)&t212 + 8), t211);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
                    GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t212);
                    goto gm_fdone;
                }
            }
gm_lb24:;
        }
gm_lb23:;
    }
    {
        void * t213 = gm_l0;
        gm_t9qkh0rsooc8d t214;
        GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)55ULL));
        uint8_t t215 = gm_f_at_54906rm(t213, t214);
        if (t215) {
            gm_l32 = ((uint8_t)1);
        } else {
            void * t216 = gm_l0;
            gm_t9qkh0rsooc8d t217;
            GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)54ULL));
            uint8_t t218 = gm_f_at_54906rm(t216, t217);
            gm_l32 = t218;
        }
        uint8_t t219 = gm_l32;
        if (t219) {
            void * t220 = gm_l0;
            gm_tl874t2atnlh3 t221 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 80));
            gm_b16_8 t222;
            GM_ST(void *, (uint8_t *)&t222, (void *)(gm_st92e02eptd2q));
            GM_ST(uintptr_t, (uint8_t *)&t222 + 8, (uintptr_t)(49));
            gm_b0_1 t223 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t220, t221, t222);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
            ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t224 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlkcd2an9gatb t225;
        memset(&t225, 0, sizeof t225);
        GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t225 + 8), t224);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t225);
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
inline __attribute__((aligned(4))) void gm_f_parse_enum_lit_mkbb9c6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_lit_mkbb9c6 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_th2lqbo77pvsc gm_l2; /* params */
    void * gm_l3; /* tag_type */
    gm_b16_8 gm_l4; /* where_ */
    gm_b16_8 gm_l5; /* ms */
    gm_tl874t2atnlh3 gm_l6; /* whole */
    GM_STACK_CHECK(&F, 931u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l7;
    gm_tt7ek1a8bopcl gm_l8;
    gm_tghfakulimdv5 gm_l9;
    gm_tt7ek1a8bopcl gm_l10;
    gm_t0u0j6voh3loe gm_l11;
    void * t6 = gm_l0;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s97q11qpdjac4));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t8 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t8;
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t9) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        void * t12 = gm_l0;
        gm_tm4pc0emhrv1g t13;
        gm_f_bump_q2i40re((void *)&t13, t12);
    }
    {
        memset(&gm_l2, 0, sizeof gm_l2);
    }
    {
        {
            void * t14 = gm_l0;
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)62ULL));
            uint8_t t16 = gm_f_at_54906rm(t14, t15);
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = gm_l0;
            uint8_t t18 = gm_f_paren_is_param_list_0bbahvv(t17);
            if (!t18) {
                goto gm_lb2;
            }
            {
                void * t19 = gm_l0;
                gm_f_parse_decl_params_ftnplpo((void *)&gm_l8, (void *)NULL, cx, NULL, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t20) {
            } else {
                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
                GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t21);
                ((uint8_t *)&gm_l2)[16] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_l3 = ((void *)0);
    {
        {
            void * t22 = gm_l0;
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)66ULL));
            uint8_t t24 = gm_f_at_54906rm(t22, t23);
            uint8_t t25 = (uint8_t)!t24;
            if (!t25) {
                goto gm_lb4;
            }
            void * t26 = gm_l0;
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_smglbbtmdmip2));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(5));
            uint8_t t28 = gm_f_at_word_18dnh5f(t26, t27);
            uint8_t t29 = (uint8_t)!t28;
            if (!t29) {
                goto gm_lb4;
            }
            {
                void * t30 = gm_l0;
                gm_toh0ootodhjue t31;
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)1));
                GM_ST(uint8_t, ((uint8_t *)&t31 + 1), ((uint8_t)0));
                GM_ST(uint8_t, ((uint8_t *)&t31 + 2), ((uint8_t)0));
                gm_f_parse_type_in_bvi7uav((void *)&gm_l9, (void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
            if (t32) {
            } else {
                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t33 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l9) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l3 = t33;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t34 = gm_l0;
        gm_f_parse_where_opt_a5p2ja6((void *)&gm_l10, (void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t35) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
    gm_l4 = t36;
    void * t37 = gm_l0;
    gm_b16_8 t38;
    GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sil55316v69r8));
    GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(22));
    gm_t9qkh0rsooc8d t39;
    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t40 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t37, t39, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t40;
    uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t41) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l11) + 4));
    void * t43 = gm_l0;
    gm_b16_8 t44 = gm_f_parse_enum_members_ghjk74u((void *)NULL, cx, NULL, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t44;
    void * t45 = gm_l0;
    uint32_t t46 = gm_l1;
    gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t45, t46));
    gm_l6 = t47;
    {
        void * t48 = gm_l0;
        void * t49 = gm_l3;
        gm_b16_8 t50 = gm_l4;
        gm_b16_8 t51 = gm_l5;
        gm_tl874t2atnlh3 t52 = gm_l6;
        gm_th2lqbo77pvsc t53 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l2));
        gm_tg8732ngbnf0p t54;
        GM_ST(uint32_t, (uint8_t *)&t54 + 76, 0);
        GM_ST(void *, ((uint8_t *)&t54 + 0), t49);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t54 + 8), t53);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 32), t50);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 48), t51);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 64), t52);
        void * t55 = gm_f_new_jpqes5m((void *)NULL, cx, NULL, &t54, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh2p6djtm8j)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t56 = gm_l6;
        gm_tkb7965eurue0 t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)34ULL));
        GM_ST(void *, ((uint8_t *)&t57 + 8), t55);
        gm_tjvju1g01nmsh t58;
        gm_f_mk_expr_53qj7nd((void *)&t58, t48, &t57, GM_CONV(gm_cseahvg8v7p0vs, t56));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t58);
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
__attribute__((aligned(4))) void gm_f_parse_enum_member_14c8lv3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_enum_member_14c8lv3 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* cond */
    gm_b16_8 gm_l3; /* then */
    gm_th2lqbo77pvsc gm_l4; /* else_ */
    void * gm_l5; /* ty */
    gm_t08olq97rscn3 gm_l6; /* name */
    void * gm_l7; /* payload */
    void * gm_l8; /* value */
    GM_STACK_CHECK(&F, 1459u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tghfakulimdv5 gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_t0u0j6voh3loe gm_l11;
    gm_tghfakulimdv5 gm_l12;
    gm_t4jn8fl3lmk5k gm_l13;
    gm_tghfakulimdv5 gm_l14;
    gm_tghfakulimdv5 gm_l15;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)29ULL));
    uint8_t t6 = gm_f_eat_kw_tvv0v3e(t4, t5);
    if (t6) {
        {
            void * t7 = gm_l0;
            gm_f_parse_head_expr_6sofdhn((void *)&gm_l9, (void *)NULL, cx, NULL, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (t8) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t9 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l9) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l2 = t9;
        }
        void * t10 = gm_l0;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_se7h6nse0tc33));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(25));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)66ULL));
        gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t13;
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_f_parse_enum_members_ghjk74u((void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t17;
        {
            memset(&gm_l4, 0, sizeof gm_l4);
        }
        void * t18 = gm_l0;
        gm_t9qkh0rsooc8d t19;
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)6ULL));
        uint8_t t20 = gm_f_eat_kw_tvv0v3e(t18, t19);
        if (t20) {
            void * t21 = gm_l0;
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_skusvrbuvvp37));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(12));
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)66ULL));
            gm_t0u0j6voh3loe t24 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t21, t23, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t24;
            uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (t25) {
            } else {
                memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
                ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l11) + 4));
            void * t27 = gm_l0;
            gm_b16_8 t28 = gm_f_parse_enum_members_ghjk74u((void *)NULL, cx, NULL, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t28);
            ((uint8_t *)&gm_l4)[16] = 1;
        }
        {
            void * t29 = gm_l2;
            gm_b16_8 t30 = gm_l3;
            void * t31 = gm_l0;
            uint32_t t32 = gm_l1;
            gm_th2lqbo77pvsc t33 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
            gm_tl874t2atnlh3 t34 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t31, t32));
            gm_t7bjbmukv26e7 t35;
            GM_ST(uint32_t, (uint8_t *)&t35 + 60, 0);
            GM_ST(void *, ((uint8_t *)&t35 + 0), t29);
            GM_ST(gm_b16_8, ((uint8_t *)&t35 + 8), t30);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t35 + 24), t33);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t35 + 48), t34);
            gm_tnc9an6m64suj t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t7bjbmukv26e7, ((uint8_t *)&t36 + 8), t35);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 0;
            GM_ST(gm_tnc9an6m64suj, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), t36);
            goto gm_fdone;
        }
    }
    void * t37 = gm_l0;
    gm_t9qkh0rsooc8d t38;
    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)50ULL));
    uint8_t t39 = gm_f_eat_qmock9g(t37, t38);
    if (t39) {
        {
            void * t40 = gm_l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l12, (void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
        if (t41) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t42 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l12) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t42;
        }
        {
            void * t43 = gm_l5;
            void * t44 = gm_l0;
            uint32_t t45 = gm_l1;
            gm_tl874t2atnlh3 t46 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t44, t45));
            gm_t63o49kghhc9t t47;
            GM_ST(uint32_t, (uint8_t *)&t47 + 20, 0);
            GM_ST(void *, ((uint8_t *)&t47 + 0), t43);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47 + 8), t46);
            gm_tnc9an6m64suj t48;
            memset(&t48, 0, sizeof t48);
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t63o49kghhc9t, ((uint8_t *)&t48 + 8), t47);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 0;
            GM_ST(gm_tnc9an6m64suj, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), t48);
            goto gm_fdone;
        }
    }
    {
        void * t49 = gm_l0;
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_srk1d80eamfhd));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(14));
        gm_f_parse_decl_ident_31rb1id((void *)&gm_l13, (void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t51) {
    } else {
        memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
        ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l13) + 8), 32);
    }
    gm_l7 = ((void *)0);
    void * t52 = gm_l0;
    gm_t9qkh0rsooc8d t53;
    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)62ULL));
    uint8_t t54 = gm_f_at_54906rm(t52, t53);
    if (t54) {
        {
            void * t55 = gm_l0;
            gm_f_parse_payload_vjr72b5((void *)&gm_l14, (void *)NULL, cx, NULL, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t56 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
        if (t56) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t57 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l14) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t57;
        }
    }
    gm_l8 = ((void *)0);
    void * t58 = gm_l0;
    gm_t9qkh0rsooc8d t59;
    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)22ULL));
    uint8_t t60 = gm_f_eat_qmock9g(t58, t59);
    if (t60) {
        {
            void * t61 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l15, (void *)NULL, cx, NULL, t61);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t62 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t62) {
        } else {
            memset(&(*(gm_tqkrpoda7f1eu *)gm_out), 0, sizeof (*(gm_tqkrpoda7f1eu *)gm_out));
            ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t63 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l15) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t63;
        }
    }
    {
        void * t64 = gm_l7;
        void * t65 = gm_l8;
        void * t66 = gm_l0;
        uint32_t t67 = gm_l1;
        gm_t08olq97rscn3 t68 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
        gm_tl874t2atnlh3 t69 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t66, t67));
        gm_tnljbma3s3h16 t70;
        GM_ST(uint32_t, (uint8_t *)&t70 + 60, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t70 + 0), t68);
        GM_ST(void *, ((uint8_t *)&t70 + 32), t64);
        GM_ST(void *, ((uint8_t *)&t70 + 40), t65);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t70 + 48), t69);
        gm_tnc9an6m64suj t71;
        GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tnljbma3s3h16, ((uint8_t *)&t71 + 8), t70);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out))[0] = 0;
        GM_ST(gm_tnc9an6m64suj, ((uint8_t *)&(*(gm_tqkrpoda7f1eu *)gm_out) + 8), t71);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_enum_members_ghjk74u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_if_revised_2gdqb93(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_if_revised_2gdqb93 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_t08olq97rscn3 gm_l5; /* c2 */
    gm_t08olq97rscn3 gm_l6; /* name */
    gm_tl874t2atnlh3 gm_l7; /* whole */
    GM_STACK_CHECK(&F, 2409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tb74r8q5tp5pa gm_l9;
    gm_toc4mrkn2e7o9 gm_l10;
    uint8_t gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    gm_tghfakulimdv5 gm_l13;
    gm_t4jn8fl3lmk5k gm_l14;
    gm_toc4mrkn2e7o9 gm_l15;
    gm_t4jn8fl3lmk5k gm_l16;
    gm_tghfakulimdv5 gm_l17;
    gm_toc4mrkn2e7o9 gm_l18;
    gm_tghfakulimdv5 gm_l19;
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        void * t12 = gm_l0;
        gm_tm4pc0emhrv1g t13;
        gm_f_bump_q2i40re((void *)&t13, t12);
    }
    {
        void * t14 = gm_l0;
        gm_f_parse_cond_revised_f06crea((void *)&gm_l9, (void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l9) + 8), 48);
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_taqq58r((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l3);
        void * t18 = gm_l0;
        gm_t08olq97rscn3 t19 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l2) + 16));
        gm_f_parse_branch_cq0ln75((void *)&gm_l10, (void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t20) {
        } else {
            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t79rbdv4rafe5 t21 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l10) + 8));
        gm_tcuumjkg5eni6 t22;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t22 + 0), t19);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t22 + 32), t21);
        gm_b0_1 t23 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t17, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        for (;;) {
            void * t24 = gm_l0;
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)6ULL));
            uint8_t t26 = gm_f_at_kw_p0r3sr9(t24, t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = gm_l0;
                gm_t9qkh0rsooc8d t28;
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)13ULL));
                uint8_t t29 = gm_f_nth_is_kw_4i9ruj5(t27, ((uint64_t)1ULL), t28);
                if (t29) {
                    {
                        void * t30 = gm_l0;
                        gm_tm4pc0emhrv1g t31;
                        gm_f_bump_q2i40re((void *)&t31, t30);
                    }
                    void * t32 = gm_l0;
                    void * t33 = gm_l0;
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 72));
                    uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
                    if (o36) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 596, 42);
                    uint64_t t37 = r35;
                    gm_tf5srh4mp4b3i t38 = gm_f_cond_seq_last_semi_from_u5uv59c(t32, t37);
                    gm_l12 = t38;
                    {
                        {
                            uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                            if (t39) {
                                goto gm_lb5;
                            }
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 596, 16);
                    }
gm_lb4:;
                    uint8_t t40 = gm_l11;
                    if (t40) {
                        {
                            void * t41 = gm_l0;
                            void * t42 = gm_l0;
                            gm_f_parse_if_revised_2gdqb93((void *)&gm_l13, (void *)NULL, cx, NULL, t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t43 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                            if (t43) {
                            } else {
                                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_t79rbdv4rafe5 t44;
                            gm_f_block_of_svjcjuv((void *)&t44, (void *)NULL, cx, NULL, t41, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l13) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ttja7ii61nila t45;
                            GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t45 + 8), t44);
                            GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                            GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t45);
                            ((uint8_t *)&F.l4)[48] = 1;
                        }
                        goto gm_lb1;
                    }
                    {
                        void * t46 = gm_l0;
                        gm_tm4pc0emhrv1g t47;
                        gm_f_bump_q2i40re((void *)&t47, t46);
                    }
                    {
                        void * t48 = gm_l0;
                        gm_f_parse_cond_6sk4htm((void *)&gm_l14, (void *)NULL, cx, NULL, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                    if (t49) {
                    } else {
                        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l14) + 8), 32);
                    }
                    {
                        void * t50 = (void *)((uint8_t *)&F.l3);
                        void * t51 = gm_l0;
                        gm_t08olq97rscn3 t52 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l5));
                        gm_f_parse_branch_cq0ln75((void *)&gm_l15, (void *)NULL, cx, NULL, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                        if (t53) {
                        } else {
                            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        gm_t79rbdv4rafe5 t54 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l15) + 8));
                        gm_tcuumjkg5eni6 t55;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t55 + 0), t52);
                        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t55 + 32), t54);
                        gm_b0_1 t56 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t50, &t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                } else {
                    {
                        {
                            void * t57 = gm_l0;
                            uint8_t t58 = gm_f_nth_is_name_oqhoobd(t57, ((uint64_t)1ULL));
                            if (!t58) {
                                goto gm_lb8;
                            }
                            void * t59 = gm_l0;
                            gm_t9qkh0rsooc8d t60;
                            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)60ULL));
                            uint8_t t61 = gm_f_nth_is_3fgqmcb(t59, ((uint64_t)2ULL), t60);
                            if (!t61) {
                                goto gm_lb8;
                            }
                            {
                                void * t62 = gm_l0;
                                gm_tm4pc0emhrv1g t63;
                                gm_f_bump_q2i40re((void *)&t63, t62);
                            }
                            {
                                void * t64 = gm_l0;
                                gm_b16_8 t65;
                                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s1pvh8pfrs3ir));
                                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(6));
                                gm_f_parse_name_figjvbe((void *)&gm_l16, (void *)NULL, cx, NULL, t64, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                            if (t66) {
                            } else {
                                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l16) + 8), 32);
                            }
                            {
                                void * t67 = gm_l0;
                                gm_tm4pc0emhrv1g t68;
                                gm_f_bump_q2i40re((void *)&t68, t67);
                            }
                            {
                                void * t69 = gm_l0;
                                gm_t08olq97rscn3 t70 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
                                gm_f_parse_body_ceee9qv((void *)&gm_l17, (void *)NULL, cx, NULL, t69);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t71 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                if (t71) {
                                } else {
                                    memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                    ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                    goto gm_fdone;
                                }
                                void * t72 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l17) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_ts686ckv8ehm2 t73;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t73 + 0), t70);
                                GM_ST(void *, ((uint8_t *)&t73 + 32), t72);
                                gm_ttja7ii61nila t74;
                                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_ts686ckv8ehm2, ((uint8_t *)&t74 + 8), t73);
                                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                                GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t74);
                                ((uint8_t *)&F.l4)[48] = 1;
                            }
                            goto gm_lb1;
                        }
gm_lb8:;
                        void * t75 = gm_l0;
                        gm_tm4pc0emhrv1g t76;
                        gm_f_bump_q2i40re((void *)&t76, t75);
                        void * t77 = gm_l0;
                        gm_t9qkh0rsooc8d t78;
                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)66ULL));
                        uint8_t t79 = gm_f_at_54906rm(t77, t78);
                        if (t79) {
                            {
                                void * t80 = gm_l0;
                                gm_f_parse_block_tpg3f1i((void *)&gm_l18, (void *)NULL, cx, NULL, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t81 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t81) {
                            } else {
                                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                gm_t79rbdv4rafe5 t82 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l18) + 8));
                                gm_ttja7ii61nila t83;
                                GM_ST(uint8_t, (uint8_t *)&t83 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t83 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t83 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t83 + 8), t82);
                                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                                GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t83);
                                ((uint8_t *)&F.l4)[48] = 1;
                            }
                        } else {
                            void * t84 = gm_l0;
                            void * t85 = gm_l0;
                            gm_f_parse_body_ceee9qv((void *)&gm_l19, (void *)NULL, cx, NULL, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                            if (t86) {
                            } else {
                                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_t79rbdv4rafe5 t87;
                            gm_f_block_of_svjcjuv((void *)&t87, (void *)NULL, cx, NULL, t84, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l19) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ttja7ii61nila t88;
                            GM_ST(uint8_t, (uint8_t *)&t88 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t88 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t88 + 8), t87);
                            GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                            GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t88);
                            ((uint8_t *)&F.l4)[48] = 1;
                        }
                        goto gm_lb1;
                    }
gm_lb7:;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t89 = gm_l0;
    uint32_t t90 = gm_l1;
    gm_tl874t2atnlh3 t91 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t89, t90));
    gm_l7 = t91;
    {
        void * t92 = gm_l0;
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t94 = gm_l7;
        gm_t9t5bnrf784qu t95 = GM_LD(gm_t9t5bnrf784qu, ((uint8_t *)&F.l4));
        gm_t99g4dkn8rrfb t96;
        GM_ST(uint32_t, (uint8_t *)&t96 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t93);
        GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t96 + 16), t95);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 72), t94);
        void * t97 = gm_f_new_ulodmu9((void *)NULL, cx, NULL, &t96, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kdar3pau1ak)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t98 = gm_l7;
        gm_tkb7965eurue0 t99;
        memset(&t99, 0, sizeof t99);
        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)41ULL));
        GM_ST(void *, ((uint8_t *)&t99 + 8), t97);
        gm_f_mk_expr_53qj7nd((void *)&F.l8, t92, &t99, GM_CONV(gm_cseahvg8v7p0vs, t98));
    }
    {
        void * t100 = gm_l0;
        gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_tjvju1g01nmsh t102;
        gm_f_wrap_prefix_1ubklhi((void *)&t102, (void *)NULL, cx, NULL, t100, t101, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t102);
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
__attribute__((aligned(4))) void gm_f_parse_logic_revised_l8koitp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_logic_revised_l8koitp F;
    void * gm_l0; /* p */
    gm_tt7vn9ehj0acr gm_l1; /* chain */
    gm_ts6oqppjh0ba3 gm_l3; /* op */
    gm_b16_8 gm_l4; /* word */
    void * gm_l6; /* operand */
    gm_t08olq97rscn3 gm_l7; /* name */
    gm_tl874t2atnlh3 gm_l9; /* whole */
    GM_STACK_CHECK(&F, 2111u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tghfakulimdv5 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_t4jn8fl3lmk5k gm_l15;
    gm_tghfakulimdv5 gm_l16;
    gm_tghfakulimdv5 gm_l17;
    gm_tghfakulimdv5 gm_l18;
    gm_tghfakulimdv5 gm_l19;
    void * t14 = gm_l0;
    gm_tt7vn9ehj0acr t15 = GM_LD(gm_tt7vn9ehj0acr, (((uint8_t *)t14) + 218));
    gm_l1 = t15;
    void * t16 = gm_l0;
    gm_tt7vn9ehj0acr t17;
    memset(&t17, 0, sizeof t17);
    GM_ST(gm_tt7vn9ehj0acr, (((uint8_t *)t16) + 218), t17);
    {
        void * t18 = gm_l0;
        gm_f_parse_not_a8b3gjf((void *)&gm_l12, (void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t19) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l12) + 8), 96);
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_ts6oqppjh0ba3 t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)20ULL));
                gm_l3 = t20;
                void * t21 = gm_l0;
                gm_t9qkh0rsooc8d t22;
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)20ULL));
                uint8_t t23 = gm_f_at_kw_p0r3sr9(t21, t22);
                if (t23) {
                    gm_ts6oqppjh0ba3 t24;
                    GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)21ULL));
                    gm_l3 = t24;
                } else {
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
                    uint8_t t27 = gm_f_at_kw_p0r3sr9(t25, t26);
                    uint8_t t28 = (uint8_t)!t27;
                    if (t28) {
                        gm_l13 = ((uint8_t)1);
                    } else {
                        void * t29 = gm_l0;
                        uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 128) + 1));
                        gm_l13 = t30;
                    }
                    uint8_t t31 = gm_l13;
                    if (t31) {
                        goto gm_lb1;
                    }
                }
                gm_ts6oqppjh0ba3 t32 = gm_l3;
                uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&t32) + 0));
                uint8_t t34 = (uint8_t)((t33 == ((uint8_t)21ULL)));
                gm_ts6oqppjh0ba3 t35;
                GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)21ULL));
                if (t34) {
                    gm_b16_8 t36;
                    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_spi47lg4tr80j));
                    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(2));
                    gm_l4 = t36;
                } else {
                    gm_b16_8 t37;
                    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s920dpvvv6cej));
                    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
                    gm_l4 = t37;
                }
                {
                    {
                        uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l1))[2] != 0);
                        if (t38) {
                            goto gm_lb5;
                        }
                        gm_l14 = ((uint8_t)1);
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        gm_l14 = ((uint8_t)0);
                        goto gm_lb4;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 390, 12);
                }
gm_lb4:;
                uint8_t t39 = gm_l14;
                if (t39) {
                    gm_ts6oqppjh0ba3 t40 = gm_l3;
                    gm_tt7vn9ehj0acr t41;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t41), t40);
                    ((uint8_t *)&t41)[2] = 1;
                    gm_l1 = t41;
                } else {
                    gm_tt7vn9ehj0acr t42 = gm_l1;
                    gm_ts6oqppjh0ba3 t43 = gm_l3;
                    gm_tt7vn9ehj0acr t44;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t44), t43);
                    ((uint8_t *)&t44)[2] = 1;
                    uint8_t t45 = (!gm_eqcdhc1ipuua(((uint8_t *)&t42), ((uint8_t *)&t44)));
                    if (t45) {
                        void * t46 = gm_l0;
                        void * t47 = gm_l0;
                        gm_tl874t2atnlh3 t48 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t47));
                        gm_b16_8 t49;
                        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_snemlnnsbdb13));
                        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(45));
                        gm_b0_1 t50 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t46, t48, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
                {
                    memset(&F.l5, 0, sizeof F.l5);
                }
                {
                    {
                        uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)&F.l2) + 8) + 0));
                        uint8_t t52 = (uint8_t)(t51 == ((uint8_t)12ULL));
                        if (!t52) {
                            goto gm_lb8;
                        }
                        uint8_t t53 = GM_LD(uint8_t, (((((uint8_t *)&F.l2) + 8) + 8) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)4ULL));
                        if (!t54) {
                            goto gm_lb8;
                        }
                        void * t55 = GM_LD(void *, (((((uint8_t *)&F.l2) + 8) + 8) + 8));
                        gm_l6 = t55;
                        {
                            gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
                            void * t57 = gm_l0;
                            gm_tl874t2atnlh3 t58 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t57));
                            gm_tl874t2atnlh3 t59 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t56), GM_CONV(gm_cseahvg8v7p0vs, t58)));
                            uint32_t t60 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                            void * t61 = gm_l6;
                            uint32_t t62 = GM_LD(uint32_t, ((((uint8_t *)t61) + 80) + 4));
                            gm_b16_8 t63 = gm_l4;
                            gm_tfsuoomh8f1m3 t64;
                            GM_ST(uint32_t, (uint8_t *)&t64 + 20, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t64 + 0), t59);
                            GM_ST(uint32_t, ((uint8_t *)&t64 + 12), t60);
                            GM_ST(uint32_t, ((uint8_t *)&t64 + 16), t62);
                            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 24), t63);
                            GM_ST(uint8_t, (uint8_t *)&F.l5 + 41, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l5 + 42, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l5 + 44, 0);
                            GM_ST(gm_tfsuoomh8f1m3, ((uint8_t *)&F.l5), t64);
                            ((uint8_t *)&F.l5)[40] = 1;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                {
                    void * t65 = gm_l0;
                    gm_tm4pc0emhrv1g t66;
                    gm_f_bump_q2i40re((void *)&t66, t65);
                }
                {
                    {
                        void * t67 = gm_l0;
                        uint8_t t68 = gm_f_nth_is_name_oqhoobd(t67, ((uint64_t)0ULL));
                        if (!t68) {
                            goto gm_lb10;
                        }
                        void * t69 = gm_l0;
                        gm_t9qkh0rsooc8d t70;
                        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)60ULL));
                        uint8_t t71 = gm_f_nth_is_3fgqmcb(t69, ((uint64_t)1ULL), t70);
                        if (!t71) {
                            goto gm_lb10;
                        }
                        {
                            void * t72 = gm_l0;
                            gm_b16_8 t73;
                            GM_ST(void *, (uint8_t *)&t73, (void *)(gm_s1pvh8pfrs3ir));
                            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(6));
                            gm_f_parse_name_figjvbe((void *)&gm_l15, (void *)NULL, cx, NULL, t72, t73);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                        if (t74) {
                        } else {
                            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l7), (((uint8_t *)&gm_l15) + 8), 32);
                        }
                        {
                            void * t75 = gm_l0;
                            gm_tm4pc0emhrv1g t76;
                            gm_f_bump_q2i40re((void *)&t76, t75);
                        }
                        void * t77 = gm_l0;
                        gm_t9qkh0rsooc8d t78;
                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)66ULL));
                        uint8_t t79 = gm_f_at_54906rm(t77, t78);
                        uint8_t t80 = (uint8_t)!t79;
                        if (t80) {
                            void * t81 = gm_l0;
                            gm_ts6oqppjh0ba3 t82 = gm_l3;
                            gm_tt7vn9ehj0acr t83;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t83), t82);
                            ((uint8_t *)&t83)[2] = 1;
                            GM_ST(gm_tt7vn9ehj0acr, (((uint8_t *)t81) + 218), t83);
                        }
                        {
                            void * t84 = gm_l0;
                            gm_f_parse_body_ceee9qv((void *)&gm_l16, (void *)NULL, cx, NULL, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                        if (t85) {
                        } else {
                            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l16) + 8), 96);
                        }
                        void * t86 = gm_l0;
                        gm_tt7vn9ehj0acr t87;
                        memset(&t87, 0, sizeof t87);
                        GM_ST(gm_tt7vn9ehj0acr, (((uint8_t *)t86) + 218), t87);
                        gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
                        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 80));
                        gm_tl874t2atnlh3 t90 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t88), GM_CONV(gm_cseahvg8v7p0vs, t89)));
                        gm_l9 = t90;
                        {
                            void * t91 = gm_l0;
                            void * t92 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l2)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t08olq97rscn3 t93 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l7));
                            gm_t1s75i08qtptd t94;
                            GM_ST(uint8_t, (uint8_t *)&t94 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t94 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t94 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t94), t93);
                            ((uint8_t *)&t94)[32] = 1;
                            void * t95 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ts6oqppjh0ba3 t96 = gm_l3;
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&t96) + 0));
                            uint8_t t98 = (uint8_t)((t97 == ((uint8_t)20ULL)));
                            gm_tjmgfr376jbv2 t99;
                            GM_ST(uint8_t, (uint8_t *)&t99 + 57, 0);
                            GM_ST(uint16_t, (uint8_t *)&t99 + 58, 0);
                            GM_ST(uint32_t, (uint8_t *)&t99 + 60, 0);
                            GM_ST(void *, ((uint8_t *)&t99 + 0), t92);
                            GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t99 + 8), t94);
                            GM_ST(void *, ((uint8_t *)&t99 + 48), t95);
                            GM_ST(uint8_t, ((uint8_t *)&t99 + 56), t98);
                            gm_tl874t2atnlh3 t100 = gm_l9;
                            gm_ts6oqppjh0ba3 t101;
                            GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)20ULL));
                            gm_tkb7965eurue0 t102;
                            GM_ST(uint8_t, (uint8_t *)&t102 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t102 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t102 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)14ULL));
                            GM_ST(gm_tjmgfr376jbv2, ((uint8_t *)&t102 + 8), t99);
                            gm_f_mk_expr_53qj7nd((void *)&F.l2, t91, &t102, GM_CONV(gm_cseahvg8v7p0vs, t100));
                        }
                        {
                            void * t103 = gm_l0;
                            uint32_t t104 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                            gm_b0_1 t105 = gm_f_report_ambiguous_try_9uehp8h((void *)NULL, cx, NULL, t103, &(*(gm_ta8ukqal7r82a *)((uint8_t *)&F.l5)), t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb3;
                    }
gm_lb10:;
                }
gm_lb9:;
                {
                    {
                        void * t106 = gm_l0;
                        gm_t9qkh0rsooc8d t107;
                        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)66ULL));
                        uint8_t t108 = gm_f_at_54906rm(t106, t107);
                        if (!t108) {
                            goto gm_lb12;
                        }
                        void * t109 = gm_l0;
                        uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t109) + 128));
                        uint8_t t111 = (uint8_t)!t110;
                        if (!t111) {
                            goto gm_lb12;
                        }
                        void * t112 = gm_l0;
                        uint8_t t113 = gm_f_case_block_ahead_aoragsv((void *)NULL, cx, NULL, t112);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t113) {
                            {
                                void * t114 = gm_l0;
                                gm_ts6oqppjh0ba3 t115 = gm_l3;
                                gm_tjvju1g01nmsh t116 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l2));
                                gm_f_parse_case_block_qu5q0eo((void *)&gm_l17, (void *)NULL, cx, NULL, t114, &t116, t115);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t117 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                            if (t117) {
                            } else {
                                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l17) + 8), 96);
                            }
                        } else {
                            {
                                void * t118 = gm_l0;
                                gm_f_parse_block_expr_0j6b78q((void *)&gm_l18, (void *)NULL, cx, NULL, t118);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t119 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t119) {
                            } else {
                                memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                                ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l18) + 8), 96);
                            }
                            {
                                void * t120 = gm_l0;
                                gm_ts6oqppjh0ba3 t121 = gm_l3;
                                gm_tjvju1g01nmsh t122 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l2));
                                gm_tjvju1g01nmsh t123 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l10));
                                gm_f_binary_41fr5r5((void *)&F.l2, (void *)NULL, cx, NULL, t120, t121, &t122, &t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        void * t124 = gm_l0;
                        uint32_t t125 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                        gm_b0_1 t126 = gm_f_report_ambiguous_try_9uehp8h((void *)NULL, cx, NULL, t124, &(*(gm_ta8ukqal7r82a *)((uint8_t *)&F.l5)), t125);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb3;
                    }
gm_lb12:;
                }
gm_lb11:;
                {
                    void * t127 = gm_l0;
                    gm_f_parse_not_a8b3gjf((void *)&gm_l19, (void *)NULL, cx, NULL, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t128 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                if (t128) {
                } else {
                    memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                    ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l19) + 8), 96);
                }
                {
                    void * t129 = gm_l0;
                    gm_ts6oqppjh0ba3 t130 = gm_l3;
                    gm_tjvju1g01nmsh t131 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l2));
                    gm_tjvju1g01nmsh t132 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l11));
                    gm_f_binary_41fr5r5((void *)&F.l2, (void *)NULL, cx, NULL, t129, t130, &t131, &t132);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t133 = gm_l0;
                    uint32_t t134 = GM_LD(uint32_t, ((((uint8_t *)&F.l2) + 80) + 8));
                    gm_b0_1 t135 = gm_f_report_ambiguous_try_9uehp8h((void *)NULL, cx, NULL, t133, &(*(gm_ta8ukqal7r82a *)((uint8_t *)&F.l5)), t134);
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
        gm_tjvju1g01nmsh t136 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t136);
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
extern __attribute__((aligned(4))) void gm_f_parse_operand_o8cn39s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_pattern_binding_llafqnj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_pattern_binding_llafqnj F;
    uint32_t gm_l2; /* start */
    void * gm_l3; /* ty */
    uint8_t gm_l4; /* is_const */
    gm_b16_8 gm_l7; /* names */
    gm_t9qkh0rsooc8d gm_l8; /* kind */
    GM_STACK_CHECK(&F, 2384u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tu9pbadek2rhj gm_l10;
    gm_tghfakulimdv5 gm_l11;
    gm_t0u0j6voh3loe gm_l12;
    gm_tm4pc0emhrv1g gm_l13;
    gm_tghfakulimdv5 gm_l14;
    uint8_t gm_l15;
    gm_tghfakulimdv5 gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    void * t11 = F.l0;
    uint8_t t12 = gm_f_pattern_binds_ahead_o32bumc(t11);
    uint8_t t13 = (uint8_t)!t12;
    if (t13) {
        gm_tn7kidprbh6i3 t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
        GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    {
        void * t15 = F.l0;
        gm_closure t16 = ((gm_closure){(void *)gm_f_fn_ea33ol4, (void *)&F.h, cx});
        gm_f_speculate_j6q99ri((void *)&gm_l10, (void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l10))[64] != 0);
    if (t17) {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l10), 64);
    } else {
        gm_tn7kidprbh6i3 t18;
        memset(&t18, 0, sizeof t18);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
        GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    uint32_t t19 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 48) + 4));
    gm_l2 = t19;
    gm_l3 = ((void *)0);
    gm_l4 = ((uint8_t)0);
    void * t20 = F.l0;
    gm_t9qkh0rsooc8d t21;
    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)56ULL));
    uint8_t t22 = gm_f_eat_qmock9g(t20, t21);
    if (t22) {
        {
            void * t23 = F.l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l11, (void *)NULL, cx, NULL, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
        if (t24) {
        } else {
            memset(&(*(gm_tikd80p3n6gev *)gm_out), 0, sizeof (*(gm_tikd80p3n6gev *)gm_out));
            ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t25 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l11) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t25;
        }
        void * t26 = F.l0;
        gm_t9qkh0rsooc8d t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)56ULL));
        uint8_t t28 = gm_f_eat_qmock9g(t26, t27);
        if (t28) {
            gm_l4 = ((uint8_t)1);
        } else {
            void * t29 = F.l0;
            gm_b16_8 t30;
            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_scr7nb74j7vhg));
            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(40));
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)22ULL));
            gm_t0u0j6voh3loe t32 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t29, t31, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t32;
            uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
            if (t33) {
            } else {
                memset(&(*(gm_tikd80p3n6gev *)gm_out), 0, sizeof (*(gm_tikd80p3n6gev *)gm_out));
                ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 4));
        }
    } else {
        {
            void * t35 = F.l0;
            gm_f_bump_q2i40re((void *)&gm_l13, t35);
        }
        {
            gm_t9qkh0rsooc8d t36;
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)54ULL));
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)8ULL));
            if (t38) {
                gm_t9qkh0rsooc8d t39 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l13) + 8));
                t38 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t39), ((uint8_t *)&t36));
            }
            uint8_t t40 = (uint8_t)(t38);
            gm_t3fcbuehh3bs2 t41 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l13));
            gm_t3fcbuehh3bs2 t42;
            GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t42 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t42 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t42 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t42 + 8), t36);
            gm_l4 = t40;
        }
    }
    {
        void * t43 = F.l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l14, (void *)NULL, cx, NULL, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t44 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t44) {
    } else {
        memset(&(*(gm_tikd80p3n6gev *)gm_out), 0, sizeof (*(gm_tikd80p3n6gev *)gm_out));
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l14) + 8), 96);
    }
    {
        {
            {
                {
                    uint8_t t45 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                    if (t45) {
                        goto gm_lb4;
                    }
                    gm_l15 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l15 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 304, 8);
            }
gm_lb3:;
            uint8_t t46 = gm_l15;
            if (!t46) {
                goto gm_lb2;
            }
            void * t47 = F.l0;
            gm_t9qkh0rsooc8d t48;
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)6ULL));
            uint8_t t49 = gm_f_eat_kw_tvv0v3e(t47, t48);
            if (!t49) {
                goto gm_lb2;
            }
            {
                {
                    void * t50 = F.l0;
                    uint8_t t51 = gm_f_nth_is_name_oqhoobd(t50, ((uint64_t)0ULL));
                    if (!t51) {
                        goto gm_lb7;
                    }
                    void * t52 = F.l0;
                    gm_t9qkh0rsooc8d t53;
                    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)60ULL));
                    uint8_t t54 = gm_f_nth_is_3fgqmcb(t52, ((uint64_t)1ULL), t53);
                    if (!t54) {
                        goto gm_lb7;
                    }
                    void * t55 = F.l0;
                    void * t56 = F.l0;
                    gm_tl874t2atnlh3 t57 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t56));
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sitbu884cbr46));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(95));
                    gm_b0_1 t59 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t55, t57, t58);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t60 = F.l0;
                        gm_tm4pc0emhrv1g t61;
                        gm_f_bump_q2i40re((void *)&t61, t60);
                    }
                    {
                        void * t62 = F.l0;
                        gm_tm4pc0emhrv1g t63;
                        gm_f_bump_q2i40re((void *)&t63, t62);
                    }
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            {
                void * t64 = F.l0;
                gm_f_parse_body_ceee9qv((void *)&gm_l16, (void *)NULL, cx, NULL, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (t65) {
            } else {
                memset(&(*(gm_tikd80p3n6gev *)gm_out), 0, sizeof (*(gm_tikd80p3n6gev *)gm_out));
                ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l16) + 8), 96);
            }
            {
                gm_t473rhe80jeqp t66 = GM_LD(gm_t473rhe80jeqp, ((uint8_t *)&F.l1));
                void * t67 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t68 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l6)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl63sg7qvj9at t69;
                GM_ST(gm_t473rhe80jeqp, ((uint8_t *)&t69 + 0), t66);
                GM_ST(void *, ((uint8_t *)&t69 + 64), t67);
                GM_ST(void *, ((uint8_t *)&t69 + 72), t68);
                gm_tlkcd2an9gatb t70;
                memset(&t70, 0, sizeof t70);
                GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)6ULL));
                GM_ST(gm_tl63sg7qvj9at, ((uint8_t *)&t70 + 8), t69);
                gm_tn7kidprbh6i3 t71;
                GM_ST(uint8_t, (uint8_t *)&t71 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t71 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t71 + 124, 0);
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t71), t70);
                ((uint8_t *)&t71)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
                GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t71);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t72 = (void *)((uint8_t *)&F.l1);
                gm_f_plain_names_j487325((void *)&gm_l17, (void *)NULL, cx, NULL, t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (!t73) {
                goto gm_lb9;
            }
            gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
            gm_l7 = t74;
            uint8_t t75 = gm_l4;
            if (t75) {
                gm_t9qkh0rsooc8d t76;
                GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)0ULL));
                gm_l8 = t76;
            } else {
                gm_t9qkh0rsooc8d t77;
                GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)1ULL));
                gm_l8 = t77;
            }
            {
                void * t78 = F.l0;
                uint32_t t79 = gm_f_next_id_a7upaf4(t78);
                gm_b16_8 t80 = gm_l7;
                void * t81 = gm_l3;
                gm_t9qkh0rsooc8d t82 = gm_l8;
                void * t83 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t84 = F.l0;
                uint32_t t85 = gm_l2;
                gm_tl874t2atnlh3 t86 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t84, t85));
                GM_ST(uint32_t, (uint8_t *)&F.l9 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&F.l9 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l9 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l9 + 36, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l9 + 60, 0);
                GM_ST(uint32_t, ((uint8_t *)&F.l9 + 0), t79);
                GM_ST(gm_b16_8, ((uint8_t *)&F.l9 + 8), t80);
                GM_ST(void *, ((uint8_t *)&F.l9 + 24), t81);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l9 + 32), t82);
                GM_ST(void *, ((uint8_t *)&F.l9 + 40), t83);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l9 + 48), t86);
            }
            {
                gm_b16_8 t87 = gm_f_empty_slice_atlcs4j();
                gm_tv2uf4leil5hq t88 = GM_LD(gm_tv2uf4leil5hq, ((uint8_t *)&F.l9));
                gm_taiafe1jasg4m t89;
                GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t87);
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t89 + 16), t88);
                gm_tlkcd2an9gatb t90;
                memset(&t90, 0, sizeof t90);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)0ULL));
                GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t90 + 8), t89);
                gm_tn7kidprbh6i3 t91;
                GM_ST(uint8_t, (uint8_t *)&t91 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t91 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t91 + 124, 0);
                GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t91), t90);
                ((uint8_t *)&t91)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
                GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t91);
                goto gm_fdone;
            }
        }
gm_lb9:;
    }
gm_lb8:;
    void * t92 = F.l0;
    gm_tl874t2atnlh3 t93 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 48));
    gm_b16_8 t94;
    GM_ST(void *, (uint8_t *)&t94, (void *)(gm_stiq93pl2lh51));
    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(111));
    gm_b0_1 t95 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t92, t93, t94);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t96 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlkcd2an9gatb t97;
        memset(&t97, 0, sizeof t97);
        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t97 + 8), t96);
        gm_tn7kidprbh6i3 t98;
        GM_ST(uint8_t, (uint8_t *)&t98 + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&t98 + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&t98 + 124, 0);
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t98), t97);
        ((uint8_t *)&t98)[120] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out))[0] = 0;
        GM_ST(gm_tn7kidprbh6i3, ((uint8_t *)&(*(gm_tikd80p3n6gev *)gm_out) + 8), t98);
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
__attribute__((aligned(4))) void gm_f_parse_payload_vjr72b5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_payload_vjr72b5 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    uint8_t gm_l2; /* named */
    gm_toh0ootodhjue gm_l3; /* old */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t08olq97rscn3 gm_l9; /* n */
    GM_STACK_CHECK(&F, 1830u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l10;
    gm_t4jn8fl3lmk5k gm_l11;
    gm_t0u0j6voh3loe gm_l12;
    gm_tghfakulimdv5 gm_l13;
    gm_tghfakulimdv5 gm_l14;
    gm_t0u0j6voh3loe gm_l15;
    {
        void * t17 = gm_l0;
        uint32_t t18 = gm_f_lo_fp82gt4(t17);
        gm_l1 = t18;
        void * t19 = gm_l0;
        uint8_t t20 = gm_f_paren_has_colon_oeh66f1(t19);
        gm_l2 = t20;
        {
            void * t21 = gm_l0;
            gm_tm4pc0emhrv1g t22;
            gm_f_bump_q2i40re((void *)&t22, t21);
        }
        void * t23 = gm_l0;
        gm_toh0ootodhjue t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t24 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t24 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t25 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t23, GM_CONV(gm_cs3cuou245tr5f, t24)));
        gm_l3 = t25;
        {
            gm_trqfvmjtt4sij t26;
            gm_f_list_fvvkq82((void *)&t26, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld16_1;
            }
            F.l4 = t26;
        }
        {
            for (;;) {
                void * t27 = gm_l0;
                gm_t9qkh0rsooc8d t28;
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)63ULL));
                uint8_t t29 = gm_f_at_54906rm(t27, t28);
                uint8_t t30 = (uint8_t)!t29;
                if (!t30) {
                    goto gm_lb2;
                }
                {
                    uint8_t t31 = gm_l2;
                    if (t31) {
                        {
                            gm_trqfvmjtt4sij t32;
                            gm_f_list_mho6jfm((void *)&t32, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                            F.l5 = t32;
                        }
                        {
                            void * t33 = (void *)((uint8_t *)&F.l5);
                            void * t34 = gm_l0;
                            gm_b16_8 t35;
                            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_stjafkt8gs4e7));
                            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(12));
                            gm_f_parse_name_figjvbe((void *)&gm_l10, (void *)NULL, cx, NULL, t34, t35);
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                            uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                            if (t36) {
                            } else {
                                memset(&F.ret, 0, sizeof F.ret);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld16_1;
                            }
                            gm_b0_1 t37 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t33, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l10) + 8)));
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                        }
                        {
                            for (;;) {
                                void * t38 = gm_l0;
                                gm_t9qkh0rsooc8d t39;
                                GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)57ULL));
                                uint8_t t40 = gm_f_eat_qmock9g(t38, t39);
                                if (!t40) {
                                    goto gm_lb5;
                                }
                                {
                                    void * t41 = (void *)((uint8_t *)&F.l5);
                                    void * t42 = gm_l0;
                                    gm_b16_8 t43;
                                    GM_ST(void *, (uint8_t *)&t43, (void *)(gm_stjafkt8gs4e7));
                                    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(12));
                                    gm_f_parse_name_figjvbe((void *)&gm_l11, (void *)NULL, cx, NULL, t42, t43);
                                    if (gm_unw.kind) {
                                        goto gm_ld16_1;
                                    }
                                    uint8_t t44 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                                    if (t44) {
                                    } else {
                                        memset(&F.ret, 0, sizeof F.ret);
                                        ((uint8_t *)&F.ret)[0] = 1;
                                        GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                        goto gm_ld16_1;
                                    }
                                    gm_b0_1 t45 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t41, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l11) + 8)));
                                    if (gm_unw.kind) {
                                        goto gm_ld16_1;
                                    }
                                }
gm_lb7:;
                            }
                        }
gm_lb5:;
                        void * t46 = gm_l0;
                        gm_b16_8 t47;
                        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sfuh3dki1la7r));
                        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(31));
                        gm_t9qkh0rsooc8d t48;
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)56ULL));
                        gm_t0u0j6voh3loe t49 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t46, t48, t47);
                        if (gm_unw.kind) {
                            goto gm_ld16_1;
                        }
                        gm_l12 = t49;
                        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                        if (t50) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld16_1;
                        }
                        gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l12) + 4));
                        {
                            void * t52 = gm_l0;
                            gm_f_parse_type_2m93dtq((void *)&gm_l13, (void *)NULL, cx, NULL, t52);
                            if (gm_unw.kind) {
                                goto gm_ld16_1;
                            }
                        }
                        uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                        if (t53) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld16_1;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l13) + 8), 96);
                        }
                        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_l7 = t54;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t55 = gm_l8;
                                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t57 = (t55 < t56);
                                if (!t57) {
                                    goto gm_lb8;
                                }
                                {
                                    void * t58 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t60 = gm_l8;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&gm_l9), (((uint8_t *)t58) + (uintptr_t)t60 * 32), 32);
                                            }
                                            {
                                                void * t61 = (void *)((uint8_t *)&F.l4);
                                                gm_t08olq97rscn3 t62 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l9));
                                                gm_t1s75i08qtptd t63;
                                                GM_ST(uint8_t, (uint8_t *)&t63 + 33, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t63 + 34, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t63 + 36, 0);
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t63), t62);
                                                ((uint8_t *)&t63)[32] = 1;
                                                gm_tjvju1g01nmsh t64 = GM_LD(gm_tjvju1g01nmsh, ((uint8_t *)&F.l6));
                                                gm_t210hqmf9borq t65;
                                                GM_ST(uint8_t, (uint8_t *)&t65 + 137, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t65 + 138, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t65 + 140, 0);
                                                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t65 + 0), t63);
                                                GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&t65 + 40), t64);
                                                GM_ST(uint8_t, ((uint8_t *)&t65 + 136), ((uint8_t)0));
                                                gm_b0_1 t66 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t61, &t65);
                                                if (gm_unw.kind) {
                                                    goto gm_ld16_1;
                                                }
                                            }
                                            goto gm_lb11;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 717, 13);
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                uint64_t t67 = gm_l8;
                                uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
                                uint64_t t70 = r68;
                                gm_l8 = t70;
                            }
                        }
gm_lb8:;
                    } else {
                        void * t71 = (void *)((uint8_t *)&F.l4);
                        gm_t1s75i08qtptd t72;
                        memset(&t72, 0, sizeof t72);
                        void * t73 = gm_l0;
                        gm_f_parse_type_2m93dtq((void *)&gm_l14, (void *)NULL, cx, NULL, t73);
                        if (gm_unw.kind) {
                            goto gm_ld16_1;
                        }
                        uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                        if (t74) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld16_1;
                        }
                        gm_tjvju1g01nmsh t75 = GM_LD(gm_tjvju1g01nmsh, (((uint8_t *)&gm_l14) + 8));
                        gm_t210hqmf9borq t76;
                        GM_ST(uint8_t, (uint8_t *)&t76 + 137, 0);
                        GM_ST(uint16_t, (uint8_t *)&t76 + 138, 0);
                        GM_ST(uint32_t, (uint8_t *)&t76 + 140, 0);
                        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t76 + 0), t72);
                        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&t76 + 40), t75);
                        GM_ST(uint8_t, ((uint8_t *)&t76 + 136), ((uint8_t)0));
                        gm_b0_1 t77 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t71, &t76);
                        if (gm_unw.kind) {
                            goto gm_ld16_1;
                        }
                    }
                    void * t78 = gm_l0;
                    gm_t9qkh0rsooc8d t79;
                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)57ULL));
                    uint8_t t80 = gm_f_eat_qmock9g(t78, t79);
                    uint8_t t81 = (uint8_t)!t80;
                    if (t81) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t82 = gm_l0;
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sa4plaoqbs4lg));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(20));
        gm_t9qkh0rsooc8d t84;
        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t85 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t82, t84, t83);
        if (gm_unw.kind) {
            goto gm_ld16_1;
        }
        gm_l15 = t85;
        uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t86) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld16_1;
        }
        gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l15) + 4));
        {
            {
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                uint8_t t89 = ((t88 == ((uint64_t)1ULL)));
                if (!t89) {
                    goto gm_lb14;
                }
                uint8_t t90 = gm_l2;
                uint8_t t91 = (uint8_t)!t90;
                if (!t91) {
                    goto gm_lb14;
                }
                {
                    void * t92 = GM_LD(void *, ((uint8_t *)&F.l4));
                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t93, gm_srcjul7t27t93fh, 724, 46);
                    gm_tjvju1g01nmsh t94 = GM_LD(gm_tjvju1g01nmsh, ((((uint8_t *)t92) + (uintptr_t)((uint64_t)0ULL) * 144) + 40));
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&F.ret + 8), t94);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld16_1;
                }
            }
gm_lb14:;
        }
gm_lb13:;
        {
            void * t95 = gm_l0;
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            void * t97 = gm_l0;
            uint32_t t98 = gm_l1;
            gm_tkb7965eurue0 t99;
            memset(&t99, 0, sizeof t99);
            GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)10ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t99 + 8), t96);
            gm_tl874t2atnlh3 t100 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t97, t98));
            gm_tjvju1g01nmsh t101;
            gm_f_mk_expr_53qj7nd((void *)&t101, t95, &t99, GM_CONV(gm_cseahvg8v7p0vs, t100));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&F.ret + 8), t101);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld16_1;
        }
    }
    {
        void * t102 = gm_l0;
        gm_toh0ootodhjue t103 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t102) + 128), t103);
    }
    goto gm_ls104;
gm_ld16_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t105 = gm_l0;
        gm_toh0ootodhjue t106 = gm_l3;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t105) + 128), t106);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls104:;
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
inline __attribute__((aligned(4))) void gm_f_parse_resume_revised_3sehked(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_resume_revised_3sehked F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_toh0ootodhjue gm_l2; /* old */
    void * gm_l4; /* value */
    GM_STACK_CHECK(&F, 764u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l5;
    gm_tghfakulimdv5 gm_l6;
    gm_tghfakulimdv5 gm_l7;
    gm_t0u0j6voh3loe gm_l8;
    {
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_lo_fp82gt4(t6);
        gm_l1 = t7;
        {
            void * t8 = gm_l0;
            gm_tm4pc0emhrv1g t9;
            gm_f_bump_q2i40re((void *)&t9, t8);
        }
        void * t10 = gm_l0;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sp37n01cv12uv));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(30));
        gm_t9qkh0rsooc8d t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)62ULL));
        gm_t0u0j6voh3loe t13 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t10, t12, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t13;
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t14) {
        } else {
            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
        void * t16 = gm_l0;
        gm_toh0ootodhjue t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t17 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t17 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t18 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t16, GM_CONV(gm_cs3cuou245tr5f, t17)));
        gm_l2 = t18;
        {
            void * t19 = gm_l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l6, (void *)NULL, cx, NULL, t19);
            if (gm_unw.kind) {
                goto gm_ld5_1;
            }
        }
        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t20) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld5_1;
        }
        {
            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 96);
        }
        gm_l4 = ((void *)0);
        {
            {
                void * t21 = gm_l0;
                gm_t9qkh0rsooc8d t22;
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
                uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
                if (!t23) {
                    goto gm_lb3;
                }
                void * t24 = gm_l0;
                gm_t9qkh0rsooc8d t25;
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)63ULL));
                uint8_t t26 = gm_f_at_54906rm(t24, t25);
                uint8_t t27 = (uint8_t)!t26;
                if (!t27) {
                    goto gm_lb3;
                }
                {
                    void * t28 = gm_l0;
                    gm_f_parse_expr_bkb2n6e((void *)&gm_l7, (void *)NULL, cx, NULL, t28);
                    if (gm_unw.kind) {
                        goto gm_ld5_1;
                    }
                }
                uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t29) {
                } else {
                    memset(&F.ret, 0, sizeof F.ret);
                    ((uint8_t *)&F.ret)[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld5_1;
                }
                {
                    void * t30 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&gm_l7) + 8)));
                    if (gm_unw.kind) {
                        goto gm_ld5_1;
                    }
                    gm_l4 = t30;
                }
                void * t31 = gm_l0;
                gm_t9qkh0rsooc8d t32;
                GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)57ULL));
                uint8_t t33 = gm_f_eat_qmock9g(t31, t32);
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        void * t34 = gm_l0;
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_srde9g7jkr6t8));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(18));
        gm_t9qkh0rsooc8d t36;
        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t37 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t34, t36, t35);
        if (gm_unw.kind) {
            goto gm_ld5_1;
        }
        gm_l8 = t37;
        uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t38) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld5_1;
        }
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
        {
            void * t40 = gm_l0;
            void * t41 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_ld5_1;
            }
            void * t42 = gm_l4;
            gm_t3mf58gv9kf3n t43;
            GM_ST(void *, ((uint8_t *)&t43 + 0), t41);
            GM_ST(void *, ((uint8_t *)&t43 + 8), t42);
            void * t44 = gm_l0;
            uint32_t t45 = gm_l1;
            gm_tkb7965eurue0 t46;
            memset(&t46, 0, sizeof t46);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)49ULL));
            GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t46 + 8), t43);
            gm_tl874t2atnlh3 t47 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t44, t45));
            gm_tjvju1g01nmsh t48;
            gm_f_mk_expr_53qj7nd((void *)&t48, t40, &t46, GM_CONV(gm_cseahvg8v7p0vs, t47));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&F.ret + 8), t48);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld5_1;
        }
    }
    {
        void * t49 = gm_l0;
        gm_toh0ootodhjue t50 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t49) + 128), t50);
    }
    goto gm_ls51;
gm_ld5_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t52 = gm_l0;
        gm_toh0ootodhjue t53 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t52) + 128), t53);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls51:;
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
inline __attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_seq_expr_6up60aa F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 1197u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tp2ggrdijaa14 gm_l5;
    gm_tp2ggrdijaa14 gm_l6;
    void * t5 = gm_l0;
    uint32_t t6 = gm_f_lo_fp82gt4(t5);
    gm_l1 = t6;
    {
        void * t7 = gm_l0;
        gm_f_parse_elem_0jqgk59((void *)&gm_l5, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 144);
    }
    void * t9 = gm_l0;
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)58ULL));
    uint8_t t11 = gm_f_at_54906rm(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        void * t13 = gm_l0;
        gm_tjvju1g01nmsh t14;
        gm_f_stmt_expr_vt80l79((void *)&t14, (void *)NULL, cx, NULL, t13, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_ir0h3tc((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t17 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t16, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t18 = gm_l0;
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)58ULL));
            uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                {
                    void * t21 = gm_l0;
                    gm_t3fcbuehh3bs2 t22;
                    gm_f_kind_k239kpg((void *)&t22, t21);
                    gm_t9qkh0rsooc8d t23;
                    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)57ULL));
                    gm_t9qkh0rsooc8d t24;
                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)63ULL));
                    gm_t9qkh0rsooc8d t25;
                    GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)65ULL));
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)67ULL));
                    gm_t3fcbuehh3bs2 t27;
                    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t27 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t27 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t27 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t27 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)10ULL));
                    gm_t3fcbuehh3bs2 t28;
                    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t28 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t28 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t28 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t28 + 8), t23);
                    gm_t3fcbuehh3bs2 t29;
                    GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t29 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t29 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t29 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 8), t24);
                    gm_t3fcbuehh3bs2 t30;
                    GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t30 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t30 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t30 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t30 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t30 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t30 + 8), t25);
                    gm_t3fcbuehh3bs2 t31;
                    GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t31 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t31 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t31 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t31 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t31 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t31 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t31 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t31 + 8), t26);
                    gm_tak1k6bk5qcen t32;
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t32 + 0), t27);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t32 + 32), t28);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t32 + 64), t29);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t32 + 96), t30);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t32 + 128), t31);
                    uint8_t t33 = 0;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t32) + 0, ((uint8_t *)&t22))) t33 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t32) + 32, ((uint8_t *)&t22))) t33 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t32) + 64, ((uint8_t *)&t22))) t33 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t32) + 96, ((uint8_t *)&t22))) t33 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t32) + 128, ((uint8_t *)&t22))) t33 = 1;
                    uint8_t t34 = (uint8_t)(t33);
                    if (t34) {
                        goto gm_lb1;
                    }
                }
                {
                    void * t35 = (void *)((uint8_t *)&F.l3);
                    void * t36 = gm_l0;
                    gm_f_parse_elem_0jqgk59((void *)&gm_l6, (void *)NULL, cx, NULL, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
                    if (t37) {
                    } else {
                        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
                        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t38 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t35, &(*(gm_te4hbpnf5nka0 *)(((uint8_t *)&gm_l6) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t39 = gm_l0;
    uint32_t t40 = gm_l1;
    gm_tl874t2atnlh3 t41 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t39, t40));
    gm_l4 = t41;
    {
        void * t42 = gm_l0;
        void * t43 = gm_l0;
        uint32_t t44 = gm_f_next_id_a7upaf4(t43);
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t46 = gm_l4;
        gm_t79rbdv4rafe5 t47;
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t47 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t44);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47 + 24), t46);
        gm_tl874t2atnlh3 t48 = gm_l4;
        gm_tkb7965eurue0 t49;
        GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t49 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t49 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t49 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)45ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t49 + 8), t47);
        gm_tjvju1g01nmsh t50;
        gm_f_mk_expr_53qj7nd((void *)&t50, t42, &t49, GM_CONV(gm_cseahvg8v7p0vs, t48));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t50);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_seq_until_4te5n7g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_seq_until_4te5n7g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* close */
    gm_toh0ootodhjue gm_l2; /* old */
    uint32_t gm_l4; /* start */
    uint64_t gm_l5; /* before */
    uint8_t gm_l6; /* block_like */
    gm_tl874t2atnlh3 gm_l8; /* at */
    GM_STACK_CHECK(&F, 1005u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tp2ggrdijaa14 gm_l9;
    uint8_t gm_l10;
    {
        void * t11 = gm_l0;
        gm_toh0ootodhjue t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t12 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t12 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t13 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t11, GM_CONV(gm_cs3cuou245tr5f, t12)));
        gm_l2 = t13;
        gm_trqfvmjtt4sij t14;
        gm_f_list_ir0h3tc((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_ld10_1;
        }
        F.l3 = t14;
        {
            for (;;) {
                void * t15 = gm_l0;
                gm_t9qkh0rsooc8d t16 = gm_l1;
                uint8_t t17 = gm_f_at_54906rm(t15, t16);
                uint8_t t18 = (uint8_t)!t17;
                if (!t18) {
                    goto gm_lb2;
                }
                void * t19 = gm_l0;
                uint8_t t20 = gm_f_at_eof_ebcpkv0(t19);
                uint8_t t21 = (uint8_t)!t20;
                if (!t21) {
                    goto gm_lb2;
                }
                {
                    void * t22 = gm_l0;
                    uint32_t t23 = gm_f_lo_fp82gt4(t22);
                    gm_l4 = t23;
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 72));
                    gm_l5 = t25;
                    void * t26 = gm_l0;
                    uint8_t t27 = gm_f_starts_block_like_8e0988t(t26);
                    gm_l6 = t27;
                    {
                        {
                            {
                                void * t28 = gm_l0;
                                gm_f_parse_elem_0jqgk59((void *)&gm_l9, (void *)NULL, cx, NULL, t28);
                                if (gm_unw.kind) {
                                    goto gm_ld10_1;
                                }
                            }
                            uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                            if (!t29) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l9) + 8), 144);
                            }
                            {
                                void * t30 = (void *)((uint8_t *)&F.l3);
                                gm_b0_1 t31 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t30, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)&F.l7)));
                                if (gm_unw.kind) {
                                    goto gm_ld10_1;
                                }
                            }
                            {
                                {
                                    void * t32 = gm_l0;
                                    gm_t9qkh0rsooc8d t33;
                                    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)58ULL));
                                    uint8_t t34 = gm_f_eat_qmock9g(t32, t33);
                                    uint8_t t35 = (uint8_t)!t34;
                                    if (!t35) {
                                        goto gm_lb8;
                                    }
                                    void * t36 = gm_l0;
                                    gm_t9qkh0rsooc8d t37 = gm_l1;
                                    uint8_t t38 = gm_f_at_54906rm(t36, t37);
                                    uint8_t t39 = (uint8_t)!t38;
                                    if (!t39) {
                                        goto gm_lb8;
                                    }
                                    uint8_t t40 = gm_l6;
                                    if (t40) {
                                        void * t41 = gm_l0;
                                        uint8_t t42 = gm_f_after_brace_899jftv(t41);
                                        gm_l10 = t42;
                                    } else {
                                        gm_l10 = ((uint8_t)0);
                                    }
                                    uint8_t t43 = gm_l10;
                                    uint8_t t44 = (uint8_t)!t43;
                                    if (!t44) {
                                        goto gm_lb8;
                                    }
                                    void * t45 = gm_l0;
                                    gm_t9qkh0rsooc8d t46 = gm_l1;
                                    gm_b0_1 t47 = gm_f_missing_semi_ovd1mee((void *)NULL, cx, NULL, t45, t46);
                                    if (gm_unw.kind) {
                                        goto gm_ld10_1;
                                    }
                                    void * t48 = gm_l0;
                                    void * t49 = gm_l0;
                                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)t49) + 72));
                                    gm_t9qkh0rsooc8d t51 = gm_l1;
                                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&t51) + 0));
                                    uint8_t t53 = (uint8_t)(!(t52 == ((uint8_t)67ULL)));
                                    gm_t9qkh0rsooc8d t54;
                                    GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)67ULL));
                                    gm_f_recover_revised_from_cf0d58n(t48, t50, t53);
                                    goto gm_lb7;
                                }
gm_lb8:;
                            }
gm_lb7:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t55 = gm_l0;
                        uint64_t t56 = gm_l5;
                        gm_t9qkh0rsooc8d t57 = gm_l1;
                        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&t57) + 0));
                        uint8_t t59 = (uint8_t)(!(t58 == ((uint8_t)67ULL)));
                        gm_t9qkh0rsooc8d t60;
                        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)67ULL));
                        gm_f_recover_revised_from_cf0d58n(t55, t56, t59);
                        void * t61 = gm_l0;
                        uint32_t t62 = gm_l4;
                        gm_tl874t2atnlh3 t63 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t61, t62));
                        gm_l8 = t63;
                        {
                            void * t64 = (void *)((uint8_t *)&F.l3);
                            void * t65 = gm_l0;
                            uint32_t t66 = gm_f_next_id_a7upaf4(t65);
                            void * t67 = gm_l0;
                            gm_tl874t2atnlh3 t68 = gm_l8;
                            gm_tjvju1g01nmsh t69;
                            gm_f_error_expr_dhdi86k((void *)&t69, t67, GM_CONV(gm_cseahvg8v7p0vs, t68));
                            void * t70 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t69);
                            if (gm_unw.kind) {
                                goto gm_ld10_1;
                            }
                            gm_tl874t2atnlh3 t71 = gm_l8;
                            gm_tlkcd2an9gatb t72;
                            memset(&t72, 0, sizeof t72);
                            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t72 + 8), t70);
                            gm_te4hbpnf5nka0 t73;
                            GM_ST(uint32_t, (uint8_t *)&t73 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t73 + 140, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t73 + 0), t66);
                            GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t73 + 8), t72);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t73 + 128), t71);
                            gm_b0_1 t74 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t64, &t73);
                            if (gm_unw.kind) {
                                goto gm_ld10_1;
                            }
                        }
                    }
gm_lb5:;
                    void * t75 = gm_l0;
                    uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 72));
                    uint64_t t77 = gm_l5;
                    uint8_t t78 = ((t76 == t77));
                    if (t78) {
                        void * t79 = gm_l0;
                        gm_tm4pc0emhrv1g t80;
                        gm_f_bump_q2i40re((void *)&t80, t79);
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        F.ret = t81;
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
        goto gm_ld10_1;
    }
    {
        void * t82 = gm_l0;
        gm_toh0ootodhjue t83 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t82) + 128), t83);
    }
    goto gm_ls84;
gm_ld10_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t85 = gm_l0;
        gm_toh0ootodhjue t86 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t85) + 128), t86);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls84:;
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
inline __attribute__((aligned(4))) void gm_f_parse_top_destructuring_d6r08d8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_top_destructuring_d6r08d8 F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tikd80p3n6gev gm_l4;
    void * t4 = gm_l0;
    gm_tl874t2atnlh3 t5 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t4));
    gm_l1 = t5;
    {
        void * t6 = gm_l0;
        gm_f_parse_pattern_binding_llafqnj((void *)&gm_l4, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l4) + 8), 128);
    }
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l2))[120] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)&F.l2) + 8) + 16), 64);
            }
            {
                gm_tv2uf4leil5hq t11 = GM_LD(gm_tv2uf4leil5hq, ((uint8_t *)&F.l3));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 0;
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), t11);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    gm_tl874t2atnlh3 t13 = gm_l1;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sb4luagqqd8ft));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(67));
    gm_b0_1 t15 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_parse_untagged_union_6vrru2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_untagged_union_6vrru2r F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_tl874t2atnlh3 gm_l2; /* kw */
    gm_th2lqbo77pvsc gm_l3; /* params */
    gm_b16_8 gm_l4; /* fields */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l12; /* n */
    gm_tl874t2atnlh3 gm_l14; /* whole */
    GM_STACK_CHECK(&F, 1621u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l17;
    gm_tm4pc0emhrv1g gm_l18;
    gm_tt7ek1a8bopcl gm_l19;
    gm_t0u0j6voh3loe gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    void * t18 = gm_l0;
    gm_b16_8 t19;
    GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sapag1m4a00vt));
    GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(15));
    gm_t9qkh0rsooc8d t20 = gm_f_deny_in_head_06d9o22((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l17 = t20;
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t21) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t22 = gm_l0;
    uint32_t t23 = gm_f_lo_fp82gt4(t22);
    gm_l1 = t23;
    {
        void * t24 = gm_l0;
        gm_f_bump_q2i40re((void *)&gm_l18, t24);
    }
    gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l18) + 32));
    gm_l2 = t25;
    {
        memset(&gm_l3, 0, sizeof gm_l3);
    }
    void * t26 = gm_l0;
    gm_t9qkh0rsooc8d t27;
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)62ULL));
    uint8_t t28 = gm_f_at_54906rm(t26, t27);
    if (t28) {
        {
            void * t29 = gm_l0;
            gm_f_parse_decl_params_ftnplpo((void *)&gm_l19, (void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t30 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
        if (t30) {
        } else {
            memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
            ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l3), t31);
            ((uint8_t *)&gm_l3)[16] = 1;
        }
    }
    void * t32 = gm_l0;
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s8qn6r2vquv2d));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(23));
    gm_t9qkh0rsooc8d t34;
    GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t35 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t32, t34, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l20 = t35;
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
    if (t36) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 4));
    void * t38 = gm_l0;
    gm_b16_8 t39 = gm_f_parse_struct_members_rj26glk((void *)NULL, cx, NULL, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t39;
    {
        gm_trqfvmjtt4sij t40;
        gm_f_list_g2q4cds((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t40;
    }
    gm_b16_8 t41 = gm_l4;
    gm_l6 = t41;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t42 = gm_l7;
            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t44 = (t42 < t43);
            if (!t44) {
                goto gm_lb1;
            }
            {
                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t47 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t45) + (uintptr_t)t47 * 80), 80);
                        {
                            {
                                uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l8) + 8), 72);
                                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                uint8_t t51 = (t50 > ((uint64_t)0ULL));
                                if (t51) {
                                    gm_l23 = ((uint8_t)1);
                                } else {
                                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 17));
                                    gm_l23 = t52;
                                }
                                uint8_t t53 = gm_l23;
                                if (t53) {
                                    gm_l22 = ((uint8_t)1);
                                } else {
                                    gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l9) + 16));
                                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&t54) + 0));
                                    uint8_t t56 = (uint8_t)(!(t55 == ((uint8_t)0ULL)));
                                    gm_t9qkh0rsooc8d t57;
                                    GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
                                    gm_l22 = t56;
                                }
                                uint8_t t58 = gm_l22;
                                if (t58) {
                                    gm_l21 = ((uint8_t)1);
                                } else {
                                    {
                                        {
                                            uint8_t t59 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l9) + 48)) != 0);
                                            if (t59) {
                                                goto gm_lb9;
                                            }
                                            gm_l24 = ((uint8_t)0);
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                        {
                                            gm_l24 = ((uint8_t)1);
                                            goto gm_lb8;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 761, 81);
                                    }
gm_lb8:;
                                    uint8_t t60 = gm_l24;
                                    gm_l21 = t60;
                                }
                                uint8_t t61 = gm_l21;
                                if (t61) {
                                    void * t62 = gm_l0;
                                    gm_tl874t2atnlh3 t63 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 56));
                                    gm_b16_8 t64;
                                    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_si5ddoul1aupc));
                                    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(45));
                                    gm_b0_1 t65 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t62, t63, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 24));
                                gm_l10 = t66;
                                gm_l11 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t67 = gm_l11;
                                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint8_t t69 = (t67 < t68);
                                        if (!t69) {
                                            goto gm_lb11;
                                        }
                                        {
                                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t72 = gm_l11;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l12), (((uint8_t *)t70) + (uintptr_t)t72 * 32), 32);
                                                    }
                                                    {
                                                        void * t73 = (void *)((uint8_t *)&F.l5);
                                                        void * t74 = GM_LD(void *, (((uint8_t *)&F.l9) + 40));
                                                        gm_tl874t2atnlh3 t75 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 56));
                                                        gm_t08olq97rscn3 t76 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l12));
                                                        gm_tnljbma3s3h16 t77;
                                                        GM_ST(uint32_t, (uint8_t *)&t77 + 60, 0);
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t77 + 0), t76);
                                                        GM_ST(void *, ((uint8_t *)&t77 + 32), t74);
                                                        GM_ST(void *, ((uint8_t *)&t77 + 40), ((void *)0));
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t77 + 48), t75);
                                                        gm_tnc9an6m64suj t78;
                                                        GM_ST(uint8_t, (uint8_t *)&t78 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t78 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t78 + 4, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
                                                        GM_ST(gm_tnljbma3s3h16, ((uint8_t *)&t78 + 8), t77);
                                                        gm_b0_1 t79 = gm_f_push_imcrlr1((void *)NULL, cx, NULL, t73, &t78);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 764, 17);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        uint64_t t80 = gm_l11;
                                        uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
                                        uint64_t t83 = r81;
                                        gm_l11 = t83;
                                    }
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                uint8_t t85 = (uint8_t)(t84 == ((uint8_t)1ULL));
                                if (!t85) {
                                    goto gm_lb16;
                                }
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)&F.l8) + 8), 64);
                                void * t86 = gm_l0;
                                gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 48));
                                gm_b16_8 t88;
                                GM_ST(void *, (uint8_t *)&t88, (void *)(gm_sh4j9m5v9u1gn));
                                GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(33));
                                gm_b0_1 t89 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t86, t87, t88);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 759, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 758, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t90 = gm_l7;
            uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
            uint64_t t93 = r91;
            gm_l7 = t93;
        }
    }
gm_lb1:;
    void * t94 = gm_l0;
    uint32_t t95 = gm_l1;
    gm_tl874t2atnlh3 t96 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t94, t95));
    gm_l14 = t96;
    {
        void * t97 = gm_l0;
        gm_th2lqbo77pvsc t98 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l3));
        gm_b16_8 t99 = gm_f_empty_slice_3jt8vgk();
        gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_tl874t2atnlh3 t101 = gm_l14;
        gm_tg8732ngbnf0p t102;
        GM_ST(uint32_t, (uint8_t *)&t102 + 76, 0);
        GM_ST(void *, ((uint8_t *)&t102 + 0), ((void *)0));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t102 + 8), t98);
        GM_ST(gm_b16_8, ((uint8_t *)&t102 + 32), t99);
        GM_ST(gm_b16_8, ((uint8_t *)&t102 + 48), t100);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t102 + 64), t101);
        void * t103 = gm_f_new_jpqes5m((void *)NULL, cx, NULL, &t102, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kr9l279gtl5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t104 = gm_l14;
        gm_tkb7965eurue0 t105;
        memset(&t105, 0, sizeof t105);
        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)34ULL));
        GM_ST(void *, ((uint8_t *)&t105 + 8), t103);
        gm_f_mk_expr_53qj7nd((void *)&F.l15, t97, &t105, GM_CONV(gm_cseahvg8v7p0vs, t104));
    }
    {
        gm_trqfvmjtt4sij t106;
        gm_f_list_18sm81j((void *)&t106, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t106;
    }
    {
        void * t107 = (void *)((uint8_t *)&F.l16);
        gm_b16_8 t108;
        GM_ST(void *, (uint8_t *)&t108, (void *)(gm_suuv0qpi4v4e4));
        GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(7));
        gm_tl874t2atnlh3 t109 = gm_l2;
        gm_t08olq97rscn3 t110;
        GM_ST(uint32_t, (uint8_t *)&t110 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t110 + 0), t108);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t110 + 16), t109);
        gm_th2lqbo77pvsc t111;
        memset(&t111, 0, sizeof t111);
        gm_tl874t2atnlh3 t112 = gm_l2;
        gm_tkacitepg5fk0 t113;
        GM_ST(uint32_t, (uint8_t *)&t113 + 68, 0);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t113 + 0), t110);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t113 + 32), t111);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t113 + 56), t112);
        gm_b0_1 t114 = gm_f_push_9cfi95o((void *)NULL, cx, NULL, t107, &t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t115 = gm_l0;
        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        void * t117 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l15)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tpe1hv3fekn05 t118;
        GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t116);
        GM_ST(void *, ((uint8_t *)&t118 + 16), t117);
        gm_tl874t2atnlh3 t119 = gm_l14;
        gm_tkb7965eurue0 t120;
        memset(&t120, 0, sizeof t120);
        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)36ULL));
        GM_ST(gm_tpe1hv3fekn05, ((uint8_t *)&t120 + 8), t118);
        gm_tjvju1g01nmsh t121;
        gm_f_mk_expr_53qj7nd((void *)&t121, t115, &t120, GM_CONV(gm_cseahvg8v7p0vs, t119));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t121);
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
__attribute__((aligned(4))) void gm_f_parse_while_revised_hqpdp79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_while_revised_hqpdp79 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    gm_tl874t2atnlh3 gm_l6; /* whole */
    GM_STACK_CHECK(&F, 2171u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tb74r8q5tp5pa gm_l13;
    gm_t9qkh0rsooc8d gm_l14;
    gm_toc4mrkn2e7o9 gm_l15;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t5 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t5;
            goto gm_lb1;
        }
gm_lb2:;
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_lo_fp82gt4(t6);
        gm_l3 = t7;
    }
gm_lb1:;
    {
        void * t8 = gm_l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        void * t10 = gm_l0;
        gm_f_parse_cond_revised_f06crea((void *)&gm_l13, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t11) {
    } else {
        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l13) + 8), 48);
    }
    void * t12 = gm_l0;
    gm_t9qkh0rsooc8d t13 = gm_f_reject_assign_after_cond_utj4j69((void *)NULL, cx, NULL, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t14) {
    } else {
        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t15 = gm_l0;
        gm_t1s75i08qtptd t16 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0((void *)&gm_l15, (void *)NULL, cx, NULL, t15, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_togpcjmf3fvtg *)gm_out), 0, sizeof (*(gm_togpcjmf3fvtg *)gm_out));
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l15) + 8), 40);
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
    uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
    if (t19) {
        gm_t1s75i08qtptd t20 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t08olq97rscn3 t21 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l4) + 16));
        gm_t79rbdv4rafe5 t22 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l5));
        gm_t43d6nbdfap6p t23;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t23 + 0), t20);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t23 + 40), t21);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t23 + 72), t22);
        gm_tlkcd2an9gatb t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)5ULL));
        GM_ST(gm_t43d6nbdfap6p, ((uint8_t *)&t24 + 8), t23);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    uint32_t t26 = gm_l3;
    gm_tl874t2atnlh3 t27 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t25, t26));
    gm_l6 = t27;
    {
        void * t28 = gm_l0;
        gm_t1s75i08qtptd t29;
        memset(&t29, 0, sizeof t29);
        gm_tchr52g0ema53 t30;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t30 + 0), t29);
        GM_ST(void *, ((uint8_t *)&t30 + 40), ((void *)0));
        gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 24));
        gm_tkb7965eurue0 t32;
        GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t32 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t32 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t32 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)47ULL));
        GM_ST(gm_tchr52g0ema53, ((uint8_t *)&t32 + 8), t30);
        gm_tl874t2atnlh3 t33 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t31)));
        gm_f_mk_expr_53qj7nd((void *)&F.l7, t28, &t32, GM_CONV(gm_cseahvg8v7p0vs, t33));
    }
    {
        gm_trqfvmjtt4sij t34;
        gm_f_list_taqq58r((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t34;
    }
    {
        void * t35 = (void *)((uint8_t *)&F.l8);
        gm_t08olq97rscn3 t36 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l4) + 16));
        gm_t79rbdv4rafe5 t37 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l5));
        gm_tcuumjkg5eni6 t38;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t38 + 0), t36);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t38 + 32), t37);
        gm_b0_1 t39 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t35, &t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t40 = gm_l0;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        void * t42 = gm_l0;
        gm_t79rbdv4rafe5 t43;
        gm_f_block_of_svjcjuv((void *)&t43, (void *)NULL, cx, NULL, t42, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l7)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttja7ii61nila t44;
        GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t44 + 8), t43);
        gm_t9t5bnrf784qu t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 52, 0);
        GM_ST(gm_ttja7ii61nila, ((uint8_t *)&t45), t44);
        ((uint8_t *)&t45)[48] = 1;
        gm_tl874t2atnlh3 t46 = gm_l6;
        gm_t99g4dkn8rrfb t47;
        GM_ST(uint32_t, (uint8_t *)&t47 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t41);
        GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t47 + 16), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47 + 72), t46);
        void * t48 = gm_f_new_ulodmu9((void *)NULL, cx, NULL, &t47, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kaipv6bq7ni)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t49 = gm_l6;
        gm_tkb7965eurue0 t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)41ULL));
        GM_ST(void *, ((uint8_t *)&t50 + 8), t48);
        gm_f_mk_expr_53qj7nd((void *)&F.l9, t40, &t50, GM_CONV(gm_cseahvg8v7p0vs, t49));
    }
    {
        void * t51 = gm_l0;
        void * t52 = gm_l0;
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tjvju1g01nmsh t54;
        gm_f_wrap_prefix_1ubklhi((void *)&t54, (void *)NULL, cx, NULL, t52, t53, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l9)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_block_of_svjcjuv((void *)&F.l10, (void *)NULL, cx, NULL, t51, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t55 = gm_l0;
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l4) + 16) + 16));
        gm_tkb7965eurue0 t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, ((uint8_t *)&t57 + 8), ((uint8_t)1));
        gm_tl874t2atnlh3 t58 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t56)));
        gm_f_mk_expr_53qj7nd((void *)&F.l11, t55, &t57, GM_CONV(gm_cseahvg8v7p0vs, t58));
    }
    {
        gm_trqfvmjtt4sij t59;
        gm_f_list_v5d1o9b((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t59;
    }
    {
        void * t60 = (void *)((uint8_t *)&F.l12);
        void * t61 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l11)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbt8l7se91k63 t62;
        memset(&t62, 0, sizeof t62);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t62 + 8), t61);
        gm_b0_1 t63 = gm_f_push_eb7kbhp((void *)NULL, cx, NULL, t60, &t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 80));
        gm_t08olq97rscn3 t66;
        GM_ST(uint32_t, (uint8_t *)&t66 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t64);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 16), t65);
        gm_t1s75i08qtptd t67 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t68 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l10));
        gm_t43d6nbdfap6p t69;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t69 + 0), t67);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t69 + 40), t66);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t69 + 72), t68);
        gm_tlkcd2an9gatb t70;
        GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)5ULL));
        GM_ST(gm_t43d6nbdfap6p, ((uint8_t *)&t70 + 8), t69);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out))[0] = 0;
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&(*(gm_togpcjmf3fvtg *)gm_out) + 8), t70);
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
__attribute__((aligned(4))) uint8_t gm_f_pattern_binds_ahead_o32bumc(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pattern_binds_ahead_o32bumc F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    uint64_t gm_l2; /* i */
    gm_t9qkh0rsooc8d gm_l3; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 206u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    void * t34 = gm_l0;
    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t34) + 72));
    gm_l2 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l2;
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t37) + 8) + 8));
            uint8_t t39 = (t36 < t38);
            if (!t39) {
                goto gm_lb1;
            }
            {
                void * t40 = gm_l0;
                void * t41 = GM_LD(void *, (((uint8_t *)t40) + 8));
                uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t40) + 8) + 8));
                uint64_t t43 = gm_l2;
                if ((uintptr_t)t43 >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)t43, t42, gm_srcjul7t27t93fh, 353, 15);
                {
                    {
                        uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t41) + (uintptr_t)t43 * 48) + 0));
                        uint8_t t45 = (uint8_t)(t44 == ((uint8_t)8ULL));
                        if (!t45) {
                            goto gm_lb5;
                        }
                        gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t41) + (uintptr_t)t43 * 48) + 8));
                        gm_l3 = t46;
                        {
                            {
                                {
                                    {
                                        uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t48 = (uint8_t)(t47 == ((uint8_t)62ULL));
                                        if (!t48) {
                                            goto gm_lb9;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t50 = (uint8_t)(t49 == ((uint8_t)64ULL));
                                        if (!t50) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                uint64_t t51 = gm_l1;
                                uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                                if (o53) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 355, 43);
                                uint64_t t54 = r52;
                                gm_l1 = t54;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    {
                                        uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t56 = (uint8_t)(t55 == ((uint8_t)63ULL));
                                        if (!t56) {
                                            goto gm_lb13;
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t58 = (uint8_t)(t57 == ((uint8_t)65ULL));
                                        if (!t58) {
                                            goto gm_lb14;
                                        }
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                uint64_t t59 = gm_l1;
                                uint8_t t60 = ((t59 == ((uint64_t)0ULL)));
                                if (t60) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                uint64_t t61 = gm_l1;
                                uint64_t r62; bool o63 = __builtin_sub_overflow(t61, ((uint64_t)1ULL), &r62);
                                if (o63) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 358, 21);
                                uint64_t t64 = r62;
                                gm_l1 = t64;
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                {
                                    {
                                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t66 = (uint8_t)(t65 == ((uint8_t)66ULL));
                                        if (!t66) {
                                            goto gm_lb17;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)67ULL));
                                        if (!t68) {
                                            goto gm_lb18;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb18:;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
gm_lb15:;
                            {
                                {
                                    {
                                        uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t70 = (uint8_t)(t69 == ((uint8_t)55ULL));
                                        if (!t70) {
                                            goto gm_lb21;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    {
                                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t72 = (uint8_t)(t71 == ((uint8_t)54ULL));
                                        if (!t72) {
                                            goto gm_lb22;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb22:;
                                    {
                                        uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t74 = (uint8_t)(t73 == ((uint8_t)56ULL));
                                        if (!t74) {
                                            goto gm_lb23;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb23:;
                                    goto gm_lb19;
                                }
gm_lb20:;
                                uint64_t t75 = gm_l1;
                                uint8_t t76 = ((t75 == ((uint64_t)0ULL)));
                                if (t76) {
                                    F.ret = ((uint8_t)1);
                                    goto gm_fret;
                                }
                                goto gm_lb6;
                            }
gm_lb19:;
                            {
                                {
                                    {
                                        uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)58ULL));
                                        if (!t78) {
                                            goto gm_lb26;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb26:;
                                    {
                                        uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t80 = (uint8_t)(t79 == ((uint8_t)57ULL));
                                        if (!t80) {
                                            goto gm_lb27;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb27:;
                                    {
                                        uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t82 = (uint8_t)(t81 == ((uint8_t)60ULL));
                                        if (!t82) {
                                            goto gm_lb28;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb28:;
                                    {
                                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)22ULL));
                                        if (!t84) {
                                            goto gm_lb29;
                                        }
                                        goto gm_lb25;
                                    }
gm_lb29:;
                                    goto gm_lb24;
                                }
gm_lb25:;
                                uint64_t t85 = gm_l1;
                                uint8_t t86 = ((t85 == ((uint64_t)0ULL)));
                                if (t86) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb6;
                            }
gm_lb24:;
                            {
                                goto gm_lb6;
                            }
gm_lb30:;
                            gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 354, 26);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t87 = GM_LD(uint8_t, ((((uint8_t *)t41) + (uintptr_t)t43 * 48) + 0));
                        uint8_t t88 = (uint8_t)(t87 == ((uint8_t)10ULL));
                        if (!t88) {
                            goto gm_lb31;
                        }
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
gm_lb31:;
                    {
                        goto gm_lb4;
                    }
gm_lb32:;
                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 353, 9);
                }
gm_lb4:;
                uint64_t t89 = gm_l2;
                uint64_t r90; bool o91 = __builtin_add_overflow(t89, ((uint64_t)1ULL), &r90);
                if (o91) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 368, 9);
                uint64_t t92 = r90;
                gm_l2 = t92;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) void gm_f_plain_names_j487325(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_plain_names_j487325 F;
    void * gm_l0; /* pat */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t08olq97rscn3 gm_l6; /* id */
    GM_STACK_CHECK(&F, 342u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l7;
    uint8_t gm_l8;
    {
        {
            void * t16 = gm_l0;
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)10ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((((uint8_t *)t16) + 8) + 8));
            gm_l1 = t19;
            {
                gm_trqfvmjtt4sij t20;
                gm_f_list_mho6jfm((void *)&t20, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t20;
            }
            gm_b16_8 t21 = gm_l1;
            gm_l3 = t21;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t22 = gm_l4;
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t24 = (t22 < t23);
                    if (!t24) {
                        goto gm_lb3;
                    }
                    {
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t27 = gm_l4;
                        {
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)t25) + (uintptr_t)t27 * 120), 120);
                                {
                                    {
                                        uint8_t t28 = (uint8_t)((((uint8_t *)&F.l5))[32] != 0);
                                        if (t28) {
                                            goto gm_lb9;
                                        }
                                        gm_l8 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l8 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 337, 12);
                                }
gm_lb8:;
                                uint8_t t29 = gm_l8;
                                if (t29) {
                                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                    goto gm_fdone;
                                }
                                {
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((((uint8_t *)&F.l5) + 40) + 8) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)2ULL));
                                        if (!t31) {
                                            goto gm_lb12;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l6), (((((uint8_t *)&F.l5) + 40) + 8) + 8), 32);
                                        }
                                        {
                                            void * t32 = (void *)((uint8_t *)&F.l2);
                                            gm_b0_1 t33 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t32, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l6)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t34 = GM_LD(uint8_t, (((((uint8_t *)&F.l5) + 40) + 8) + 0));
                                        uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                                        if (!t35) {
                                            goto gm_lb13;
                                        }
                                        void * t36 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t37;
                                        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sfdbfrv46lihd));
                                        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
                                        gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l5) + 40) + 48));
                                        gm_t08olq97rscn3 t39;
                                        GM_ST(uint32_t, (uint8_t *)&t39 + 28, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t37);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t39 + 16), t38);
                                        gm_b0_1 t40 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t36, &t39);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    {
                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 338, 9);
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 336, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t41 = gm_l4;
                    uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)1ULL), &r42);
                    uint64_t t44 = r42;
                    gm_l4 = t44;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t45);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            gm_l7 = GM_ZERO(gm_th2lqbo77pvsc);
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
        gm_l7 = GM_ZERO(gm_th2lqbo77pvsc);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l7), 24);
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
__attribute__((aligned(4))) void gm_f_recover_revised_from_cf0d58n(void * a0, uint64_t a1, uint8_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_recover_revised_from_cf0d58n F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* start */
    uint8_t gm_l2; /* comma */
    gm_tc0nbpdhofi37 gm_l3; /* open */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l7; /* k */
    void * gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    void * gm_l10; /* <tmp> */
    gm_t3fcbuehh3bs2 gm_l11; /* kind */
    uint64_t gm_l12; /* k */
    void * gm_l13; /* <tmp> */
    uint64_t gm_l14; /* k */
    void * gm_l15; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 1097u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    gm_tf5srh4mp4b3i gm_l18;
    gm_tf5srh4mp4b3i gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_tc0nbpdhofi37 t20;
    for (size_t i21 = 0; i21 < 3; i21++) GM_ST(uint64_t, (uint8_t *)&t20 + i21 * 8, ((uint64_t)0ULL));
    gm_l3 = t20;
    void * t22 = gm_l0;
    void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
    uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 8) + 8));
    uint64_t t25 = gm_l1;
    void * t26 = gm_l0;
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 72));
    uint64_t t28 = (t25 < t27 ? t25 : t27);
    void * t29 = gm_l0;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 72));
    uint64_t t31 = (uintptr_t)t28;
    uint64_t t32 = (uintptr_t)t30;
    if (t31 > t32 || t32 > (uintptr_t)t24) gm_trap_slice(t31, t32, t24, gm_srcjul7t27t93fh, 42, 14);
    uint64_t t33 = ((uintptr_t)t30) - (uintptr_t)t28;
    gm_b16_8 t34;
    GM_ST(void *, (uint8_t *)&t34, (void *)(((uint8_t *)t23 + (uintptr_t)t28 * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(t33));
    gm_l4 = t34;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t35 = gm_l5;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t37 = (t35 < t36);
            if (!t37) {
                goto gm_lb1;
            }
            {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t40 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t38) + (uintptr_t)t40 * 48), 48);
                        {
                            {
                                gm_tf5srh4mp4b3i t41 = gm_f_opener_kind_va0a5au(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&F.l6)));
                                gm_l16 = t41;
                                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                                gm_l7 = t43;
                                uint64_t t44 = gm_l7;
                                if ((uintptr_t)t44 >= (uintptr_t)(((uint64_t)3ULL))) gm_trap_index((uintptr_t)t44, ((uint64_t)3ULL), gm_srcjul7t27t93fh, 43, 40);
                                void * t45 = (void *)(((uint8_t *)&gm_l3) + (uintptr_t)t44 * 8);
                                gm_l8 = t45;
                                void * t46 = gm_l8;
                                void * t47 = gm_l8;
                                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)t47));
                                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                                if (o50) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 43, 40);
                                uint64_t t51 = r49;
                                GM_ST(uint64_t, ((uint8_t *)t46), t51);
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            {
                                gm_tf5srh4mp4b3i t52 = gm_f_closer_kind_hthnvd4(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&F.l6)));
                                gm_l17 = t52;
                                uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l17))[8] != 0);
                                if (!t53) {
                                    goto gm_lb9;
                                }
                                uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                                gm_l9 = t54;
                                uint64_t t55 = gm_l9;
                                if ((uintptr_t)t55 >= (uintptr_t)(((uint64_t)3ULL))) gm_trap_index((uintptr_t)t55, ((uint64_t)3ULL), gm_srcjul7t27t93fh, 44, 40);
                                void * t56 = (void *)(((uint8_t *)&gm_l3) + (uintptr_t)t55 * 8);
                                gm_l10 = t56;
                                void * t57 = gm_l10;
                                void * t58 = gm_l10;
                                uint64_t t59 = GM_LD(uint64_t, ((uint8_t *)t58));
                                uint64_t r60; bool o61 = __builtin_sub_overflow(t59, ((uint64_t)1ULL), &r60);
                                uint64_t t62 = o61 ? (0 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r60;
                                GM_ST(uint64_t, ((uint8_t *)t57), t62);
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 42, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t63 = gm_l5;
            uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
            uint64_t t66 = r64;
            gm_l5 = t66;
        }
    }
gm_lb1:;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb10;
            }
            {
                {
                    void * t67 = gm_l0;
                    gm_f_kind_k239kpg((void *)&gm_l11, t67);
                }
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t69 = (uint8_t)((t68 == ((uint8_t)10ULL)));
                    gm_t3fcbuehh3bs2 t70 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l11));
                    gm_t3fcbuehh3bs2 t71;
                    GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t71 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t71 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t71 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)10ULL));
                    if (t69) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                }
                {
                    {
                        gm_tf5srh4mp4b3i t72 = gm_f_opener_kind_va0a5au(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l11)));
                        gm_l18 = t72;
                        uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l18))[8] != 0);
                        if (!t73) {
                            goto gm_lb14;
                        }
                        uint64_t t74 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                        gm_l12 = t74;
                        uint64_t t75 = gm_l12;
                        if ((uintptr_t)t75 >= (uintptr_t)(((uint64_t)3ULL))) gm_trap_index((uintptr_t)t75, ((uint64_t)3ULL), gm_srcjul7t27t93fh, 50, 13);
                        void * t76 = (void *)(((uint8_t *)&gm_l3) + (uintptr_t)t75 * 8);
                        gm_l13 = t76;
                        void * t77 = gm_l13;
                        void * t78 = gm_l13;
                        uint64_t t79 = GM_LD(uint64_t, ((uint8_t *)t78));
                        uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
                        if (o81) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 50, 13);
                        uint64_t t82 = r80;
                        GM_ST(uint64_t, ((uint8_t *)t77), t82);
                        goto gm_lb13;
                    }
gm_lb14:;
                    {
                        {
                            gm_tf5srh4mp4b3i t83 = gm_f_closer_kind_hthnvd4(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l11)));
                            gm_l19 = t83;
                            uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l19))[8] != 0);
                            if (!t84) {
                                goto gm_lb16;
                            }
                            uint64_t t85 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                            gm_l14 = t85;
                            uint64_t t86 = gm_l14;
                            if ((uintptr_t)t86 >= (uintptr_t)(((uint64_t)3ULL))) gm_trap_index((uintptr_t)t86, ((uint64_t)3ULL), gm_srcjul7t27t93fh, 52, 16);
                            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + (uintptr_t)t86 * 8));
                            uint8_t t88 = ((t87 == ((uint64_t)0ULL)));
                            if (t88) {
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
                            uint64_t t89 = gm_l14;
                            if ((uintptr_t)t89 >= (uintptr_t)(((uint64_t)3ULL))) gm_trap_index((uintptr_t)t89, ((uint64_t)3ULL), gm_srcjul7t27t93fh, 53, 13);
                            void * t90 = (void *)(((uint8_t *)&gm_l3) + (uintptr_t)t89 * 8);
                            gm_l15 = t90;
                            void * t91 = gm_l15;
                            void * t92 = gm_l15;
                            uint64_t t93 = GM_LD(uint64_t, ((uint8_t *)t92));
                            uint64_t r94; bool o95 = __builtin_sub_overflow(t93, ((uint64_t)1ULL), &r94);
                            if (o95) gm_trap("integer overflow in `-`", gm_srcjul7t27t93fh, 53, 13);
                            uint64_t t96 = r94;
                            GM_ST(uint64_t, ((uint8_t *)t91), t96);
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            {
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + (uintptr_t)((uint64_t)0ULL) * 8));
                                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                                if (o100) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 54, 19);
                                uint64_t t101 = r99;
                                uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + (uintptr_t)((uint64_t)2ULL) * 8));
                                uint64_t r103; bool o104 = __builtin_add_overflow(t101, t102, &r103);
                                if (o104) gm_trap("integer overflow in `+`", gm_srcjul7t27t93fh, 54, 19);
                                uint64_t t105 = r103;
                                uint8_t t106 = ((t105 == ((uint64_t)0ULL)));
                                if (!t106) {
                                    goto gm_lb18;
                                }
                                {
                                    gm_t9qkh0rsooc8d t107;
                                    GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)58ULL));
                                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                    uint8_t t109 = (uint8_t)(t108 == ((uint8_t)8ULL));
                                    if (t109) {
                                        gm_t9qkh0rsooc8d t110 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l11) + 8));
                                        t109 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t110), ((uint8_t *)&t107));
                                    }
                                    uint8_t t111 = (uint8_t)(t109);
                                    gm_t3fcbuehh3bs2 t112 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l11));
                                    gm_t3fcbuehh3bs2 t113;
                                    GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                                    GM_ST(uint8_t, (uint8_t *)&t113 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t113 + 10, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t113 + 12, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t113 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t113 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)8ULL));
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t113 + 8), t107);
                                    if (t111) {
                                        gm_l20 = ((uint8_t)1);
                                    } else {
                                        uint8_t t114 = gm_l2;
                                        if (t114) {
                                            gm_t9qkh0rsooc8d t115;
                                            GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)57ULL));
                                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)8ULL));
                                            if (t117) {
                                                gm_t9qkh0rsooc8d t118 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l11) + 8));
                                                t117 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t118), ((uint8_t *)&t115));
                                            }
                                            uint8_t t119 = (uint8_t)(t117);
                                            gm_t3fcbuehh3bs2 t120 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l11));
                                            gm_t3fcbuehh3bs2 t121;
                                            GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t121 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t121 + 4, 0);
                                            GM_ST(uint8_t, (uint8_t *)&t121 + 9, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t121 + 10, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t121 + 12, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t121 + 16, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t121 + 24, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)8ULL));
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 8), t115);
                                            gm_l21 = t119;
                                        } else {
                                            gm_l21 = ((uint8_t)0);
                                        }
                                        uint8_t t122 = gm_l21;
                                        gm_l20 = t122;
                                    }
                                }
                                uint8_t t123 = gm_l20;
                                if (!t123) {
                                    goto gm_lb18;
                                }
                                {
                                    void * t124 = gm_l0;
                                    gm_tm4pc0emhrv1g t125;
                                    gm_f_bump_q2i40re((void *)&t125, t124);
                                }
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
gm_lb18:;
                        }
gm_lb17:;
                    }
gm_lb15:;
                }
gm_lb13:;
                {
                    void * t126 = gm_l0;
                    gm_tm4pc0emhrv1g t127;
                    gm_f_bump_q2i40re((void *)&t127, t126);
                }
            }
gm_lb12:;
        }
    }
gm_lb10:;
gm_fret:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) void gm_f_recover_revised_ijo1rj5(void * a0);
inline __attribute__((aligned(4))) void gm_f_recover_to_declaration_vusmie8(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_recover_to_declaration_vusmie8 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 150u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    gm_tm4pc0emhrv1g t8;
    gm_f_bump_q2i40re((void *)&t8, t7);
    {
        for (;;) {
            void * t9 = gm_l0;
            uint8_t t10 = gm_f_at_eof_ebcpkv0(t9);
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t12 = gm_l0;
                        uint8_t t13 = gm_f_in_first_column_9a683qs(t12);
                        if (!t13) {
                            goto gm_lb5;
                        }
                        void * t14 = gm_l0;
                        gm_t9qkh0rsooc8d t15;
                        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)67ULL));
                        uint8_t t16 = gm_f_at_54906rm(t14, t15);
                        uint8_t t17 = (uint8_t)!t16;
                        if (!t17) {
                            goto gm_lb5;
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb5:;
                }
gm_lb4:;
                void * t18 = gm_l0;
                gm_tm4pc0emhrv1g t19;
                gm_f_bump_q2i40re((void *)&t19, t18);
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_ambiguous_try_9uehp8h(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2) {
    struct gm_fr_report_ambiguous_try_9uehp8h F;
    void * gm_l0; /* p */
    uint32_t gm_l2; /* end */
    gm_b16_8 gm_l4; /* w */
    GM_STACK_CHECK(&F, 753u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    uint8_t t2 = (uint8_t)((((uint8_t *)&F.l1))[40] != 0);
    if (t2) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l1), 40);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
    gm_l4 = t3;
    {
        gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l3));
        gm_b16_8 t5 = gm_l4;
        gm_b16_8 t6 = gm_l4;
        gm_b16_8 t7 = gm_l4;
        gm_tfeab279c16rr t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t7);
        gm_b16_8 t9 = gm_f_format_97n5glo((void *)NULL, cx, NULL, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_t4gut2c9fj1kt t11;
        gm_f_error_s6hn871((void *)&t11, (void *)NULL, cx, NULL, t4, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t11;
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t13 = gm_l4;
        gm_tnpifv20irnph t14;
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t13);
        gm_b16_8 t15 = gm_f_format_rr0bp0v((void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        void * t17 = gm_l0;
        uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)t17));
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 16));
        uint32_t t20 = gm_l2;
        gm_t0vh9i8m50f41 t21;
        gm_f_parens_0pje0fd((void *)&t21, t18, t19, t20);
        F.l6 = t21;
        void * t22 = (void *)((uint8_t *)&F.l6);
        uint64_t t23 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t22 + (uintptr_t)((uint64_t)0ULL) * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
        gm_b0_1 t25 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t12, t16, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t27 = gm_l4;
        gm_tnpifv20irnph t28;
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
        gm_b16_8 t29 = gm_f_format_77urtpo((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
        void * t31 = gm_l0;
        uint32_t t32 = GM_LD(uint32_t, ((uint8_t *)t31));
        uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 4));
        uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 12));
        gm_t0vh9i8m50f41 t35;
        gm_f_parens_0pje0fd((void *)&t35, t32, t33, t34);
        F.l7 = t35;
        void * t36 = (void *)((uint8_t *)&F.l7);
        uint64_t t37 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t38;
        GM_ST(void *, (uint8_t *)&t38, (void *)(((uint8_t *)t36 + (uintptr_t)((uint64_t)0ULL) * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(t37));
        gm_b0_1 t39 = gm_f_add_fix_edits_em0b48a((void *)NULL, cx, NULL, t26, t30, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t40 = gm_l0;
        gm_b0_1 t41 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t40, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l5)));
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_block_like_8e0988t(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_block_like_8e0988t F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 376u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    gm_t3fcbuehh3bs2 gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    void * t7 = gm_l0;
    gm_f_kind_k239kpg((void *)&gm_l3, t7);
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)2ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 8));
            gm_l1 = t10;
            gm_t9qkh0rsooc8d t11 = gm_l1;
            void * t12 = gm_l0;
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 176));
            uint8_t t14 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t13) + 8)); i++) if (gm_eq2ceic3f8rp(((uint8_t *)GM_LD(void *, ((uint8_t *)&t13))) + i * 1, ((uint8_t *)&t11))) { t14 = 1; break; }
            uint8_t t15 = (uint8_t)(!t14);
            if (t15) {
                gm_t9qkh0rsooc8d t16 = gm_l1;
                gm_t9qkh0rsooc8d t17;
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)13ULL));
                gm_t9qkh0rsooc8d t18;
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)17ULL));
                gm_t9qkh0rsooc8d t19;
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)30ULL));
                gm_t9qkh0rsooc8d t20;
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t21;
                GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)31ULL));
                gm_t9qkh0rsooc8d t22;
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
                gm_t9rbkbpjtolar t23;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 0), t17);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 1), t18);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 2), t19);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 3), t20);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 4), t21);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 5), t22);
                uint8_t t24 = 0;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 0, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 1, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 2, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 3, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 4, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 5, ((uint8_t *)&t16))) t24 = 1;
                uint8_t t25 = (uint8_t)(t24);
                if (t25) {
                    gm_l5 = ((uint8_t)1);
                } else {
                    gm_t9qkh0rsooc8d t26 = gm_l1;
                    gm_t9qkh0rsooc8d t27;
                    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)4ULL));
                    gm_t9qkh0rsooc8d t28;
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)8ULL));
                    gm_t0am46iohlpol t29;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 0), t27);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 1), t28);
                    uint8_t t30 = 0;
                    if (gm_eq2ceic3f8rp(((uint8_t *)&t29) + 0, ((uint8_t *)&t26))) t30 = 1;
                    if (gm_eq2ceic3f8rp(((uint8_t *)&t29) + 1, ((uint8_t *)&t26))) t30 = 1;
                    uint8_t t31 = (uint8_t)(t30);
                    if (t31) {
                        void * t32 = gm_l0;
                        gm_t9qkh0rsooc8d t33;
                        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)66ULL));
                        uint8_t t34 = gm_f_nth_is_3fgqmcb(t32, ((uint64_t)1ULL), t33);
                        gm_l6 = t34;
                    } else {
                        gm_l6 = ((uint8_t)0);
                    }
                    uint8_t t35 = gm_l6;
                    gm_l5 = t35;
                }
                uint8_t t36 = gm_l5;
                gm_l4 = t36;
            } else {
                gm_l4 = ((uint8_t)0);
            }
            uint8_t t37 = gm_l4;
            gm_l2 = t37;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)8ULL));
            if (!t39) {
                goto gm_lb3;
            }
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)66ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
            if (!t43) {
                goto gm_lb4;
            }
            void * t44 = gm_l0;
            gm_t9qkh0rsooc8d t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)56ULL));
            uint8_t t46 = gm_f_nth_is_3fgqmcb(t44, ((uint64_t)1ULL), t45);
            if (t46) {
                void * t47 = gm_l0;
                gm_t3fcbuehh3bs2 t48;
                gm_f_nth_c0r2nvs((void *)&t48, t47, ((uint64_t)2ULL));
                gm_t9qkh0rsooc8d t49;
                GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t50;
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)30ULL));
                gm_t9qkh0rsooc8d t51;
                GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)31ULL));
                gm_t3fcbuehh3bs2 t52;
                GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t52 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t52 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t52 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t52 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t52 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t52 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 8), t49);
                gm_t3fcbuehh3bs2 t53;
                GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t53 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t53 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t53 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t53 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t53 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t53 + 8), t50);
                gm_t3fcbuehh3bs2 t54;
                GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t54 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t54 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t54 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 8), t51);
                gm_t41cj6gvba3r8 t55;
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 0), t52);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 32), t53);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 64), t54);
                uint8_t t56 = 0;
                if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 0, ((uint8_t *)&t48))) t56 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 32, ((uint8_t *)&t48))) t56 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 64, ((uint8_t *)&t48))) t56 = 1;
                uint8_t t57 = (uint8_t)(t56);
                gm_l7 = t57;
            } else {
                gm_l7 = ((uint8_t)0);
            }
            uint8_t t58 = gm_l7;
            gm_l2 = t58;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 109, 54);
    }
gm_lb1:;
    uint8_t t59 = gm_l2;
    F.ret = t59;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_stmt_expr_vt80l79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_stmt_expr_vt80l79 F;
    void * gm_l0; /* p */
    void * gm_l2; /* e */
    GM_STACK_CHECK(&F, 388u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)a1) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = GM_LD(void *, ((((uint8_t *)a1) + 8) + 8));
            gm_l2 = t8;
            void * t9 = gm_l2;
            memmove(gm_out, ((uint8_t *)t9), 96);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)a1) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)7ULL));
            if (!t11) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)a1) + 8) + 8), 40);
            }
            {
                void * t12 = gm_l0;
                gm_t79rbdv4rafe5 t13 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l3));
                gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
                gm_tkb7965eurue0 t15;
                GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 56, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 64, 0);
                GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)45ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t15 + 8), t13);
                gm_f_mk_expr_53qj7nd((void *)&(*(gm_tjvju1g01nmsh *)gm_out), t12, &t15, GM_CONV(gm_cseahvg8v7p0vs, t14));
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_ir0h3tc((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t18 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t17, &(*(gm_te4hbpnf5nka0 *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t19 = gm_l0;
        void * t20 = gm_l0;
        uint32_t t21 = gm_f_next_id_a7upaf4(t20);
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t23 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
        gm_t79rbdv4rafe5 t24;
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 8), t22);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t24 + 24), t23);
        gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
        gm_tkb7965eurue0 t26;
        GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)45ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t26 + 8), t24);
        gm_f_mk_expr_53qj7nd((void *)&(*(gm_tjvju1g01nmsh *)gm_out), t19, &t26, GM_CONV(gm_cseahvg8v7p0vs, t25));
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
inline __attribute__((aligned(4))) void gm_f_while_expr_9jutp78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_while_expr_9jutp78 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    GM_STACK_CHECK(&F, 878u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_togpcjmf3fvtg gm_l7;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t5 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t5;
            goto gm_lb1;
        }
gm_lb2:;
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_lo_fp82gt4(t6);
        gm_l3 = t7;
    }
gm_lb1:;
    {
        void * t8 = gm_l0;
        gm_t1s75i08qtptd t9 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_while_revised_hqpdp79((void *)&gm_l7, (void *)NULL, cx, NULL, t8, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_tghfakulimdv5 *)gm_out), 0, sizeof (*(gm_tghfakulimdv5 *)gm_out));
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l7) + 8), 120);
    }
    void * t11 = gm_l0;
    uint32_t t12 = gm_l3;
    gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t11, t12));
    gm_l5 = t13;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_ir0h3tc((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t14;
    }
    {
        void * t15 = (void *)((uint8_t *)&F.l6);
        void * t16 = gm_l0;
        uint32_t t17 = gm_f_next_id_a7upaf4(t16);
        gm_tl874t2atnlh3 t18 = gm_l5;
        gm_tlkcd2an9gatb t19 = GM_LD(gm_tlkcd2an9gatb, ((uint8_t *)&F.l4));
        gm_te4hbpnf5nka0 t20;
        GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t20 + 0), t17);
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t20 + 8), t19);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t20 + 128), t18);
        gm_b0_1 t21 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t15, &t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t22 = gm_l0;
        void * t23 = gm_l0;
        uint32_t t24 = gm_f_next_id_a7upaf4(t23);
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_tl874t2atnlh3 t26 = gm_l5;
        gm_t79rbdv4rafe5 t27;
        GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t27 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t27 + 8), t25);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t27 + 24), t26);
        gm_tl874t2atnlh3 t28 = gm_l5;
        gm_tkb7965eurue0 t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t29 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t29 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t29 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)45ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t29 + 8), t27);
        gm_tjvju1g01nmsh t30;
        gm_f_mk_expr_53qj7nd((void *)&t30, t22, &t29, GM_CONV(gm_cseahvg8v7p0vs, t28));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out))[0] = 0;
        GM_ST(gm_tjvju1g01nmsh, ((uint8_t *)&(*(gm_tghfakulimdv5 *)gm_out) + 8), t30);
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
inline __attribute__((aligned(4))) void * gm_f_with_type_params_dmc83ba(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_with_type_params_dmc83ba F;
    void * gm_l0; /* e */
    gm_b16_8 gm_l1; /* params */
    gm_b16_8 gm_l2; /* where_ */
    void * gm_l3; /* st */
    void * gm_l4; /* lit */
    void * gm_l5; /* u */
    void * gm_l6; /* lit */
    GM_STACK_CHECK(&F, 784u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    void * t12 = gm_l0;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)33ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l3 = t15;
            void * t16 = gm_l3;
            {
                {
                    uint8_t t17 = (uint8_t)((((uint8_t *)t16))[16] != 0);
                    if (t17) {
                        goto gm_lb4;
                    }
                    gm_l9 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l9 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 832, 16);
            }
gm_lb3:;
            uint8_t t18 = gm_l9;
            if (t18) {
                gm_l8 = ((uint8_t)1);
            } else {
                void * t19 = gm_l3;
                uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t19) + 24) + 8));
                uint8_t t21 = (t20 > ((uint64_t)0ULL));
                gm_l8 = t21;
            }
            uint8_t t22 = gm_l8;
            if (t22) {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t23 = gm_l3;
            gm_l4 = t23;
            {
                void * t24 = gm_l4;
                gm_b16_8 t25 = gm_l1;
                gm_th2lqbo77pvsc t26;
                GM_ST(uint8_t, (uint8_t *)&t26 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t26 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t26 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t26), t25);
                ((uint8_t *)&t26)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t24), t26);
            }
            void * t27 = gm_l4;
            gm_b16_8 t28 = gm_l2;
            GM_ST(gm_b16_8, (((uint8_t *)t27) + 24), t28);
            {
                void * t29 = gm_l0;
                uint32_t t30 = GM_LD(uint32_t, ((uint8_t *)t29));
                void * t31 = gm_l4;
                void * t32 = gm_l0;
                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + 80));
                gm_tkb7965eurue0 t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)33ULL));
                GM_ST(void *, ((uint8_t *)&t34 + 8), t31);
                gm_tjvju1g01nmsh t35;
                GM_ST(uint32_t, (uint8_t *)&t35 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t35 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&t35 + 0), t30);
                GM_ST(gm_tkb7965eurue0, ((uint8_t *)&t35 + 8), t34);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t35 + 80), t33);
                void * t36 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t36;
                goto gm_fret;
            }
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)34ULL));
            if (!t38) {
                goto gm_lb6;
            }
            void * t39 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l5 = t39;
            void * t40 = gm_l5;
            {
                {
                    uint8_t t41 = (uint8_t)(((((uint8_t *)t40) + 8))[16] != 0);
                    if (t41) {
                        goto gm_lb8;
                    }
                    gm_l11 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l11 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 839, 16);
            }
gm_lb7:;
            uint8_t t42 = gm_l11;
            if (t42) {
                gm_l10 = ((uint8_t)1);
            } else {
                void * t43 = gm_l5;
                uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t43) + 32) + 8));
                uint8_t t45 = (t44 > ((uint64_t)0ULL));
                gm_l10 = t45;
            }
            uint8_t t46 = gm_l10;
            if (t46) {
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t47 = gm_l5;
            gm_l6 = t47;
            {
                void * t48 = gm_l6;
                gm_b16_8 t49 = gm_l1;
                gm_th2lqbo77pvsc t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t50 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t50), t49);
                ((uint8_t *)&t50)[16] = 1;
                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t48) + 8), t50);
            }
            void * t51 = gm_l6;
            gm_b16_8 t52 = gm_l2;
            GM_ST(gm_b16_8, (((uint8_t *)t51) + 32), t52);
            {
                void * t53 = gm_l0;
                uint32_t t54 = GM_LD(uint32_t, ((uint8_t *)t53));
                void * t55 = gm_l6;
                void * t56 = gm_l0;
                gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 80));
                gm_tkb7965eurue0 t58;
                memset(&t58, 0, sizeof t58);
                GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)34ULL));
                GM_ST(void *, ((uint8_t *)&t58 + 8), t55);
                gm_tjvju1g01nmsh t59;
                GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t59 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&t59 + 0), t54);
                GM_ST(gm_tkb7965eurue0, ((uint8_t *)&t59 + 8), t58);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t59 + 80), t57);
                void * t60 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t60;
                goto gm_fret;
            }
        }
gm_lb6:;
        {
            F.ret = ((void *)0);
            goto gm_fret;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcjul7t27t93fh, 830, 5);
    }
gm_lb1:;
    void * t61 = gm_l7;
    F.ret = t61;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_wrap_prefix_1ubklhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_wrap_prefix_1ubklhi F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* prefix */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 649u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        memmove(gm_out, ((uint8_t *)a2), 96);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_ir0h3tc((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t4;
    }
    void * t5 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_b0_1 t8 = gm_f_extend_nkql463((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t9 = (void *)((uint8_t *)&F.l3);
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_next_id_a7upaf4(t10);
        void * t12 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_tjvju1g01nmsh *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 80));
        gm_tlkcd2an9gatb t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t14 + 8), t12);
        gm_te4hbpnf5nka0 t15;
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t11);
        GM_ST(gm_tlkcd2an9gatb, ((uint8_t *)&t15 + 8), t14);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t15 + 128), t13);
        gm_b0_1 t16 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t9, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)t17));
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t20, gm_srcjul7t27t93fh, 571, 44);
    uint32_t t21 = GM_LD(uint32_t, (((((uint8_t *)t19) + (uintptr_t)((uint64_t)0ULL) * 144) + 128) + 4));
    uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)a2) + 80) + 8));
    gm_tl874t2atnlh3 t23;
    GM_ST(uint32_t, ((uint8_t *)&t23 + 0), t18);
    GM_ST(uint32_t, ((uint8_t *)&t23 + 4), t21);
    GM_ST(uint32_t, ((uint8_t *)&t23 + 8), t22);
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l0;
        uint32_t t26 = gm_f_next_id_a7upaf4(t25);
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t28 = gm_l4;
        gm_t79rbdv4rafe5 t29;
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t29 + 0), t26);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 8), t27);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t29 + 24), t28);
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tkb7965eurue0 t31;
        GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t31 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t31 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)45ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t31 + 8), t29);
        gm_f_mk_expr_53qj7nd((void *)&(*(gm_tjvju1g01nmsh *)gm_out), t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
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
