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
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint16_t f0; } gm_tu0pangbbaeec;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint64_t f2; } gm_tuglhjjmj2g58;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t f6; uint8_t pe[6]; } gm_t0rfe1ou14h21;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; uint64_t f3; gm_t3mf58gv9kf3n f4; } gm_t4c7ipjj9s3fp;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tuglhjjmj2g58 v0; uint16_t v1; } f1; } gm_t5v8n6qrn4rh4;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; gm_b16_8 f3; } gm_tbfdi36rjh0el;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t p2[4]; gm_b16_8 f2; } gm_temv198mna2jp;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; } gm_tgbgti82mf879;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; uint64_t f3; } gm_thddbqb6snabm;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; gm_tf5srh4mp4b3i f3; uint64_t f4; } gm_tml3m6miq9l2k;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint32_t f0; uint32_t f1; gm_t88rcucg1b7uk f2; } gm_tov4mtrfp5e7v;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; } gm_tq3m5qgvkpje8;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_t88rcucg1b7uk a[2]; } gm_tqsk8dt6ib3qq;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tu0pangbbaeec) == 2 && _Alignof(gm_tu0pangbbaeec) == 2 && offsetof(gm_tu0pangbbaeec, f0) == 0, "layout of `(u16,)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_tuglhjjmj2g58) == 16 && _Alignof(gm_tuglhjjmj2g58) == 8 && offsetof(gm_tuglhjjmj2g58, f0) == 0 && offsetof(gm_tuglhjjmj2g58, f1) == 4 && offsetof(gm_tuglhjjmj2g58, f2) == 8, "layout of `(signed: bool, bits: u32, storage: u64)`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t0rfe1ou14h21) == 64 && _Alignof(gm_t0rfe1ou14h21) == 8 && offsetof(gm_t0rfe1ou14h21, f0) == 0 && offsetof(gm_t0rfe1ou14h21, f1) == 8 && offsetof(gm_t0rfe1ou14h21, f2) == 16 && offsetof(gm_t0rfe1ou14h21, f3) == 24 && offsetof(gm_t0rfe1ou14h21, f4) == 40 && offsetof(gm_t0rfe1ou14h21, f5) == 56 && offsetof(gm_t0rfe1ou14h21, f6) == 57, "layout of `Target`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
typedef struct { uint64_t f0; gm_th2lqbo77pvsc f1; } gm_t13urt52695sh;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4c7ipjj9s3fp) == 56 && _Alignof(gm_t4c7ipjj9s3fp) == 8 && offsetof(gm_t4c7ipjj9s3fp, f0) == 0 && offsetof(gm_t4c7ipjj9s3fp, f1) == 16 && offsetof(gm_t4c7ipjj9s3fp, f2) == 24 && offsetof(gm_t4c7ipjj9s3fp, f3) == 32 && offsetof(gm_t4c7ipjj9s3fp, f4) == 40, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { gm_t0rfe1ou14h21 f0; void * f1; } gm_t4grvdhp6dkf1;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
_Static_assert(sizeof(gm_t5v8n6qrn4rh4) == 24 && _Alignof(gm_t5v8n6qrn4rh4) == 8 && offsetof(gm_t5v8n6qrn4rh4, f0) == 0 && offsetof(gm_t5v8n6qrn4rh4, f1) == 8, "layout of `Repr`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_tgbgti82mf879 f0; uint8_t f1; uint8_t pe[7]; } gm_t8ldkt09h6492;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbfdi36rjh0el) == 40 && _Alignof(gm_tbfdi36rjh0el) == 8 && offsetof(gm_tbfdi36rjh0el, f0) == 0 && offsetof(gm_tbfdi36rjh0el, f1) == 8 && offsetof(gm_tbfdi36rjh0el, f2) == 16 && offsetof(gm_tbfdi36rjh0el, f3) == 24, "layout of `(u64, u64, u64, string)`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { gm_t4c7ipjj9s3fp f0; gm_trqfvmjtt4sij f1; uint8_t f2; uint8_t p3[7]; gm_trqfvmjtt4sij f3; gm_t4c7ipjj9s3fp f4; gm_t4c7ipjj9s3fp f5; } gm_tbpdf5ej15iof;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_temv198mna2jp) == 40 && _Alignof(gm_temv198mna2jp) == 8 && offsetof(gm_temv198mna2jp, f0) == 0 && offsetof(gm_temv198mna2jp, f1) == 16 && offsetof(gm_temv198mna2jp, f2) == 24, "layout of `(string, u32, string)`");
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(i: usize, x: string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_tgbgti82mf879) == 32 && _Alignof(gm_tgbgti82mf879) == 8 && offsetof(gm_tgbgti82mf879, f0) == 0 && offsetof(gm_tgbgti82mf879, f1) == 16 && offsetof(gm_tgbgti82mf879, f2) == 24, "layout of `PayloadUnion`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thddbqb6snabm) == 48 && _Alignof(gm_thddbqb6snabm) == 8 && offsetof(gm_thddbqb6snabm, f0) == 0 && offsetof(gm_thddbqb6snabm, f1) == 16 && offsetof(gm_thddbqb6snabm, f2) == 24 && offsetof(gm_thddbqb6snabm, f3) == 40, "layout of `(string, u64, string, u64)`");
typedef struct { gm_th2lqbo77pvsc f0; uint8_t f1; uint8_t pe[7]; } gm_ti5ramhglnvdt;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(i: usize, x: Ty)`");
_Static_assert(sizeof(gm_tml3m6miq9l2k) == 56 && _Alignof(gm_tml3m6miq9l2k) == 8 && offsetof(gm_tml3m6miq9l2k, f0) == 0 && offsetof(gm_tml3m6miq9l2k, f1) == 16 && offsetof(gm_tml3m6miq9l2k, f2) == 24 && offsetof(gm_tml3m6miq9l2k, f3) == 32 && offsetof(gm_tml3m6miq9l2k, f4) == 48, "layout of `Member`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tov4mtrfp5e7v) == 12 && _Alignof(gm_tov4mtrfp5e7v) == 4 && offsetof(gm_tov4mtrfp5e7v, f0) == 0 && offsetof(gm_tov4mtrfp5e7v, f1) == 4 && offsetof(gm_tov4mtrfp5e7v, f2) == 8, "layout of `BitField`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tq3m5qgvkpje8) == 40 && _Alignof(gm_tq3m5qgvkpje8) == 8 && offsetof(gm_tq3m5qgvkpje8, f0) == 0 && offsetof(gm_tq3m5qgvkpje8, f1) == 16 && offsetof(gm_tq3m5qgvkpje8, f2) == 24, "layout of `(string, usize, string)`");
_Static_assert(sizeof(gm_tqsk8dt6ib3qq) == 8 && _Alignof(gm_tqsk8dt6ib3qq) == 4 && offsetof(gm_tqsk8dt6ib3qq, a) == 0, "layout of `[2]Ty`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t4c7ipjj9s3fp f0; } gm_ttiitul0263ld;
typedef struct { uint64_t f0; gm_tml3m6miq9l2k f1; } gm_ttos9gukqrqer;
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
typedef struct { uint64_t f0; uint64_t f1; gm_tl572d7579hns f2; gm_b16_8 f3; } gm_tulpvg6gm4fqa;
_Static_assert(sizeof(gm_t13urt52695sh) == 32 && _Alignof(gm_t13urt52695sh) == 8 && offsetof(gm_t13urt52695sh, f0) == 0 && offsetof(gm_t13urt52695sh, f1) == 8, "layout of `(i: usize, x: ?string)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4grvdhp6dkf1) == 72 && _Alignof(gm_t4grvdhp6dkf1) == 8 && offsetof(gm_t4grvdhp6dkf1, f0) == 0 && offsetof(gm_t4grvdhp6dkf1, f1) == 64, "layout of `Layouts`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
_Static_assert(sizeof(gm_t8ldkt09h6492) == 40 && _Alignof(gm_t8ldkt09h6492) == 8 && offsetof(gm_t8ldkt09h6492, f0) == 0 && offsetof(gm_t8ldkt09h6492, f1) == 32, "layout of `?PayloadUnion`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(i: usize, x: FieldDef)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tbpdf5ej15iof) == 256 && _Alignof(gm_tbpdf5ej15iof) == 8 && offsetof(gm_tbpdf5ej15iof, f0) == 0 && offsetof(gm_tbpdf5ej15iof, f1) == 56 && offsetof(gm_tbpdf5ej15iof, f2) == 96 && offsetof(gm_tbpdf5ej15iof, f3) == 104 && offsetof(gm_tbpdf5ej15iof, f4) == 144 && offsetof(gm_tbpdf5ej15iof, f5) == 200, "layout of `Views`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbci5ospk5nnn f2; } gm_tckdobunaulee;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_ti5ramhglnvdt) == 32 && _Alignof(gm_ti5ramhglnvdt) == 8 && offsetof(gm_ti5ramhglnvdt, f0) == 0 && offsetof(gm_ti5ramhglnvdt, f1) == 24, "layout of `??string`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
typedef struct { void * f0; gm_t4grvdhp6dkf1 f1; gm_trqfvmjtt4sij f2; gm_t4c7ipjj9s3fp f3; gm_t4c7ipjj9s3fp f4; gm_ttiitul0263ld f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; gm_t4c7ipjj9s3fp f9; gm_trqfvmjtt4sij f10; gm_t4c7ipjj9s3fp f11; gm_trqfvmjtt4sij f12; gm_t4c7ipjj9s3fp f13; gm_t4c7ipjj9s3fp f14; gm_trqfvmjtt4sij f15; gm_t4c7ipjj9s3fp f16; uint8_t f17; uint8_t p18[7]; gm_t4c7ipjj9s3fp f18; gm_tbpdf5ej15iof f19; } gm_trg1s7erfs461;
_Static_assert(sizeof(gm_ttiitul0263ld) == 56 && _Alignof(gm_ttiitul0263ld) == 8 && offsetof(gm_ttiitul0263ld, f0) == 0, "layout of `Namer`");
_Static_assert(sizeof(gm_ttos9gukqrqer) == 64 && _Alignof(gm_ttos9gukqrqer) == 8 && offsetof(gm_ttos9gukqrqer, f0) == 0 && offsetof(gm_ttos9gukqrqer, f1) == 8, "layout of `(i: usize, x: Member)`");
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
_Static_assert(sizeof(gm_tulpvg6gm4fqa) == 56 && _Alignof(gm_tulpvg6gm4fqa) == 8 && offsetof(gm_tulpvg6gm4fqa, f0) == 0 && offsetof(gm_tulpvg6gm4fqa, f1) == 8 && offsetof(gm_tulpvg6gm4fqa, f2) == 16 && offsetof(gm_tulpvg6gm4fqa, f3) == 40, "layout of `BlobDef`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tckdobunaulee) == 72 && _Alignof(gm_tckdobunaulee) == 8 && offsetof(gm_tckdobunaulee, f0) == 0 && offsetof(gm_tckdobunaulee, f1) == 16 && offsetof(gm_tckdobunaulee, f2) == 24, "layout of `VariantDef`");
_Static_assert(sizeof(gm_trg1s7erfs461) == 1128 && _Alignof(gm_trg1s7erfs461) == 8 && offsetof(gm_trg1s7erfs461, f0) == 0 && offsetof(gm_trg1s7erfs461, f1) == 8 && offsetof(gm_trg1s7erfs461, f2) == 80 && offsetof(gm_trg1s7erfs461, f3) == 120 && offsetof(gm_trg1s7erfs461, f4) == 176 && offsetof(gm_trg1s7erfs461, f5) == 232 && offsetof(gm_trg1s7erfs461, f6) == 288 && offsetof(gm_trg1s7erfs461, f7) == 328 && offsetof(gm_trg1s7erfs461, f8) == 368 && offsetof(gm_trg1s7erfs461, f9) == 408 && offsetof(gm_trg1s7erfs461, f10) == 464 && offsetof(gm_trg1s7erfs461, f11) == 504 && offsetof(gm_trg1s7erfs461, f12) == 560 && offsetof(gm_trg1s7erfs461, f13) == 600 && offsetof(gm_trg1s7erfs461, f14) == 656 && offsetof(gm_trg1s7erfs461, f15) == 712 && offsetof(gm_trg1s7erfs461, f16) == 752 && offsetof(gm_trg1s7erfs461, f17) == 808 && offsetof(gm_trg1s7erfs461, f18) == 816 && offsetof(gm_trg1s7erfs461, f19) == 872, "layout of `CTypes`");
struct gm_fr_add_member_name_j3i0eje {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_adt_of_gej99vn {
    gm_frame h;
    void * ret;
};
struct gm_fr_align_of_k6eqqrn {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_align_uu2harl {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_assert_message_6bd9l6u {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_bit_width_u86m8ir {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_bits_layout_23rect9 {
    gm_frame h;
    gm_t57euh612ligr ret;
};
struct gm_fr_blob_before_9p1c704 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_blob_kind_kp13j9k {
    gm_frame h;
    gm_tl572d7579hns ret;
};
struct gm_fr_blob_name_sjpa1ub {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* lanes */
    gm_b16_8 ret;
};
struct gm_fr_blob_typedef_8ta3rbi {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* members */
    gm_b16_8 ret;
};
struct gm_fr_blob_typedefs_4nfn4l8 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_trqfvmjtt4sij l2; /* sorted */
    gm_tulpvg6gm4fqa l5; /* b */
    gm_b16_8 ret;
};
struct gm_fr_bool_ty_kotvo8t {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_by_ref_fi0o860 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_c_string_n7h27b3 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_content_name_83mn5uf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_cty_66ee0kf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_ctypes_j6au0st {
    gm_frame h;
    gm_t0rfe1ou14h21 l1; /* t */
    gm_trg1s7erfs461 ret;
};
struct gm_fr_define_typed_m3mqpm3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_desc_0cag2kq {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* f */
    gm_trqfvmjtt4sij l16; /* parts */
    gm_tpautr4br7h3l l32; /* sd */
    gm_trqfvmjtt4sij l34; /* parts */
    gm_t0mglksrkfa5e l38; /* fd */
    gm_trqfvmjtt4sij l41; /* parts */
    gm_t0mglksrkfa5e l45; /* fd */
    gm_trqfvmjtt4sij l51; /* parts */
    gm_tckdobunaulee l54; /* v */
    gm_trqfvmjtt4sij l57; /* fields */
    gm_b16_8 ret;
};
struct gm_fr_descriptors_fnnm3h1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_08mdrht {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_2g727l2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ab79bmt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hm6i8si {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jckt05t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_k21v01c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ose1ba9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ppl3r45 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qsq36pn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vu26gaj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_glhj3bs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_field_cty_nfj8rcv {
    gm_frame h;
    gm_ttu09lij36f8c ret;
};
struct gm_fr_fields_array_tikg33t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_qkjkb3g {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_for_body_nn16jt1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_19e6va7 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_19ftgop {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1cgbgnn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1dfo4pq {
    gm_frame h;
    gm_tftksr4op114e l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_1il5da4 {
    gm_frame h;
    gm_tq3m5qgvkpje8 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_38m1q8c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3buamil {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4v9fh5b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6a91mh8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8n626pi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9117rt8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a4r7k06 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aiomp5b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aqb9tiu {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_c19sabv {
    gm_frame h;
    gm_tbfdi36rjh0el l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_ch41dev {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_df9v4jq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dtmr1c2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ef193cn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ef6t3dr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_f6fn313 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g0ibdjv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gkjg5ld {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h6b2ofo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_io38sjt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_irg2n6e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jpvhgp3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ka5ced8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kl8i1sq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_km55tit {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ktg7ckd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lkeo172 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mfspujt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ms4f9aj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_n3gtmrf {
    gm_frame h;
    gm_temv198mna2jp l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_nbg44fl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o1q76rb {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_onn3qvb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p144a0o {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qc4s0m5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s44fp1q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s51nisc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s9gvae7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tbvfjdi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tc7tn98 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tjkla39 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_tra8sop {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_udu99n6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vgl5p2e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vsbf5l9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_p217beu {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_hash_map_1s9eugt {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_hash_map_cuh4fs9 {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_hash_map_m04clhi {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_hash_map_p3t5tj8 {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_hash_map_tl7apid {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_int_cty_s62af0i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_int_ty_7nma1b7 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_float_gthejtb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_integer_eo6jkc5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_never_in5ftma {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_signed_integer_ige9b74 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_17uennd {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_vector_fm7q9br {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_void_vs2outo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_keyed_h72lrop {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_ghvav22 {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_kind_rank_g1kdlst {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_layout_of_e6hfj1r {
    gm_frame h;
    gm_tbccvikg6b96e ret;
};
struct gm_fr_layouts_au8nfbt {
    gm_frame h;
    gm_t0rfe1ou14h21 l1; /* t */
    gm_t4grvdhp6dkf1 ret;
};
struct gm_fr_list_0c2v515 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_792g2go {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_cfvjofe {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nvrrj0t {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_make_cty_3kvgdd5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_make_mirror_rudvl6p {
    gm_frame h;
    gm_tpautr4br7h3l l7; /* def */
    gm_trqfvmjtt4sij l10; /* names */
    gm_trqfvmjtt4sij l11; /* field_names */
    gm_t0mglksrkfa5e l14; /* f */
    gm_t4c7ipjj9s3fp l15; /* taken */
    gm_trqfvmjtt4sij l23; /* members */
    gm_t0mglksrkfa5e l27; /* f */
    gm_trqfvmjtt4sij l34; /* attrs */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_make_typed_2bh0dpj {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* items */
    gm_trqfvmjtt4sij l7; /* named */
    gm_tpautr4br7h3l l22; /* def */
    gm_t0mglksrkfa5e l27; /* f */
    gm_trqfvmjtt4sij l31; /* payloads */
    gm_tckdobunaulee l34; /* v */
    gm_trqfvmjtt4sij l37; /* members */
    gm_trqfvmjtt4sij l38; /* named */
    gm_tml3m6miq9l2k l44; /* m */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_member_names_17el54k {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
    gm_b0_1 w0;
};
struct gm_fr_mirror_lcjegsf {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_mirror_text_cr5muc9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_new_namer_5q88o9g {
    gm_frame h;
    gm_ttiitul0263ld ret;
};
struct gm_fr_nullable_pointer_7qfmn6o {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_offsets_eh6vfle {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_param_cty_e8tvhrm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_payload_union_feshns2 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* members */
    gm_t8ldkt09h6492 ret;
};
struct gm_fr_plain_cty_q9lhlci {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_bits_glps5i7 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d0271rf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_m55rf90 {
    gm_frame h;
    gm_tml3m6miq9l2k l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_pmmlu39 {
    gm_frame h;
    gm_tulpvg6gm4fqa l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_q9fsb22 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2m6a5d4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_e5frfkp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ocvi9r0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_p9v2h8s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_repr_53quqki {
    gm_frame h;
    gm_t5v8n6qrn4rh4 ret;
};
struct gm_fr_reserve_d1qo8mf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_5qbi623 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_size_dmhtkib {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_size_of_k0fluj2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_sort_by_55adsi9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_skeree7 {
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
struct gm_fr_string_ty_kk94re3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_typed_stkcgvr {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unique_members_mrojmjf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ty_vgceilu {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_9mijhtc {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_vector_typedef_vpgf6u8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_write_1h8ac6i {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_2h6ucjl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_2hik1mg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_3f2sd55 {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_3mmgun5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_712qp7n {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_cscq5c8 {
    gm_frame h;
    gm_thddbqb6snabm l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_f1h65c6 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_fle5ipv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_pecnce5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_r7au1ks {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_trmu0m5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_uf08lpv {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_member_name_j3i0eje(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_adt_of_gej99vn(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_assert_message_6bd9l6u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_u86m8ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_bits_layout_23rect9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_blob_before_9p1c704(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_blob_kind_kp13j9k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_blob_name_sjpa1ub(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_blob_typedef_8ta3rbi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, const void * a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_blob_typedefs_4nfn4l8(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_c_string_n7h27b3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_content_name_83mn5uf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_ctypes_j6au0st(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_define_typed_m3mqpm3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, uint64_t a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_desc_0cag2kq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_descriptors_fnnm3h1(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_08mdrht(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2g727l2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ab79bmt(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hm6i8si(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jckt05t(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_k21v01c(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ose1ba9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ppl3r45(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qsq36pn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vu26gaj(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_glhj3bs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_field_cty_nfj8rcv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fields_array_tikg33t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_722uua4(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_qkjkb3g(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_13o7g7i(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_15426cv(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_19e6va7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_19ftgop(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1cgbgnn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1dfo4pq(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1il5da4(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_38m1q8c(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3buamil(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_3n8di5m(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_4ggj4mf(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4v9fh5b(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6a91mh8(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6ti8an5(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4r7k06(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aiomp5b(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aqb9tiu(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_bqgl4hq(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c19sabv(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_c97t5s6(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ch41dev(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_cp3hiv2(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_df9v4jq(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dtmr1c2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef193cn(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef6t3dr(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6fn313(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h6b2ofo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_he6jnp0(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_io38sjt(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_irg2n6e(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jpvhgp3(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jqrpfot(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ka5ced8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kl8i1sq(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_km55tit(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktg7ckd(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lkeo172(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mfspujt(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mkltt0a(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ms4f9aj(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n3gtmrf(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nbg44fl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o1q76rb(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_onn3qvb(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qc4s0m5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s44fp1q(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s51nisc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s9gvae7(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_tbupn9l(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tbvfjdi(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tc7tn98(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tjkla39(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_to7a34u(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tra8sop(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_udu99n6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vgl5p2e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vsbf5l9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_get_9k2rdij(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_get_e3joqcc(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_get_gnmase9(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_p217beu(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_hash_map_1s9eugt(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_m04clhi(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_p3t5tj8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_tl7apid(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_int_cty_s62af0i(uint8_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ty_7nma1b7(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_introsort_r6p6ckl(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_introsort_shnrbt7(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_gthejtb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_eo6jkc5(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_ige9b74(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_17uennd(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_vector_fm7q9br(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_void_vs2outo(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_keys_qc5bjlr_spfva92(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t53at80pfdus3 gm_f_kind_ghvav22_c(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_kind_rank_g1kdlst(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_kind_rank_g1kdlst_c(gm_tl572d7579hns a0);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layouts_au8nfbt(void *gm_out, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_list_0c2v515(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_792g2go(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_cfvjofe(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nvrrj0t(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_cty_3kvgdd5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_make_mirror_rudvl6p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_make_typed_2bh0dpj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_may_hold_pointers_iuorcah(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_member_name_mj2bvs3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_member_names_17el54k(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_mirror_lcjegsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_mirror_text_cr5muc9(void * a0);
inline __attribute__((aligned(4))) void gm_f_new_namer_5q88o9g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint8_t gm_f_nullable_pointer_7qfmn6o(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_cty_e8tvhrm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_payload_union_feshns2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_cty_q9lhlci(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_pointer_words_ljph5no(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_ptr_bits_glps5i7(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d0271rf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m55rf90(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pmmlu39(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_q9fsb22(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_5c6qgui(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_7shfu9u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_dm7u1sg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_po09vud(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2m6a5d4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_e5frfkp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ocvi9r0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p9v2h8s(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_repr_53quqki(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_sort_by_55adsi9(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_kk94re3(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_typed_stkcgvr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_fba8sj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unique_members_mrojmjf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_with_mffff7e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_vector_typedef_vpgf6u8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_views_bc1b3r4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_0mj6rce(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1h8ac6i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2h6ucjl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2hik1mg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3f2sd55(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3mmgun5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_712qp7n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_9bp3v08(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_av01663(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cscq5c8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e6bqrb9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_f1h65c6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_f98j2rj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fle5ipv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_glpclq4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_hqo1u7h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_pecnce5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_r7au1ks(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_trmu0m5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_uf08lpv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b);
extern void *const gm_hlbghss76p66[];
extern uint8_t gm_kr85ffi32os[24] __attribute__((aligned(8)));
extern const uint8_t gm_s04qus0luoga5[5];
extern const uint8_t gm_s0f7epcithn0r[18];
extern const uint8_t gm_s0u0p8jkqpsv1[8];
extern const uint8_t gm_s15i3qlq36ep1[16];
extern const uint8_t gm_s1a1r1qe3ssot[9];
extern const uint8_t gm_s2ph9f020upd2[7];
extern const uint8_t gm_s3erfe82rop7u[5];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s3pj34lce6rqp[10];
extern const uint8_t gm_s44ek1gecbajs[7];
extern const uint8_t gm_s48hq6ubqo1rd[10];
extern const uint8_t gm_s4be485tkfn41[15];
extern const uint8_t gm_s4cess8gum6i7[6];
extern const uint8_t gm_s58f7dj21gtf9[18];
extern const uint8_t gm_s592b618tctb1[15];
extern const uint8_t gm_s5bvhb1j14g3q[9];
extern const uint8_t gm_s5hiiva1kjs0f[27];
extern const uint8_t gm_s5llvatkc5h5i[14];
extern const uint8_t gm_s5qpqp0tch0l9[7];
extern const uint8_t gm_s6g2mpli2mu72[11];
extern const uint8_t gm_s6kvnpuo6o71f[26];
extern const uint8_t gm_s6r94a2k1goos[9];
extern const uint8_t gm_s6uo8vuok1rk4[10];
extern const uint8_t gm_s76d71nockpip[17];
extern const uint8_t gm_s7jvhfqq2rri8[30];
extern const uint8_t gm_s7qhcf46f682d[21];
extern const uint8_t gm_s81dvppjuktle[9];
extern const uint8_t gm_s82anase9fhnd[8];
extern const uint8_t gm_s866ofni9sb8u[7];
extern const uint8_t gm_s8ivf1umlv72j[42];
extern const uint8_t gm_s8jc0a1p1kvtf[73];
extern const uint8_t gm_s8lvo4deu27ek[16];
extern const uint8_t gm_s8oho6fnunkdm[14];
extern const uint8_t gm_s8p1h96ji9kh0[6];
extern const uint8_t gm_s9grtrvtmi962[8];
extern const uint8_t gm_s9ob1jv3b8md9[10];
extern const uint8_t gm_s9vtro0rvol4u[17];
extern const uint8_t gm_sa23gppmgki7j[11];
extern const uint8_t gm_sa9ktdbn49iui[16];
extern const uint8_t gm_sajo3kdi51jpa[10];
extern const uint8_t gm_sb2k9e71jsraf[7];
extern const uint8_t gm_sbec11r2rv4ti[23];
extern const uint8_t gm_sbeoq5iu4cto8[11];
extern const uint8_t gm_sc0vbtqan26pc[18];
extern const uint8_t gm_sc3pq8972q5i0[15];
extern const uint8_t gm_sc49g68j2cekh[7];
extern const uint8_t gm_scduvjunh0oei[9];
extern const uint8_t gm_scj0sm2kpivk4[9];
extern const uint8_t gm_scl69k9ct9m19[16];
extern const uint8_t gm_scttf7jtr4fn9[6];
extern const uint8_t gm_sdam23bqvafqn[18];
extern const uint8_t gm_sdq31tldc1ff5[20];
extern const uint8_t gm_sdubr1na84odv[12];
extern const uint8_t gm_se71q7absh67v[12];
extern const uint8_t gm_sern92gk4dtsm[13];
extern const uint8_t gm_sf1p9u1vovjso[5];
extern const uint8_t gm_sf37jkpot59cu[54];
extern const uint8_t gm_sf3uq7o37v8ks[13];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg5uvbf14q54s[21];
extern const uint8_t gm_sg6dqv3rmh13r[59];
extern const uint8_t gm_sgjmsnv8ccaed[49];
extern const uint8_t gm_shn8mjp9kc2n2[9];
extern const uint8_t gm_shq9t6lutffbf[4];
extern const uint8_t gm_shqvr1vn78f0b[54];
extern const uint8_t gm_shrq42dntcbrd[19];
extern const uint8_t gm_siblunnp4nahm[10];
extern const uint8_t gm_simqpapdqf8iv[40];
extern const uint8_t gm_sir2n5292lks8[8];
extern const uint8_t gm_ska87i9f7924f[8];
extern const uint8_t gm_skagf3vj30re5[17];
extern const uint8_t gm_skr00pujn28ln[29];
extern const uint8_t gm_sktjfeu2a0ava[15];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_slad86501rp5c[19];
extern const uint8_t gm_slntkh69kcfmm[8];
extern const uint8_t gm_sm6ioruobq064[6];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_smiavg3q7ucd9[8];
extern const uint8_t gm_smn3oh253jlna[10];
extern const uint8_t gm_snokcvhtidt97[6];
extern const uint8_t gm_so31m6feg820p[4];
extern const uint8_t gm_so3qrsvnd4euf[12];
extern const uint8_t gm_so4g53vn8c2d4[8];
extern const uint8_t gm_so4p5vea9o316[10];
extern const uint8_t gm_sp24uj950qpkl[16];
extern const uint8_t gm_sp2du31gjaojf[8];
extern const uint8_t gm_spgnoteg4vcil[11];
extern const uint8_t gm_spi406027g4jo[19];
extern const uint8_t gm_sqtc9fffut4s2[13];
extern const uint8_t gm_sr2oeunjjbqtf[14];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_src4o48ksu43djd[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srckfibkpt681aa[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sre51cnt7pim3[35];
extern const uint8_t gm_srge6muj16eos[31];
extern const uint8_t gm_sropo1941pvlt[16];
extern const uint8_t gm_srv5rbhjb8ns5[15];
extern const uint8_t gm_st53sho4849cg[18];
extern const uint8_t gm_st9g0aublffth[18];
extern const uint8_t gm_std3g89n1j9ln[8];
extern const uint8_t gm_stj45lnsahel3[30];
extern const uint8_t gm_stuj0mv5nl55t[4];
extern const uint8_t gm_suggn3kp9dfmg[9];
extern const uint8_t gm_suuq26jjqhul4[7];
extern const uint8_t gm_suvf0cqih9u7i[17];
extern const gm_tmpl gm_tpl00cra9g0k45s;
extern const gm_tmpl gm_tpl1t0vlt7tq67r;
extern const gm_tmpl gm_tpl2u97uspakqd9;
extern const gm_tmpl gm_tpl313mu5t4735i;
extern const gm_tmpl gm_tpl3bnq2anocte9;
extern const gm_tmpl gm_tpl4g1h0tr3apfi;
extern const gm_tmpl gm_tpl52cv2e94esne;
extern const gm_tmpl gm_tpl6gp425a13qgr;
extern const gm_tmpl gm_tpl6lldue1mm65c;
extern const gm_tmpl gm_tpl6salfcvi63n2;
extern const gm_tmpl gm_tpl75d11no80fsi;
extern const gm_tmpl gm_tpl91b7sjgnmine;
extern const gm_tmpl gm_tpla0dc0a9b9i8b;
extern const gm_tmpl gm_tpla74als5inv2i;
extern const gm_tmpl gm_tplaa2bqbq660if;
extern const gm_tmpl gm_tplabinq26b6unj;
extern const gm_tmpl gm_tplad88kt6677ij;
extern const gm_tmpl gm_tplar04pgor24ut;
extern const gm_tmpl gm_tplba0kefu5gu2c;
extern const gm_tmpl gm_tplbckos3fl05qe;
extern const gm_tmpl gm_tplbeuo81m3df3c;
extern const gm_tmpl gm_tplc70rik6173ge;
extern const gm_tmpl gm_tplc9nrcb798jhl;
extern const gm_tmpl gm_tplcb5rgmp3lpr2;
extern const gm_tmpl gm_tpldofkl5m8hqug;
extern const gm_tmpl gm_tpldpi521pvp06p;
extern const gm_tmpl gm_tpldrlq7uo0cbrm;
extern const gm_tmpl gm_tpldueenbh2sgd4;
extern const gm_tmpl gm_tplec2d6tt24j0q;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplennc1kv0529b;
extern const gm_tmpl gm_tplf3en286s8fa5;
extern const gm_tmpl gm_tplfqr816g9de0k;
extern const gm_tmpl gm_tplgfhhtcka09o4;
extern const gm_tmpl gm_tplgm9vv1vtdqi9;
extern const gm_tmpl gm_tplgnobkmf75b9i;
extern const gm_tmpl gm_tplgq3upqu7s79r;
extern const gm_tmpl gm_tplivckk5jvcluc;
extern const gm_tmpl gm_tplj2nt5hsf4u73;
extern const gm_tmpl gm_tpljg9idve5dgca;
extern const gm_tmpl gm_tpljgv7fkm5ld25;
extern const gm_tmpl gm_tplkfag0fic60vv;
extern const gm_tmpl gm_tplls1lesito750;
extern const gm_tmpl gm_tplmnlel5aohei6;
extern const gm_tmpl gm_tpln2j7s58m8uan;
extern const gm_tmpl gm_tplnbsaptme3355;
extern const gm_tmpl gm_tplnodn319tb55r;
extern const gm_tmpl gm_tplodl7i2apj0bs;
extern const gm_tmpl gm_tplorj2ck0ovl7t;
extern const gm_tmpl gm_tplrof4shrhlnf8;
extern const gm_tmpl gm_tplsa4s74k8e6ci;
extern const gm_tmpl gm_tplsdvt6aocmtuo;
extern const gm_tmpl gm_tplt5ks894658kl;
extern const gm_tmpl gm_tpltc1l980uvcep;
extern const gm_tmpl gm_tpltd7vnsp01mvt;
extern const gm_tmpl gm_tpltfirffnkp263;
extern const gm_tmpl gm_tpludt9aee4n14r;
extern const gm_tmpl gm_tpluuts50bm11md;
extern const gm_tmpl gm_tplv516qd7l6o3q;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_member_name_j3i0eje(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_member_name_j3i0eje F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 816);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t3, t4, ((uint8_t)1));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_k6eqqrn F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_uu2harl F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_align_of_k6eqqrn((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_u86m8ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bit_width_u86m8ir F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint32_t t5 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_bits_layout_23rect9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bits_layout_23rect9 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_bits_layout_u6kkccp((void *)&(*(gm_t57euh612ligr *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_kotvo8t F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_content_name_83mn5uf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_content_name_83mn5uf F;
    gm_b16_8 gm_l0; /* prefix */
    gm_b16_8 gm_l1; /* content */
    GM_STACK_CHECK(&F, 176u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_hash_text_4aekv10((void *)NULL, cx, NULL, t3, ((uint64_t)12ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 16), t4);
    gm_b16_8 t6 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_descriptors_fnnm3h1(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_descriptors_fnnm3h1 F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)t2) + 288));
    void * t4 = gm_l0;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 328));
    void * t6 = gm_l0;
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 368));
    gm_tfeab279c16rr t8;
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t7);
    gm_b16_8 t9 = gm_f_format_o1q76rb((void *)NULL, cx, NULL, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_08mdrht(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_08mdrht F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2g727l2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2g727l2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ab79bmt(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ab79bmt F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hm6i8si(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hm6i8si F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jckt05t(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jckt05t F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_k21v01c(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_k21v01c F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ppl3r45(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ppl3r45 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qsq36pn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qsq36pn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vu26gaj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vu26gaj F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_glhj3bs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_glhj3bs F;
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
        gm_b0_1 t15 = gm_f_regrow_2m6a5d4((void *)NULL, cx, NULL, t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t17 + (uintptr_t)t18 * 56)));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
        gm_b16_8 t26 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t25)), GM_LD(void *, ((uint8_t *)&t26)), GM_LD(uintptr_t, ((uint8_t *)&t25) + 8) * 56);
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
    GM_ST(void *, (uint8_t *)&t36, (void *)(((uint8_t *)t29 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_qkjkb3g(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_qkjkb3g F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_nn16jt1 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* k */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_member_names_17el54k *)((&F.h)->up))->l1);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 456, 5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_19e6va7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_19e6va7 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp2du31gjaojf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_15426cv((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplc9nrcb798jhl), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_19ftgop(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_19ftgop F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s48hq6ubqo1rd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpljg9idve5dgca), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1cgbgnn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1cgbgnn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s592b618tctb1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6lldue1mm65c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1dfo4pq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1dfo4pq F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9ob1jv3b8md9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_mkltt0a((void *)NULL, cx, NULL, &(*(gm_tftksr4op114e *)((uint8_t *)a0)), ((void *)&gm_tplv516qd7l6o3q), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1il5da4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1il5da4 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srv5rbhjb8ns5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_tbupn9l((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tpl2u97uspakqd9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_38m1q8c(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_38m1q8c F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skagf3vj30re5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_3n8di5m((void *)NULL, cx, NULL, t2, ((void *)&gm_tpltfirffnkp263), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3buamil(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3buamil F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sir2n5292lks8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl75d11no80fsi), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4v9fh5b(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_4v9fh5b F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scl69k9ct9m19));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt5ks894658kl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6a91mh8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6a91mh8 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5qpqp0tch0l9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_bqgl4hq((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpl6gp425a13qgr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9117rt8(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_9117rt8 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9vtro0rvol4u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplivckk5jvcluc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a4r7k06(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_a4r7k06 F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shqvr1vn78f0b));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(53));
    gm_b16_8 t3 = gm_f_format_cp3hiv2((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tpl91b7sjgnmine), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aiomp5b(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_aiomp5b F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf3uq7o37v8ks));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplba0kefu5gu2c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aqb9tiu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_aqb9tiu F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srv5rbhjb8ns5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_he6jnp0((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl2u97uspakqd9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c19sabv(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c19sabv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8jc0a1p1kvtf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_4ggj4mf((void *)NULL, cx, NULL, &(*(gm_tbfdi36rjh0el *)((uint8_t *)a0)), ((void *)&gm_tpl1t0vlt7tq67r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ch41dev(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ch41dev F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sajo3kdi51jpa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4g1h0tr3apfi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_df9v4jq(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_df9v4jq F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbeoq5iu4cto8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_c97t5s6((void *)NULL, cx, NULL, t2, ((void *)&gm_tplj2nt5hsf4u73), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dtmr1c2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dtmr1c2 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s81dvppjuktle));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_bqgl4hq((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tpl6salfcvi63n2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef193cn(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_ef193cn F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdubr1na84odv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsa4s74k8e6ci), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ef6t3dr(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_ef6t3dr F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so4p5vea9o316));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgq3upqu7s79r), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6fn313(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_f6fn313 F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3pj34lce6rqp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbckos3fl05qe), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g0ibdjv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldrlq7uo0cbrm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gkjg5ld(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gkjg5ld F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3erfe82rop7u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplodl7i2apj0bs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h6b2ofo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h6b2ofo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stuj0mv5nl55t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf3en286s8fa5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_io38sjt(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_io38sjt F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdq31tldc1ff5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldpi521pvp06p), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_irg2n6e(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_irg2n6e F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8oho6fnunkdm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3bnq2anocte9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jpvhgp3(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_jpvhgp3 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sa23gppmgki7j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplar04pgor24ut), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ka5ced8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ka5ced8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp24uj950qpkl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplkfag0fic60vv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kl8i1sq(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_kl8i1sq F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s15i3qlq36ep1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla74als5inv2i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_km55tit(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_km55tit F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scduvjunh0oei));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl313mu5t4735i), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktg7ckd(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_ktg7ckd F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4be485tkfn41));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluuts50bm11md), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lkeo172(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_lkeo172 F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc3pq8972q5i0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_c97t5s6((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcb5rgmp3lpr2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mfspujt(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_mfspujt F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se71q7absh67v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgm9vv1vtdqi9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ms4f9aj(void *env, gm_node *cx, gm_node *inst, gm_tu0pangbbaeec a0) {
    struct gm_fr_format_ms4f9aj F;
    gm_tu0pangbbaeec gm_l0; /* args */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tu0pangbbaeec t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sajo3kdi51jpa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_6ti8an5((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4g1h0tr3apfi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n3gtmrf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_n3gtmrf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srv5rbhjb8ns5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_13o7g7i((void *)NULL, cx, NULL, &(*(gm_temv198mna2jp *)((uint8_t *)a0)), ((void *)&gm_tpl2u97uspakqd9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nbg44fl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nbg44fl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6uo8vuok1rk4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl52cv2e94esne), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o1q76rb(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_o1q76rb F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_jqrpfot((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_onn3qvb(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_onn3qvb F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8lvo4deu27ek));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_b16_8 t4 = gm_f_format_c97t5s6((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrof4shrhlnf8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p144a0o(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p144a0o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg5uvbf14q54s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplls1lesito750), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qc4s0m5(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_qc4s0m5 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stj45lnsahel3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplorj2ck0ovl7t), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s44fp1q(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s44fp1q F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5bvhb1j14g3q));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmnlel5aohei6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s51nisc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s51nisc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr2oeunjjbqtf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplad88kt6677ij), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s9gvae7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_s9gvae7 F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg6dqv3rmh13r));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(58));
    gm_b16_8 t3 = gm_f_format_cp3hiv2((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tplaa2bqbq660if), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tbvfjdi(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_tbvfjdi F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5llvatkc5h5i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsdvt6aocmtuo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tc7tn98(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_tc7tn98 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so31m6feg820p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldofkl5m8hqug), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tjkla39(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tjkla39 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skr00pujn28ln));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpltd7vnsp01mvt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_tra8sop(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_tra8sop F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spgnoteg4vcil));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplgnobkmf75b9i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_udu99n6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_udu99n6 F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sern92gk4dtsm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(12));
    gm_b16_8 t3 = gm_f_format_to7a34u((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tplabinq26b6unj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vgl5p2e(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vgl5p2e F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sktjfeu2a0ava));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla0dc0a9b9i8b), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vsbf5l9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vsbf5l9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smn3oh253jlna));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnodn319tb55r), t3);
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_p217beu(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_p217beu F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_722uua4(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tqs5p4n2tq19v t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 141, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 32) + 24));
    gm_tqs5p4n2tq19v t13;
    GM_ST(uint8_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[1] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_1s9eugt(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_1s9eugt F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_08mdrht();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 35, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_cuh4fs9(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_cuh4fs9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_k21v01c();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 35, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_m04clhi(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_m04clhi F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_jckt05t();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 35, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_p3t5tj8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_p3t5tj8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vu26gaj();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 35, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_tl7apid(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_tl7apid F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qsq36pn();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 35, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ty_7nma1b7(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
    struct gm_fr_int_ty_7nma1b7 F;
    void * gm_l0; /* ty */
    uint8_t gm_l1; /* signed */
    uint16_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    uint8_t t5 = gm_l1;
    uint16_t t6 = gm_l2;
    gm_t88rcucg1b7uk t7 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t4, t5, t6);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_gthejtb(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_gthejtb F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_t53at80pfdus3 gm_l3;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_t88rcucg1b7uk t8 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t7, GM_CONV(gm_csguankko4lmhd, t8));
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)3ULL));
            if (!t10) {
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
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 112, 53);
    }
gm_lb1:;
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_eo6jkc5(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_eo6jkc5 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_integer_8d4f9ek(t4, GM_CONV(gm_csguankko4lmhd, t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_never_in5ftma F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_t53at80pfdus3 t6;
    gm_f_kind_jcnt4hm((void *)&t6, t4, GM_CONV(gm_csguankko4lmhd, t5));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)5ULL)));
    gm_t53at80pfdus3 t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)5ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_ige9b74(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_signed_integer_ige9b74 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_signed_integer_s66djm7(t4, GM_CONV(gm_csguankko4lmhd, t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_17uennd(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unit_17uennd F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_unit_n83ttnb(t4, GM_CONV(gm_csguankko4lmhd, t5));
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
    GM_STACK_CHECK_SHALLOW(&F, 127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_t53at80pfdus3 gm_l4;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)12ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
            F.ret = t10;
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
    uint8_t t11 = gm_l3;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_void_vs2outo(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_void_vs2outo F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_is_unit_17uennd(t2, GM_CONV(gm_csguankko4lmhd, t3));
    if (t4) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        uint8_t t7 = gm_f_is_never_in5ftma(t5, GM_CONV(gm_csguankko4lmhd, t6));
        gm_l2 = t7;
    }
    uint8_t t8 = gm_l2;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_keyed_h72lrop F;
    void * gm_l0; /* n */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* key */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_f_hash_text_4aekv10((void *)NULL, cx, NULL, t4, ((uint64_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = gm_f_unique_fba8sj3((void *)NULL, cx, NULL, t2, t8);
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
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_ghvav22 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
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
inline __attribute__((aligned(4))) void gm_f_layouts_au8nfbt(void *gm_out, void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_layouts_au8nfbt F;
    void * gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t0rfe1ou14h21 t3 = GM_LD(gm_t0rfe1ou14h21, ((uint8_t *)a1));
    GM_ST(gm_t0rfe1ou14h21, ((uint8_t *)&(*(gm_t4grvdhp6dkf1 *)gm_out) + 0), t3);
    GM_ST(void *, ((uint8_t *)&(*(gm_t4grvdhp6dkf1 *)gm_out) + 64), t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_0c2v515(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0c2v515 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ppl3r45();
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
inline __attribute__((aligned(4))) void gm_f_list_792g2go(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_792g2go F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ab79bmt();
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
inline __attribute__((aligned(4))) void gm_f_list_cfvjofe(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_cfvjofe F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_2g727l2();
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
inline __attribute__((aligned(4))) void gm_f_list_nvrrj0t(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nvrrj0t F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hm6i8si();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_member_names_17el54k(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_member_names_17el54k F;
    void * gm_l0; /* ty */
    void * gm_l2; /* <tmp> */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t3;
    gm_f_list_epvducg((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t3;
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 816);
    gm_l2 = t5;
    {
        gm_node wn6 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hlbghss76p66, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        void * t9 = gm_l2;
        gm_b0_1 t10 = gm_f_keys_qc5bjlr_spfva92((void *)NULL, (&wn6), NULL, t9);
        if (gm_unw.kind) {
            goto gm_ll8;
        }
    }
    goto gm_ls11;
gm_ll8:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) { gm_unw.kind = GM_NONE; goto we7; }
    goto gm_lad;
gm_ls11:;
gm_lb1:;
we7:;
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_f_sort_skeree7(t12);
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_mirror_text_cr5muc9(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mirror_text_cr5muc9 F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)t2) + 712));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_new_namer_5q88o9g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_namer_5q88o9g F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t4c7ipjj9s3fp t2;
    gm_f_hash_map_m04clhi((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_ttiitul0263ld *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_nullable_pointer_7qfmn6o(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nullable_pointer_7qfmn6o F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_is_nullable_pointer_nkie06s(t2, GM_CONV(gm_csguankko4lmhd, t3));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_eh6vfle F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_param_cty_e8tvhrm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_param_cty_e8tvhrm F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_by_ref_fi0o860((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqtc9fffut4s2));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(12));
        gm_l2 = t5;
    } else {
        void * t6 = gm_l0;
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_b16_8 t8 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    gm_b16_8 t9 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_plain_cty_q9lhlci(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_plain_cty_q9lhlci F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* m */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l3;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_mirror_lcjegsf((void *)&gm_l3, (void *)NULL, cx, NULL, t4, t5);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l2 = t7;
            gm_b16_8 t8 = gm_l2;
            F.ret = t8;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_b16_8 t11 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t9, t10);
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
inline __attribute__((aligned(4))) uint32_t gm_f_ptr_bits_glps5i7(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_bits_glps5i7 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)t2));
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)8ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_src4o48ksu43djd, 91, 49);
    uint64_t t6 = r4;
    if (!((uint64_t)(t6) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src4o48ksu43djd, 91, 48);
    uint32_t t7 = (uint32_t)t6;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_3ef746b F;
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
        gm_b16_8 t9 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d0271rf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d0271rf F;
    void * gm_l0; /* l */
    gm_th2lqbo77pvsc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ppl3r45();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_e5frfkp((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m55rf90(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_m55rf90 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ab79bmt();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ocvi9r0((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pmmlu39(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pmmlu39 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hm6i8si();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2m6a5d4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_q9fsb22(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_q9fsb22 F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_2g727l2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_p9v2h8s((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0jmnnpk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2m6a5d4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2m6a5d4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_e5frfkp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_e5frfkp F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ocvi9r0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ocvi9r0 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_p9v2h8s(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_p9v2h8s F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t9 = r7;
    uint64_t t10 = gm_l1;
    uint8_t t11 = (t9 >= t10);
    if (t11) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t12 = gm_l0;
    uint64_t t13 = gm_l1;
    gm_b16_8 t14 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    gm_b0_1 t16 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t12, t13, t15);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_5qbi623 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t4, t5);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_dmhtkib F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_of_k0fluj2((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_k0fluj2 F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) void gm_f_sort_by_55adsi9(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_55adsi9 F;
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
    gm_f_introsort_shnrbt7(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_skeree7 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_qkjkb3g), NULL, cx});
    gm_f_introsort_r6p6ckl(t2, t3);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_kk94re3(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_kk94re3 F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unique_members_mrojmjf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_unique_members_mrojmjf F;
    gm_b16_8 gm_l0; /* names */
    void * gm_l1; /* taken */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    void * t3 = gm_l1;
    gm_b16_8 t4 = gm_f_unique_with_mffff7e((void *)NULL, cx, NULL, t2, t3, ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ty_vgceilu F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_9mijhtc F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_1h8ac6i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_1h8ac6i F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgjmsnv8ccaed));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(48));
    gm_b0_1 t4 = gm_f_write_e6bqrb9((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpljgv7fkm5ld25), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2h6ucjl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_2h6ucjl F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s8oho6fnunkdm));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_b0_1 t5 = gm_f_write_hqo1u7h((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl3bnq2anocte9), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2hik1mg(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_2hik1mg F;
    void * gm_l0; /* l */
    gm_t3877pk7lv748 gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s82anase9fhnd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b0_1 t4 = gm_f_write_glpclq4((void *)NULL, cx, NULL, t2, &(*(gm_t3877pk7lv748 *)((uint8_t *)a1)), ((void *)&gm_tplennc1kv0529b), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3f2sd55(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_3f2sd55 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5hiiva1kjs0f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b0_1 t4 = gm_f_write_9bp3v08((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tplc70rik6173ge), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3mmgun5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_3mmgun5 F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_simqpapdqf8iv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b0_1 t4 = gm_f_write_av01663((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpldueenbh2sgd4), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_712qp7n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_712qp7n F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7jvhfqq2rri8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b0_1 t4 = gm_f_write_0mj6rce((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tpln2j7s58m8uan), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cscq5c8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_cscq5c8 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf37jkpot59cu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b0_1 t4 = gm_f_write_f98j2rj((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tpludt9aee4n14r), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_f1h65c6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_f1h65c6 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srge6muj16eos));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_write_s3v41br((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplgfhhtcka09o4), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fle5ipv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_fle5ipv F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_slntkh69kcfmm));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplec2d6tt24j0q), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_pecnce5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_pecnce5 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0u0p8jkqpsv1));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplnbsaptme3355), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_r7au1ks(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_r7au1ks F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ivf1umlv72j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b0_1 t4 = gm_f_write_av01663((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpltc1l980uvcep), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_trmu0m5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_trmu0m5 F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s6kvnpuo6o71f));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(25));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbeuo81m3df3c), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_uf08lpv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_uf08lpv F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sre51cnt7pim3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(34));
    gm_b0_1 t4 = gm_f_write_av01663((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl00cra9g0k45s), t3);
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
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t na = GM_LD(uintptr_t, a + 8), nb = GM_LD(uintptr_t, b + 8);
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    uintptr_t m = na < nb ? na : nb;
    int c = m == 0 ? 0 : memcmp(pa, pb, m);
    return c != 0 ? c < 0 : na < nb;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_add_member_name_j3i0eje(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_adt_of_gej99vn(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_adt_of_gej99vn F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * gm_l3;
    gm_t53at80pfdus3 gm_l4;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = (void *)(((uint8_t *)t5) + 8);
            gm_t88rcucg1b7uk t7 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t6, GM_CONV(gm_csguankko4lmhd, t7));
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)17ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t10;
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, ((uint8_t *)t11));
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 1088));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 1088) + 8));
            uint32_t t15 = gm_l2;
            if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srckfibkpt681aa, 130, 13);
            void * t16 = (void *)(((uint8_t *)t13) + (uintptr_t)t15 * 208);
            F.ret = t16;
            goto gm_fret;
            gm_l3 = ((void *)0);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("reached `@unreachable()`", gm_srckfibkpt681aa, 129, 42);
        gm_l3 = ((void *)0);
    }
gm_lb1:;
    void * t17 = gm_l3;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_assert_message_6bd9l6u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_assert_message_6bd9l6u F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 268u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t14;
    gm_f_list_uvfu1k1((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t14;
    void * t15 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t16 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t15, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t17 = gm_l0;
    gm_l2 = t17;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l3;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t23 = gm_l3;
                {
                    {
                        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                        gm_l4 = t24;
                        {
                            {
                                {
                                    {
                                        uint8_t t25 = gm_l4;
                                        uint8_t t26 = ((t25 == ((uint8_t)34ULL)));
                                        if (!t26) {
                                            goto gm_lb9;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t27 = gm_l4;
                                        uint8_t t28 = ((t27 == ((uint8_t)92ULL)));
                                        if (!t28) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                void * t29 = (void *)((uint8_t *)&F.l1);
                                gm_b0_1 t30 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t29, ((uint8_t)92ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t31 = (void *)((uint8_t *)&F.l1);
                                uint8_t t32 = gm_l4;
                                gm_b0_1 t33 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t31, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t34 = gm_l4;
                                uint8_t t35 = (t34 >= ((uint8_t)32ULL));
                                if (!t35) {
                                    goto gm_lb11;
                                }
                                uint8_t t36 = (t34 <= ((uint8_t)126ULL));
                                if (!t36) {
                                    goto gm_lb11;
                                }
                                void * t37 = (void *)((uint8_t *)&F.l1);
                                uint8_t t38 = gm_l4;
                                gm_b0_1 t39 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t37, t38);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                goto gm_lb6;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 736, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 735, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l3;
            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
            uint64_t t43 = r41;
            gm_l3 = t43;
        }
    }
gm_lb1:;
    void * t44 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t45 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t44, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
    F.ret = t47;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_bit_width_u86m8ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) void gm_f_bits_layout_23rect9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_blob_before_9p1c704(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_blob_before_9p1c704 F;
    void * gm_l0; /* x */
    void * gm_l1; /* y */
    uint8_t gm_l2; /* rx */
    uint8_t gm_l3; /* ry */
    gm_b16_8 gm_l4; /* a */
    gm_b16_8 gm_l5; /* b */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 442u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)t9));
    void * t11 = gm_l1;
    uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)t11));
    uint8_t t13 = (!(t10 == t12));
    if (t13) {
        void * t14 = gm_l0;
        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)t14));
        void * t16 = gm_l1;
        uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)t16));
        uint8_t t18 = (t15 < t17);
        F.ret = t18;
        goto gm_fret;
    }
    void * t19 = gm_l0;
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
    void * t21 = gm_l1;
    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 8));
    uint8_t t23 = (!(t20 == t22));
    if (t23) {
        void * t24 = gm_l0;
        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 8));
        void * t26 = gm_l1;
        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t26) + 8));
        uint8_t t28 = (t25 < t27);
        F.ret = t28;
        goto gm_fret;
    }
    {
        void * t29 = gm_l0;
        uint8_t t30 = gm_f_kind_rank_g1kdlst(&(*(gm_tl572d7579hns *)(((uint8_t *)t29) + 16)));
        gm_l2 = t30;
    }
    {
        void * t31 = gm_l1;
        uint8_t t32 = gm_f_kind_rank_g1kdlst(&(*(gm_tl572d7579hns *)(((uint8_t *)t31) + 16)));
        gm_l3 = t32;
    }
    uint8_t t33 = gm_l2;
    uint8_t t34 = gm_l3;
    uint8_t t35 = (!(t33 == t34));
    if (t35) {
        uint8_t t36 = gm_l2;
        uint8_t t37 = gm_l3;
        uint8_t t38 = (t36 < t37);
        F.ret = t38;
        goto gm_fret;
    }
    {
        {
            void * t39 = gm_l0;
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t39) + 16) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)3ULL));
            if (!t41) {
                goto gm_lb2;
            }
            gm_b16_8 t42 = GM_LD(gm_b16_8, ((((uint8_t *)t39) + 16) + 8));
            gm_l4 = t42;
            void * t43 = gm_l1;
            uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t43) + 16) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)3ULL));
            if (!t45) {
                goto gm_lb2;
            }
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((((uint8_t *)t43) + 16) + 8));
            gm_l5 = t46;
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t49 = (t47 < t48 ? t47 : t48);
            gm_l6 = t49;
            {
                for (;;) {
                    uint64_t t50 = gm_l7;
                    uint64_t t51 = gm_l6;
                    uint8_t t52 = (t50 < t51);
                    if (!t52) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t53 = gm_l7;
                                gm_l8 = t53;
                                void * t54 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t56 = gm_l8;
                                if ((uintptr_t)t56 >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)t56, t55, gm_srckfibkpt681aa, 684, 16);
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t54) + (uintptr_t)t56 * 1));
                                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t60 = gm_l8;
                                if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srckfibkpt681aa, 684, 28);
                                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                                uint8_t t62 = (!(t57 == t61));
                                if (t62) {
                                    void * t63 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t65 = gm_l8;
                                    if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srckfibkpt681aa, 684, 42);
                                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t63) + (uintptr_t)t65 * 1));
                                    F.ret = t66;
                                    goto gm_fret;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 683, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t67 = gm_l7;
                    uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
                    uint64_t t70 = r68;
                    gm_l7 = t70;
                }
            }
gm_lb3:;
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t73 = (t71 < t72);
            F.ret = t73;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_blob_kind_kp13j9k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_blob_kind_kp13j9k F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* s */
    uint64_t gm_l3; /* a */
    uint64_t gm_l4; /* pb */
    gm_b16_8 gm_l5; /* lanes */
    GM_STACK_CHECK(&F, 258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    gm_l4 = t5;
    void * t6 = gm_l0;
    uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 56));
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t9 = gm_l3;
        uint64_t t10 = gm_l4;
        uint8_t t11 = (t9 < t10);
        gm_l8 = t11;
    }
    uint8_t t12 = gm_l8;
    if (t12) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint64_t t13 = gm_l2;
        uint64_t t14 = gm_l4;
        uint8_t t15 = (t13 < t14);
        gm_l7 = t15;
    }
    uint8_t t16 = gm_l7;
    if (t16) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint64_t t17 = gm_l2;
        uint64_t t18 = gm_l4;
        if (t18 == 0) gm_trap("division by zero", gm_srckfibkpt681aa, 701, 54);
        uint64_t t19 = (uint64_t)(t17 % t18);
        uint8_t t20 = (!(t19 == ((uint64_t)0ULL)));
        gm_l6 = t20;
    }
    uint8_t t21 = gm_l6;
    if (t21) {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 0), ((uint8_t)0ULL));
        goto gm_fdone;
    }
    void * t22 = gm_l0;
    void * t23 = (void *)(((uint8_t *)t22) + 8);
    gm_t88rcucg1b7uk t24 = gm_l1;
    uint8_t t25 = gm_f_may_hold_pointers_iuorcah((void *)NULL, cx, NULL, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t26 = (uint8_t)!t25;
    if (t26) {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 0), ((uint8_t)2ULL));
        goto gm_fdone;
    }
    {
        {
            {
                void * t27 = gm_l0;
                void * t28 = (void *)(((uint8_t *)t27) + 8);
                gm_t88rcucg1b7uk t29 = gm_l1;
                gm_f_pointer_words_ljph5no((void *)&gm_l9, (void *)NULL, cx, NULL, t28, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (!t30) {
                goto gm_lb2;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
            gm_l5 = t31;
            {
                gm_b16_8 t32 = gm_l5;
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 0), ((uint8_t)3ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t33);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 0), ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_name_sjpa1ub(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2) {
    struct gm_fr_blob_name_sjpa1ub F;
    uint64_t gm_l0; /* size */
    uint64_t gm_l1; /* align */
    gm_tl572d7579hns gm_l2; /* kind */
    gm_b16_8 gm_l3; /* ptrs */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* p */
    GM_STACK_CHECK(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l8;
    uint8_t gm_l9;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)2ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint64_t t13 = gm_l0;
            uint64_t t14 = gm_l1;
            gm_t2lqu8jsj511d t15;
            GM_ST(uint64_t, ((uint8_t *)&t15 + 0), t13);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 8), t14);
            gm_b16_8 t16 = gm_f_format_ef6t3dr((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l8 = t17;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)3ULL));
            if (!t19) {
                goto gm_lb3;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 8));
            gm_l3 = t20;
            {
                gm_trqfvmjtt4sij t21;
                gm_f_list_uvfu1k1((void *)&t21, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t21;
            }
            gm_b16_8 t22 = gm_l3;
            gm_l5 = t22;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t23 = gm_l6;
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t25 = (t23 < t24);
                    if (!t25) {
                        goto gm_lb4;
                    }
                    {
                        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t28 = gm_l6;
                        {
                            {
                                uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1));
                                gm_l7 = t29;
                                void * t30 = (void *)((uint8_t *)&F.l4);
                                uint8_t t31 = gm_l7;
                                if (t31) {
                                    gm_l9 = ((uint8_t)112ULL);
                                } else {
                                    gm_l9 = ((uint8_t)119ULL);
                                }
                                uint8_t t32 = gm_l9;
                                gm_b0_1 t33 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t30, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 641, 9);
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint64_t t34 = gm_l6;
                    uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
                    uint64_t t37 = r35;
                    gm_l6 = t37;
                }
            }
gm_lb4:;
            {
                uint64_t t38 = gm_l0;
                uint64_t t39 = gm_l1;
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_tbccvikg6b96e t41;
                GM_ST(uint64_t, ((uint8_t *)&t41 + 0), t38);
                GM_ST(uint64_t, ((uint8_t *)&t41 + 8), t39);
                GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t40);
                gm_b16_8 t42 = gm_f_format_udu99n6((void *)NULL, cx, NULL, &t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                gm_l8 = t43;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint64_t t44 = gm_l0;
            uint64_t t45 = gm_l1;
            gm_t2lqu8jsj511d t46;
            GM_ST(uint64_t, ((uint8_t *)&t46 + 0), t44);
            GM_ST(uint64_t, ((uint8_t *)&t46 + 8), t45);
            gm_b16_8 t47 = gm_f_format_f6fn313((void *)NULL, cx, NULL, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
            gm_l8 = t48;
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 637, 81);
    }
gm_lb1:;
    gm_b16_8 t49 = gm_l8;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_blob_typedef_8ta3rbi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, const void * a3, gm_b16_8 a4) {
    struct gm_fr_blob_typedef_8ta3rbi F;
    void * gm_l0; /* ty */
    uint64_t gm_l1; /* s */
    uint64_t gm_l2; /* a */
    gm_tl572d7579hns gm_l3; /* kind */
    gm_b16_8 gm_l4; /* name */
    uint64_t gm_l5; /* pb */
    gm_b16_8 gm_l6; /* ptrs */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    uint8_t gm_l11; /* p */
    GM_STACK_CHECK(&F, 975u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_b16_8 gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_b16_8 gm_l14;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
    gm_l5 = t13;
    {
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb2;
            }
            uint64_t t16 = gm_l2;
            uint64_t t17 = gm_l1;
            gm_b16_8 t18 = gm_l4;
            gm_tbccvikg6b96e t19;
            GM_ST(uint64_t, ((uint8_t *)&t19 + 0), t16);
            GM_ST(uint64_t, ((uint8_t *)&t19 + 8), t17);
            GM_ST(gm_b16_8, ((uint8_t *)&t19 + 16), t18);
            gm_b16_8 t20 = gm_f_format_a4r7k06((void *)NULL, cx, NULL, &t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
            F.ret = t21;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)1ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint64_t t24 = gm_l2;
            uint64_t t25 = gm_l1;
            uint64_t t26 = gm_l1;
            uint64_t t27 = gm_l5;
            if (t27 == 0) gm_trap("division by zero", gm_srckfibkpt681aa, 715, 123);
            uint64_t t28 = (uint64_t)(t26 / t27);
            gm_b16_8 t29 = gm_l4;
            gm_tbfdi36rjh0el t30;
            GM_ST(uint64_t, ((uint8_t *)&t30 + 0), t24);
            GM_ST(uint64_t, ((uint8_t *)&t30 + 8), t25);
            GM_ST(uint64_t, ((uint8_t *)&t30 + 16), t28);
            GM_ST(gm_b16_8, ((uint8_t *)&t30 + 24), t29);
            gm_b16_8 t31 = gm_f_format_c19sabv((void *)NULL, cx, NULL, &t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
            F.ret = t32;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)2ULL));
            if (!t34) {
                goto gm_lb4;
            }
            uint64_t t35 = gm_l2;
            uint64_t t36 = gm_l1;
            uint64_t t37 = gm_l5;
            if (t37 == 0) gm_trap("division by zero", gm_srckfibkpt681aa, 716, 103);
            uint64_t t38 = (uint64_t)(t36 / t37);
            gm_b16_8 t39 = gm_l4;
            gm_tbccvikg6b96e t40;
            GM_ST(uint64_t, ((uint8_t *)&t40 + 0), t35);
            GM_ST(uint64_t, ((uint8_t *)&t40 + 8), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t40 + 16), t39);
            gm_b16_8 t41 = gm_f_format_s9gvae7((void *)NULL, cx, NULL, &t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
            F.ret = t42;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)3ULL));
            if (!t44) {
                goto gm_lb5;
            }
            gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)a3) + 8));
            gm_l6 = t45;
            {
                gm_trqfvmjtt4sij t46;
                gm_f_list_uvfu1k1((void *)&t46, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t46;
            }
            gm_b16_8 t47 = gm_l6;
            gm_l8 = t47;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t48 = gm_l9;
                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t50 = (t48 < t49);
                    if (!t50) {
                        goto gm_lb6;
                    }
                    {
                        uint64_t t51 = gm_l9;
                        void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t54 = gm_l9;
                        uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)t52) + (uintptr_t)t54 * 1));
                        gm_tf5srh4mp4b3i t56;
                        GM_ST(uint8_t, (uint8_t *)&t56 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t56 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t56 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t56 + 0), t51);
                        GM_ST(uint8_t, ((uint8_t *)&t56 + 8), t55);
                        gm_l13 = t56;
                        {
                            {
                                uint64_t t57 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                                gm_l10 = t57;
                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 8));
                                gm_l11 = t58;
                                uint64_t t59 = gm_l10;
                                uint8_t t60 = (t59 > ((uint64_t)0ULL));
                                if (t60) {
                                    void * t61 = (void *)((uint8_t *)&F.l7);
                                    gm_b0_1 t62 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t61, ((uint8_t)32ULL));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t63 = gm_l10;
                                uint8_t t64 = ((t63 == ((uint64_t)0ULL)));
                                if (t64) {
                                    void * t65 = (void *)((uint8_t *)&F.l7);
                                    uint64_t t66 = gm_l2;
                                    gm_t4ce0jd3tdro4 t67;
                                    GM_ST(uint64_t, ((uint8_t *)&t67 + 0), t66);
                                    gm_b0_1 t68 = gm_f_write_2h6ucjl((void *)NULL, cx, NULL, t65, t67);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t69 = (void *)((uint8_t *)&F.l7);
                                uint8_t t70 = gm_l11;
                                if (t70) {
                                    gm_b16_8 t71;
                                    GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s44ek1gecbajs));
                                    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(6));
                                    gm_l14 = t71;
                                } else {
                                    gm_b16_8 t72;
                                    GM_ST(void *, (uint8_t *)&t72, (void *)(gm_siblunnp4nahm));
                                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(9));
                                    gm_l14 = t72;
                                }
                                gm_b16_8 t73 = gm_l14;
                                uint64_t t74 = gm_l10;
                                gm_t3877pk7lv748 t75;
                                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t73);
                                GM_ST(uint64_t, ((uint8_t *)&t75 + 16), t74);
                                gm_b0_1 t76 = gm_f_write_2hik1mg((void *)NULL, cx, NULL, t69, &t75);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 719, 13);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t77 = gm_l9;
                    uint64_t r78; bool o79 = __builtin_add_overflow(t77, ((uint64_t)1ULL), &r78);
                    uint64_t t80 = r78;
                    gm_l9 = t80;
                }
            }
gm_lb6:;
            {
                gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_b16_8 t82 = gm_l4;
                gm_t6j6smj7qoctu t83;
                GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t81);
                GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t82);
                gm_b16_8 t84 = gm_f_format_tjkla39((void *)NULL, cx, NULL, &t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                F.ret = t85;
                goto gm_fret;
            }
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 713, 5);
    }
gm_lb1:;
    gm_b16_8 t86 = gm_l12;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_blob_typedefs_4nfn4l8(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_blob_typedefs_4nfn4l8 F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    {
        gm_trqfvmjtt4sij t8;
        gm_f_list_nvrrj0t((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t8;
    }
    void * t9 = (void *)((uint8_t *)&F.l2);
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 80));
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
    gm_b0_1 t13 = gm_f_extend_glhj3bs((void *)NULL, cx, NULL, t9, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_closure t15 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_blob_before_9p1c704)), NULL, cx});
    gm_f_sort_by_55adsi9(t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l3 = t16;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t22 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t20) + (uintptr_t)t22 * 56), 56);
                        void * t23 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 40));
                        gm_b0_1 t25 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 471, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l4;
            uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
            uint64_t t29 = r27;
            gm_l4 = t29;
        }
    }
gm_lb1:;
    void * t30 = (void *)((uint8_t *)&F.l1);
    void * t31 = gm_l0;
    gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 560));
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
    gm_b0_1 t34 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t30, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
    F.ret = t36;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_by_ref_fi0o860(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_by_ref_fi0o860 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 99u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    {
        void * t2 = gm_l0;
        gm_t88rcucg1b7uk t3 = gm_l1;
        gm_t5v8n6qrn4rh4 t4;
        gm_f_repr_53quqki((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
        uint8_t t6 = (uint8_t)((t5 == ((uint8_t)6ULL)));
        gm_t5v8n6qrn4rh4 t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)6ULL));
        if (t6) {
            void * t8 = gm_l0;
            gm_t88rcucg1b7uk t9 = gm_l1;
            uint64_t t10 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t8, t9);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t11 = (t10 > ((uint64_t)16ULL));
            gm_l2 = t11;
        } else {
            gm_l2 = ((uint8_t)0);
        }
    }
    uint8_t t12 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_c_string_n7h27b3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_c_string_n7h27b3 F;
    gm_b16_8 gm_l0; /* bytes */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t12;
    gm_f_list_uvfu1k1((void *)&t12, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t12;
    void * t13 = (void *)((uint8_t *)&F.l1);
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)2ULL), &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srckfibkpt681aa, 752, 17);
    uint64_t t17 = r15;
    gm_b0_1 t18 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t13, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t20 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t19, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t21 = gm_l0;
    gm_l2 = t21;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l3;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t27 = gm_l3;
                {
                    {
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t27 * 1));
                        gm_l4 = t28;
                        {
                            {
                                uint8_t t29 = gm_l4;
                                uint8_t t30 = ((t29 == ((uint8_t)34ULL)));
                                if (!t30) {
                                    goto gm_lb7;
                                }
                                void * t31 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t32;
                                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(2));
                                gm_b0_1 t33 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t31, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t34 = gm_l4;
                                uint8_t t35 = ((t34 == ((uint8_t)92ULL)));
                                if (!t35) {
                                    goto gm_lb8;
                                }
                                void * t36 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t37;
                                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
                                gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t39 = gm_l4;
                                uint8_t t40 = (t39 >= ((uint8_t)32ULL));
                                if (!t40) {
                                    goto gm_lb9;
                                }
                                uint8_t t41 = (t39 <= ((uint8_t)126ULL));
                                if (!t41) {
                                    goto gm_lb9;
                                }
                                uint8_t t42 = gm_l4;
                                uint8_t t43 = (!(t42 == ((uint8_t)63ULL)));
                                if (!t43) {
                                    goto gm_lb9;
                                }
                                void * t44 = (void *)((uint8_t *)&F.l1);
                                uint8_t t45 = gm_l4;
                                gm_b0_1 t46 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                void * t47 = (void *)((uint8_t *)&F.l1);
                                uint8_t t48 = gm_l4;
                                gm_t9qkh0rsooc8d t49;
                                GM_ST(uint8_t, ((uint8_t *)&t49 + 0), t48);
                                gm_b0_1 t50 = gm_f_write_fle5ipv((void *)NULL, cx, NULL, t47, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 755, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 754, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l3;
            uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
            uint64_t t54 = r52;
            gm_l3 = t54;
        }
    }
gm_lb1:;
    void * t55 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t56 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t55, ((uint8_t)34ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
    F.ret = t58;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_cty_66ee0kf F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* c */
    gm_b16_8 gm_l4; /* c */
    GM_STACK_CHECK(&F, 367u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint64_t t8 = (uint64_t)t7;
    gm_l2 = t8;
    uint64_t t9 = gm_l2;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 464) + 8));
    uint8_t t12 = (t9 < t11);
    if (t12) {
        {
            {
                void * t13 = gm_l0;
                void * t14 = GM_LD(void *, (((uint8_t *)t13) + 464));
                uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 464) + 8));
                uint64_t t16 = gm_l2;
                if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srckfibkpt681aa, 160, 18);
                uint8_t t17 = (uint8_t)(((((uint8_t *)t14) + (uintptr_t)t16 * 24))[16] != 0);
                if (!t17) {
                    goto gm_lb2;
                }
                gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t14) + (uintptr_t)t16 * 24));
                gm_l3 = t18;
                gm_b16_8 t19 = gm_l3;
                F.ret = t19;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t20 = gm_l0;
    gm_t88rcucg1b7uk t21 = gm_l1;
    gm_b16_8 t22 = gm_f_make_cty_3kvgdd5((void *)NULL, cx, NULL, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t22;
    {
        for (;;) {
            void * t23 = gm_l0;
            uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t23) + 464) + 8));
            uint64_t t25 = gm_l2;
            uint8_t t26 = (t24 <= t25);
            if (!t26) {
                goto gm_lb3;
            }
            {
                void * t27 = gm_l0;
                void * t28 = (void *)(((uint8_t *)t27) + 464);
                gm_th2lqbo77pvsc t29;
                memset(&t29, 0, sizeof t29);
                gm_b0_1 t30 = gm_f_push_d0271rf((void *)NULL, cx, NULL, t28, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t31 = gm_l0;
    void * t32 = GM_LD(void *, (((uint8_t *)t31) + 464));
    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 464) + 8));
    uint64_t t34 = gm_l2;
    if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srckfibkpt681aa, 164, 5);
    gm_b16_8 t35 = gm_l4;
    gm_th2lqbo77pvsc t36;
    GM_ST(uint8_t, (uint8_t *)&t36 + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&t36 + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&t36 + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t36), t35);
    ((uint8_t *)&t36)[16] = 1;
    GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)t32) + (uintptr_t)t34 * 24), t36);
    gm_b16_8 t37 = gm_l4;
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
inline __attribute__((aligned(4))) void gm_f_ctypes_j6au0st(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_ctypes_j6au0st F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 1136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t4grvdhp6dkf1 t4;
    gm_f_layouts_au8nfbt((void *)&t4, t3, &(*(gm_t0rfe1ou14h21 *)((uint8_t *)&F.l1)));
    gm_trqfvmjtt4sij t5;
    gm_f_list_nvrrj0t((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t6;
    gm_f_hash_map_cuh4fs9((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t7;
    gm_f_hash_map_tl7apid((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_ttiitul0263ld t8;
    gm_f_new_namer_5q88o9g((void *)&t8, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t9;
    gm_f_list_uvfu1k1((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t10;
    gm_f_list_uvfu1k1((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t11;
    gm_f_list_uvfu1k1((void *)&t11, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t12;
    gm_f_hash_map_1s9eugt((void *)&t12, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t13;
    gm_f_list_0c2v515((void *)&t13, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t14;
    gm_f_hash_map_p3t5tj8((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t15;
    gm_f_list_uvfu1k1((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t16;
    gm_f_hash_map_1s9eugt((void *)&t16, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t17;
    gm_f_hash_map_p3t5tj8((void *)&t17, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t18;
    gm_f_list_uvfu1k1((void *)&t18, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t19;
    gm_f_hash_map_cuh4fs9((void *)&t19, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t4c7ipjj9s3fp t20;
    gm_f_hash_map_cuh4fs9((void *)&t20, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbpdf5ej15iof t21;
    gm_f_views_bc1b3r4((void *)&t21, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 809, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 810, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 812, 0);
    GM_ST(void *, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 0), t2);
    GM_ST(gm_t4grvdhp6dkf1, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 8), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 80), t5);
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 120), t6);
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 176), t7);
    GM_ST(gm_ttiitul0263ld, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 232), t8);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 288), t9);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 328), t10);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 368), t11);
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 408), t12);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 464), t13);
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 504), t14);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 560), t15);
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 600), t16);
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 656), t17);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 712), t18);
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 752), t19);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 808), ((uint8_t)0));
    GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 816), t20);
    GM_ST(gm_tbpdf5ej15iof, ((uint8_t *)&(*(gm_trg1s7erfs461 *)gm_out) + 872), t21);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_define_typed_m3mqpm3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, uint64_t a4) {
    struct gm_fr_define_typed_m3mqpm3 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* members */
    gm_b16_8 gm_l3; /* named */
    uint64_t gm_l4; /* natural */
    uint64_t gm_l5; /* size */
    uint64_t gm_l6; /* al */
    gm_b16_8 gm_l7; /* attr */
    gm_b16_8 gm_l8; /* shape */
    gm_b16_8 gm_l9; /* n */
    gm_b16_8 gm_l10; /* name */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t3877pk7lv748 gm_l13; /* m */
    GM_STACK_CHECK(&F, 1179u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_th2lqbo77pvsc gm_l14;
    void * t9 = gm_l0;
    gm_t88rcucg1b7uk t10 = gm_l1;
    uint64_t t11 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t11;
    void * t12 = gm_l0;
    gm_t88rcucg1b7uk t13 = gm_l1;
    uint64_t t14 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t14;
    uint64_t t15 = gm_l6;
    uint64_t t16 = gm_l4;
    uint8_t t17 = (t15 > t16);
    if (t17) {
        uint64_t t18 = gm_l6;
        gm_t4ce0jd3tdro4 t19;
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), t18);
        gm_b16_8 t20 = gm_f_format_qc4s0m5((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        gm_l7 = t21;
    } else {
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(0));
        gm_l7 = t22;
    }
    {
        gm_b16_8 t23 = gm_l7;
        gm_b16_8 t24 = gm_l2;
        gm_t6j6smj7qoctu t25;
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 0), t23);
        GM_ST(gm_b16_8, ((uint8_t *)&t25 + 16), t24);
        gm_b16_8 t26 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t26;
    }
    {
        {
            void * t27 = gm_l0;
            void * t28 = (void *)(((uint8_t *)t27) + 504);
            gm_b16_8 t29 = gm_l8;
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
            gm_f_get_e3joqcc((void *)&gm_l14, t28, t30);
            uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
            if (!t31) {
                goto gm_lb2;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
            gm_l9 = t32;
            gm_b16_8 t33 = gm_l9;
            F.ret = t33;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t34;
    GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sf1p9u1vovjso));
    GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(4));
    gm_b16_8 t35 = gm_l8;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
    gm_b16_8 t37 = gm_f_content_name_83mn5uf((void *)NULL, cx, NULL, t34, t36);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t37;
    {
        void * t38 = gm_l0;
        void * t39 = (void *)(((uint8_t *)t38) + 560);
        gm_b16_8 t40 = gm_l7;
        gm_b16_8 t41 = gm_l2;
        gm_b16_8 t42 = gm_l10;
        gm_tfeab279c16rr t43;
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t40);
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t41);
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 32), t42);
        gm_b0_1 t44 = gm_f_write_f1h65c6((void *)NULL, cx, NULL, t39, &t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t45 = gm_l0;
        void * t46 = (void *)(((uint8_t *)t45) + 560);
        gm_b16_8 t47 = gm_l10;
        uint64_t t48 = gm_l5;
        gm_b16_8 t49 = gm_l10;
        uint64_t t50 = gm_l6;
        gm_thddbqb6snabm t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t47);
        GM_ST(uint64_t, ((uint8_t *)&t51 + 16), t48);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 24), t49);
        GM_ST(uint64_t, ((uint8_t *)&t51 + 40), t50);
        gm_b0_1 t52 = gm_f_write_cscq5c8((void *)NULL, cx, NULL, t46, &t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t53 = gm_l3;
    gm_l11 = t53;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t54 = gm_l12;
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t56 = (t54 < t55);
            if (!t56) {
                goto gm_lb3;
            }
            {
                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t59 = gm_l12;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l13), (((uint8_t *)t57) + (uintptr_t)t59 * 24), 24);
                        }
                        {
                            void * t60 = gm_l0;
                            void * t61 = (void *)(((uint8_t *)t60) + 560);
                            gm_b16_8 t62 = gm_l10;
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
                            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 16));
                            gm_tftksr4op114e t65;
                            GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t62);
                            GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t63);
                            GM_ST(uint64_t, ((uint8_t *)&t65 + 32), t64);
                            gm_b0_1 t66 = gm_f_write_3f2sd55((void *)NULL, cx, NULL, t61, &t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 319, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t67 = gm_l12;
            uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
            uint64_t t70 = r68;
            gm_l12 = t70;
        }
    }
gm_lb3:;
    void * t71 = gm_l0;
    void * t72 = (void *)(((uint8_t *)t71) + 560);
    void * t73 = gm_l0;
    gm_t88rcucg1b7uk t74 = gm_l1;
    gm_b16_8 t75 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t76;
    GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
    gm_b16_8 t77 = gm_f_format_1cgbgnn((void *)NULL, cx, NULL, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
    gm_b16_8 t79 = gm_f_assert_message_6bd9l6u((void *)NULL, cx, NULL, t78);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t80;
    GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t79);
    gm_b0_1 t81 = gm_f_write_pecnce5((void *)NULL, cx, NULL, t72, t80);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t82 = gm_l0;
    void * t83 = (void *)(((uint8_t *)t82) + 504);
    gm_b16_8 t84 = gm_l8;
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
    gm_b16_8 t86 = gm_l10;
    gm_b0_1 t87 = gm_f_put_7shfu9u((void *)NULL, cx, NULL, t83, t85, t86);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t88 = gm_l10;
    F.ret = t88;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_desc_0cag2kq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_desc_0cag2kq F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* i */
    gm_b16_8 gm_l3; /* i */
    uint8_t gm_l5; /* signed */
    uint16_t gm_l6; /* bits */
    uint16_t gm_l7; /* bits */
    gm_t88rcucg1b7uk gm_l8; /* elem */
    gm_b16_8 gm_l9; /* e */
    uint64_t gm_l10; /* len */
    gm_t88rcucg1b7uk gm_l11; /* elem */
    gm_b16_8 gm_l12; /* e */
    gm_b16_8 gm_l13; /* elems */
    gm_b16_8 gm_l14; /* names */
    gm_b16_8 gm_l15; /* offs */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* k */
    gm_t88rcucg1b7uk gm_l20; /* et */
    gm_b16_8 gm_l21; /* d */
    gm_b16_8 gm_l22; /* name */
    gm_t88rcucg1b7uk gm_l23; /* inner */
    gm_b16_8 gm_l24; /* e */
    gm_t88rcucg1b7uk gm_l25; /* err */
    gm_t88rcucg1b7uk gm_l26; /* ok */
    gm_b16_8 gm_l27; /* e */
    gm_b16_8 gm_l28; /* o */
    gm_b16_8 gm_l29; /* offs */
    uint32_t gm_l30; /* id */
    void * gm_l31; /* def */
    gm_b16_8 gm_l33; /* offs */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* k */
    gm_b16_8 gm_l39; /* d */
    gm_tcmkompbl09il gm_l40; /* bl */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* k */
    gm_tov4mtrfp5e7v gm_l46; /* bf */
    gm_b16_8 gm_l47; /* d */
    gm_t88rcucg1b7uk gm_l48; /* tag */
    gm_b16_8 gm_l49; /* variants */
    gm_b16_8 gm_l50; /* offs */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    gm_t88rcucg1b7uk gm_l55; /* pt */
    gm_b16_8 gm_l56; /* p */
    gm_b16_8 gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    gm_b16_8 gm_l60; /* x */
    GM_STACK_CHECK(&F, 6406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l61;
    gm_t53at80pfdus3 gm_l62;
    gm_tlcm4lvu3g1a8 gm_l63;
    gm_b16_8 gm_l64;
    uint8_t gm_l65;
    gm_t8ta482bl6be0 gm_l66;
    gm_t57euh612ligr gm_l67;
    gm_t8ta482bl6be0 gm_l68;
    uint64_t gm_l69;
    gm_b16_8 gm_l70;
    {
        {
            {
                void * t59 = gm_l0;
                void * t60 = (void *)(((uint8_t *)t59) + 176);
                uint32_t t61 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_f_get_gnmase9((void *)&gm_l61, t60, t61);
                uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                if (!t62) {
                    goto gm_lb2;
                }
                gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                gm_l2 = t63;
                gm_b16_8 t64 = gm_l2;
                gm_tnpifv20irnph t65;
                GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t64);
                gm_b16_8 t66 = gm_f_format_h6b2ofo((void *)NULL, cx, NULL, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                F.ret = t67;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t68 = gm_l0;
        void * t69 = (void *)(((uint8_t *)t68) + 232);
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sm6ioruobq064));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(5));
        void * t71 = gm_l0;
        gm_t88rcucg1b7uk t72 = gm_l1;
        gm_b16_8 t73 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t74 = gm_f_keyed_h72lrop((void *)NULL, cx, NULL, t69, t70, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t74;
        void * t75 = gm_l0;
        void * t76 = (void *)(((uint8_t *)t75) + 176);
        uint32_t t77 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_b16_8 t78 = gm_l3;
        gm_b0_1 t79 = gm_f_put_po09vud((void *)NULL, cx, NULL, t76, t77, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t80 = gm_l0;
        void * t81 = (void *)(((uint8_t *)t80) + 288);
        gm_b16_8 t82 = gm_l3;
        gm_tnpifv20irnph t83;
        GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t82);
        gm_b0_1 t84 = gm_f_write_trmu0m5((void *)NULL, cx, NULL, t81, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t85;
        gm_f_list_epvducg((void *)&t85, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t85;
        void * t86 = (void *)((uint8_t *)&F.l4);
        void * t87 = gm_l0;
        gm_t88rcucg1b7uk t88 = gm_l1;
        uint64_t t89 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t87, t88);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4ce0jd3tdro4 t90;
        GM_ST(uint64_t, ((uint8_t *)&t90 + 0), t89);
        gm_b16_8 t91 = gm_f_format_jpvhgp3((void *)NULL, cx, NULL, t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
        gm_b0_1 t93 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t86, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t94 = (void *)((uint8_t *)&F.l4);
        void * t95 = gm_l0;
        gm_t88rcucg1b7uk t96 = gm_l1;
        uint64_t t97 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t95, t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4ce0jd3tdro4 t98;
        GM_ST(uint64_t, ((uint8_t *)&t98 + 0), t97);
        gm_b16_8 t99 = gm_f_format_ef193cn((void *)NULL, cx, NULL, t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
        gm_b0_1 t101 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t94, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t102 = gm_l0;
        gm_t88rcucg1b7uk t103 = gm_l1;
        gm_f_kind_ghvav22((void *)&gm_l62, t102, GM_CONV(gm_csguankko4lmhd, t103));
        {
            {
                {
                    uint8_t t104 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t105 = (uint8_t)(t104 == ((uint8_t)0ULL));
                    if (!t105) {
                        goto gm_lb4;
                    }
                    uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 8));
                    gm_l5 = t106;
                    uint16_t t107 = GM_LD(uint16_t, ((((uint8_t *)&gm_l62) + 8) + 2));
                    gm_l6 = t107;
                    void * t108 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t109;
                    GM_ST(void *, (uint8_t *)&t109, (void *)(gm_sropo1941pvlt));
                    GM_ST(uintptr_t, (uint8_t *)&t109 + 8, (uintptr_t)(15));
                    gm_b0_1 t110 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t108, t109);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t111 = (void *)((uint8_t *)&F.l4);
                    uint16_t t112 = gm_l6;
                    gm_tu0pangbbaeec t113;
                    GM_ST(uint16_t, ((uint8_t *)&t113 + 0), t112);
                    gm_b16_8 t114 = gm_f_format_ms4f9aj((void *)NULL, cx, NULL, t113);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                    gm_b0_1 t116 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t111, t115);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t117 = (void *)((uint8_t *)&F.l4);
                    uint8_t t118 = gm_l5;
                    gm_t9qkh0rsooc8d t119;
                    GM_ST(uint8_t, ((uint8_t *)&t119 + 0), t118);
                    gm_b16_8 t120 = gm_f_format_lkeo172((void *)NULL, cx, NULL, t119);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                    gm_b0_1 t122 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t117, t121);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    {
                        {
                            uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t124 = (uint8_t)(t123 == ((uint8_t)1ULL));
                            if (!t124) {
                                goto gm_lb7;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t126 = (uint8_t)(t125 == ((uint8_t)2ULL));
                            if (!t126) {
                                goto gm_lb8;
                            }
                            goto gm_lb6;
                        }
gm_lb8:;
                        goto gm_lb5;
                    }
gm_lb6:;
                    void * t127 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t128;
                    GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sropo1941pvlt));
                    GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(15));
                    gm_b0_1 t129 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t127, t128);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t130 = (void *)((uint8_t *)&F.l4);
                    void * t131 = gm_l0;
                    void * t132 = (void *)(((uint8_t *)t131) + 8);
                    uint32_t t133 = gm_f_ptr_bits_glps5i7(t132);
                    gm_t88rcucg1b7uk t134;
                    GM_ST(uint32_t, ((uint8_t *)&t134 + 0), t133);
                    gm_b16_8 t135 = gm_f_format_ch41dev((void *)NULL, cx, NULL, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
                    gm_b0_1 t137 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t130, t136);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t138 = (void *)((uint8_t *)&F.l4);
                        void * t139 = gm_l0;
                        gm_t88rcucg1b7uk t140 = gm_l1;
                        gm_t53at80pfdus3 t141;
                        gm_f_kind_ghvav22((void *)&t141, t139, GM_CONV(gm_csguankko4lmhd, t140));
                        uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&t141) + 0));
                        uint8_t t143 = (uint8_t)((t142 == ((uint8_t)2ULL)));
                        gm_t9qkh0rsooc8d t144;
                        GM_ST(uint8_t, ((uint8_t *)&t144 + 0), t143);
                        gm_t53at80pfdus3 t145;
                        memset(&t145, 0, sizeof t145);
                        GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)2ULL));
                        gm_b16_8 t146 = gm_f_format_lkeo172((void *)NULL, cx, NULL, t144);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t147 = GM_LD(gm_b16_8, ((uint8_t *)&t146));
                        gm_b0_1 t148 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t138, t147);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t149 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t150 = (uint8_t)(t149 == ((uint8_t)3ULL));
                    if (!t150) {
                        goto gm_lb9;
                    }
                    uint16_t t151 = GM_LD(uint16_t, (((uint8_t *)&gm_l62) + 8));
                    gm_l7 = t151;
                    void * t152 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t153;
                    GM_ST(void *, (uint8_t *)&t153, (void *)(gm_st53sho4849cg));
                    GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(17));
                    gm_b0_1 t154 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t152, t153);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t155 = (void *)((uint8_t *)&F.l4);
                    uint16_t t156 = gm_l7;
                    gm_tu0pangbbaeec t157;
                    GM_ST(uint16_t, ((uint8_t *)&t157 + 0), t156);
                    gm_b16_8 t158 = gm_f_format_ms4f9aj((void *)NULL, cx, NULL, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&t158));
                    gm_b0_1 t160 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t155, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
            }
            {
                {
                    uint8_t t161 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)4ULL));
                    if (!t162) {
                        goto gm_lb10;
                    }
                    void * t163 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t164;
                    GM_ST(void *, (uint8_t *)&t164, (void *)(gm_suvf0cqih9u7i));
                    GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(16));
                    gm_b0_1 t165 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t163, t164);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    {
                        {
                            uint8_t t166 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t167 = (uint8_t)(t166 == ((uint8_t)8ULL));
                            if (!t167) {
                                goto gm_lb13;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t169 = (uint8_t)(t168 == ((uint8_t)9ULL));
                            if (!t169) {
                                goto gm_lb14;
                            }
                            goto gm_lb12;
                        }
gm_lb14:;
                        {
                            uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t171 = (uint8_t)(t170 == ((uint8_t)7ULL));
                            if (!t171) {
                                goto gm_lb15;
                            }
                            goto gm_lb12;
                        }
gm_lb15:;
                        {
                            uint8_t t172 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                            uint8_t t173 = (uint8_t)(t172 == ((uint8_t)16ULL));
                            if (!t173) {
                                goto gm_lb16;
                            }
                            goto gm_lb12;
                        }
gm_lb16:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t174 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t175;
                    GM_ST(void *, (uint8_t *)&t175, (void *)(gm_sa9ktdbn49iui));
                    GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(15));
                    gm_b0_1 t176 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t174, t175);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb11:;
                {
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)10ULL));
                    if (!t178) {
                        goto gm_lb17;
                    }
                    gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l62) + 8) + 4));
                    gm_l8 = t179;
                    void * t180 = gm_l0;
                    gm_t88rcucg1b7uk t181 = gm_l8;
                    gm_b16_8 t182 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t180, t181);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t182;
                    void * t183 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t184;
                    GM_ST(void *, (uint8_t *)&t184, (void *)(gm_sdam23bqvafqn));
                    GM_ST(uintptr_t, (uint8_t *)&t184 + 8, (uintptr_t)(17));
                    gm_b0_1 t185 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t183, t184);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t186 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t187 = gm_l9;
                    gm_tnpifv20irnph t188;
                    GM_ST(gm_b16_8, ((uint8_t *)&t188 + 0), t187);
                    gm_b16_8 t189 = gm_f_format_vsbf5l9((void *)NULL, cx, NULL, t188);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&t189));
                    gm_b0_1 t191 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t186, t190);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb17:;
                {
                    uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t193 = (uint8_t)(t192 == ((uint8_t)11ULL));
                    if (!t193) {
                        goto gm_lb18;
                    }
                    uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                    gm_l10 = t194;
                    gm_t88rcucg1b7uk t195 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l62) + 8) + 8));
                    gm_l11 = t195;
                    void * t196 = gm_l0;
                    gm_t88rcucg1b7uk t197 = gm_l11;
                    gm_b16_8 t198 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t196, t197);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t198;
                    void * t199 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t200;
                    GM_ST(void *, (uint8_t *)&t200, (void *)(gm_s0f7epcithn0r));
                    GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(17));
                    gm_b0_1 t201 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t199, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t202 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t203 = gm_l12;
                    gm_tnpifv20irnph t204;
                    GM_ST(gm_b16_8, ((uint8_t *)&t204 + 0), t203);
                    gm_b16_8 t205 = gm_f_format_vsbf5l9((void *)NULL, cx, NULL, t204);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&t205));
                    gm_b0_1 t207 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t202, t206);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t208 = (void *)((uint8_t *)&F.l4);
                    uint64_t t209 = gm_l10;
                    gm_t4ce0jd3tdro4 t210;
                    GM_ST(uint64_t, ((uint8_t *)&t210 + 0), t209);
                    gm_b16_8 t211 = gm_f_format_km55tit((void *)NULL, cx, NULL, t210);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
                    gm_b0_1 t213 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t208, t212);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t215 = (uint8_t)(t214 == ((uint8_t)12ULL));
                    if (!t215) {
                        goto gm_lb19;
                    }
                    gm_b16_8 t216 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l62) + 8));
                    gm_l13 = t216;
                    gm_b16_8 t217 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l62) + 8) + 16));
                    gm_l14 = t217;
                    void * t218 = gm_l0;
                    gm_t88rcucg1b7uk t219 = gm_l1;
                    gm_b16_8 t220 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t218, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t220;
                    gm_trqfvmjtt4sij t221;
                    gm_f_list_epvducg((void *)&t221, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l16 = t221;
                    gm_b16_8 t222 = gm_l13;
                    gm_l17 = t222;
                    gm_l18 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t223 = gm_l18;
                            uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                            uint8_t t225 = (t223 < t224);
                            if (!t225) {
                                goto gm_lb20;
                            }
                            {
                                uint64_t t226 = gm_l18;
                                void * t227 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                uint64_t t229 = gm_l18;
                                gm_t88rcucg1b7uk t230 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t227) + (uintptr_t)t229 * 4));
                                gm_tlcm4lvu3g1a8 t231;
                                GM_ST(uint32_t, (uint8_t *)&t231 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t231 + 0), t226);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t231 + 8), t230);
                                gm_l63 = t231;
                                {
                                    {
                                        uint64_t t232 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                        gm_l19 = t232;
                                        gm_t88rcucg1b7uk t233 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l63) + 8));
                                        gm_l20 = t233;
                                        void * t234 = gm_l0;
                                        gm_t88rcucg1b7uk t235 = gm_l20;
                                        gm_b16_8 t236 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t234, t235);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l21 = t236;
                                        uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint8_t t238 = (t237 > ((uint64_t)0ULL));
                                        if (t238) {
                                            void * t239 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                            uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint64_t t241 = gm_l19;
                                            if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srckfibkpt681aa, 522, 60);
                                            gm_b16_8 t242 = GM_LD(gm_b16_8, (((uint8_t *)t239) + (uintptr_t)t241 * 16));
                                            gm_b16_8 t243 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t242);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l22 = t243;
                                        } else {
                                            gm_b16_8 t244;
                                            GM_ST(void *, (uint8_t *)&t244, (void *)(gm_s04qus0luoga5));
                                            GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(4));
                                            gm_l22 = t244;
                                        }
                                        void * t245 = (void *)((uint8_t *)&F.l16);
                                        gm_b16_8 t246 = gm_l22;
                                        void * t247 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t249 = gm_l19;
                                        if ((uintptr_t)t249 >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)t249, t248, gm_srckfibkpt681aa, 523, 63);
                                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)t247) + (uintptr_t)t249 * 8));
                                        gm_b16_8 t251 = gm_l21;
                                        gm_tq3m5qgvkpje8 t252;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t252 + 0), t246);
                                        GM_ST(uint64_t, ((uint8_t *)&t252 + 16), t250);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t252 + 24), t251);
                                        gm_b16_8 t253 = gm_f_format_1il5da4((void *)NULL, cx, NULL, &t252);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                                        gm_b0_1 t255 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t245, t254);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb23;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 520, 13);
                                }
gm_lb23:;
                            }
gm_lb22:;
                            uint64_t t256 = gm_l18;
                            uint64_t r257; bool o258 = __builtin_add_overflow(t256, ((uint64_t)1ULL), &r257);
                            uint64_t t259 = r257;
                            gm_l18 = t259;
                        }
                    }
gm_lb20:;
                    void * t260 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t261;
                    GM_ST(void *, (uint8_t *)&t261, (void *)(gm_sc0vbtqan26pc));
                    GM_ST(uintptr_t, (uint8_t *)&t261 + 8, (uintptr_t)(17));
                    gm_b0_1 t262 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t260, t261);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t263 = (void *)((uint8_t *)&F.l4);
                    uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t265 = (t264 > ((uint64_t)0ULL));
                    gm_t9qkh0rsooc8d t266;
                    GM_ST(uint8_t, ((uint8_t *)&t266 + 0), t265);
                    gm_b16_8 t267 = gm_f_format_df9v4jq((void *)NULL, cx, NULL, t266);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t268 = GM_LD(gm_b16_8, ((uint8_t *)&t267));
                    gm_b0_1 t269 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t263, t268);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t270 = gm_l0;
                    gm_b16_8 t271 = gm_l3;
                    gm_b16_8 t272 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                    gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                    void * t274 = (void *)((uint8_t *)&F.l4);
                    gm_b0_1 t275 = gm_f_fields_array_tikg33t((void *)NULL, cx, NULL, t270, t271, t273, t274);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t277 = (uint8_t)(t276 == ((uint8_t)13ULL));
                    if (!t277) {
                        goto gm_lb25;
                    }
                    gm_t88rcucg1b7uk t278 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l62) + 8));
                    gm_l23 = t278;
                    void * t279 = gm_l0;
                    gm_t88rcucg1b7uk t280 = gm_l23;
                    gm_b16_8 t281 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t279, t280);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t281;
                    void * t282 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t283;
                    GM_ST(void *, (uint8_t *)&t283, (void *)(gm_s7qhcf46f682d));
                    GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(20));
                    gm_b0_1 t284 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t282, t283);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t285 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t286 = gm_l24;
                    gm_tnpifv20irnph t287;
                    GM_ST(gm_b16_8, ((uint8_t *)&t287 + 0), t286);
                    gm_b16_8 t288 = gm_f_format_vsbf5l9((void *)NULL, cx, NULL, t287);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t289 = GM_LD(gm_b16_8, ((uint8_t *)&t288));
                    gm_b0_1 t290 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t285, t289);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t291 = gm_l0;
                    void * t292 = GM_LD(void *, ((uint8_t *)t291));
                    gm_t88rcucg1b7uk t293 = gm_l23;
                    uint8_t t294 = gm_f_nullable_pointer_7qfmn6o(t292, GM_CONV(gm_csguankko4lmhd, t293));
                    if (t294) {
                        void * t295 = (void *)((uint8_t *)&F.l4);
                        gm_b16_8 t296;
                        GM_ST(void *, (uint8_t *)&t296, (void *)(gm_sbec11r2rv4ti));
                        GM_ST(uintptr_t, (uint8_t *)&t296 + 8, (uintptr_t)(22));
                        gm_b0_1 t297 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t295, t296);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t298 = (void *)((uint8_t *)&F.l4);
                        void * t299 = gm_l0;
                        gm_t88rcucg1b7uk t300 = gm_l1;
                        gm_b16_8 t301 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t299, t300);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l64 = t301;
                        void * t302 = GM_LD(void *, ((uint8_t *)&gm_l64));
                        uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l64) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t303, gm_srckfibkpt681aa, 536, 55);
                        uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)t302) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_t4ce0jd3tdro4 t305;
                        GM_ST(uint64_t, ((uint8_t *)&t305 + 0), t304);
                        gm_b16_8 t306 = gm_f_format_9117rt8((void *)NULL, cx, NULL, t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&t306));
                        gm_b0_1 t308 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t298, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
gm_lb25:;
                {
                    uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                    uint8_t t310 = (uint8_t)(t309 == ((uint8_t)14ULL));
                    if (!t310) {
                        goto gm_lb26;
                    }
                    gm_t88rcucg1b7uk t311 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l62) + 8));
                    gm_l25 = t311;
                    gm_t88rcucg1b7uk t312 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l62) + 8) + 4));
                    gm_l26 = t312;
                    void * t313 = gm_l0;
                    gm_t88rcucg1b7uk t314 = gm_l25;
                    gm_b16_8 t315 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t313, t314);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t315;
                    void * t316 = gm_l0;
                    gm_t88rcucg1b7uk t317 = gm_l26;
                    gm_b16_8 t318 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t316, t317);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l28 = t318;
                    void * t319 = gm_l0;
                    gm_t88rcucg1b7uk t320 = gm_l1;
                    gm_b16_8 t321 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t319, t320);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t321;
                    void * t322 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t323;
                    GM_ST(void *, (uint8_t *)&t323, (void *)(gm_shrq42dntcbrd));
                    GM_ST(uintptr_t, (uint8_t *)&t323 + 8, (uintptr_t)(18));
                    gm_b0_1 t324 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t322, t323);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t325 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t326 = gm_l28;
                    gm_tnpifv20irnph t327;
                    GM_ST(gm_b16_8, ((uint8_t *)&t327 + 0), t326);
                    gm_b16_8 t328 = gm_f_format_vsbf5l9((void *)NULL, cx, NULL, t327);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t329 = GM_LD(gm_b16_8, ((uint8_t *)&t328));
                    gm_b0_1 t330 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t325, t329);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t331 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t332 = gm_l27;
                    gm_tnpifv20irnph t333;
                    GM_ST(gm_b16_8, ((uint8_t *)&t333 + 0), t332);
                    gm_b16_8 t334 = gm_f_format_s44fp1q((void *)NULL, cx, NULL, t333);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                    gm_b0_1 t336 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t331, t335);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t337 = (void *)((uint8_t *)&F.l4);
                    void * t338 = GM_LD(void *, ((uint8_t *)&gm_l29));
                    uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t339)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t339, gm_srckfibkpt681aa, 546, 50);
                    uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)t338) + (uintptr_t)((uint64_t)0ULL) * 8));
                    gm_t4ce0jd3tdro4 t341;
                    GM_ST(uint64_t, ((uint8_t *)&t341 + 0), t340);
                    gm_b16_8 t342 = gm_f_format_4v9fh5b((void *)NULL, cx, NULL, t341);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t343 = GM_LD(gm_b16_8, ((uint8_t *)&t342));
                    gm_b0_1 t344 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t337, t343);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t345 = (void *)((uint8_t *)&F.l4);
                    void * t346 = GM_LD(void *, ((uint8_t *)&gm_l29));
                    uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t347, gm_srckfibkpt681aa, 547, 54);
                    uint64_t t348 = GM_LD(uint64_t, (((uint8_t *)t346) + (uintptr_t)((uint64_t)1ULL) * 8));
                    gm_t4ce0jd3tdro4 t349;
                    GM_ST(uint64_t, ((uint8_t *)&t349 + 0), t348);
                    gm_b16_8 t350 = gm_f_format_io38sjt((void *)NULL, cx, NULL, t349);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t351 = GM_LD(gm_b16_8, ((uint8_t *)&t350));
                    gm_b0_1 t352 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t345, t351);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb26:;
            }
            {
                {
                    {
                        uint8_t t353 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                        uint8_t t354 = (uint8_t)(t353 == ((uint8_t)17ULL));
                        if (!t354) {
                            goto gm_lb27;
                        }
                        uint32_t t355 = GM_LD(uint32_t, (((uint8_t *)&gm_l62) + 8));
                        gm_l30 = t355;
                        void * t356 = gm_l0;
                        void * t357 = GM_LD(void *, ((uint8_t *)t356));
                        void * t358 = GM_LD(void *, (((uint8_t *)t357) + 1088));
                        uint64_t t359 = GM_LD(uint64_t, ((((uint8_t *)t357) + 1088) + 8));
                        uint32_t t360 = gm_l30;
                        if ((uintptr_t)t360 >= (uintptr_t)(t359)) gm_trap_index((uintptr_t)t360, t359, gm_srckfibkpt681aa, 550, 21);
                        void * t361 = (void *)(((uint8_t *)t358) + (uintptr_t)t360 * 208);
                        gm_l31 = t361;
                        void * t362 = (void *)((uint8_t *)&F.l4);
                        void * t363 = gm_l31;
                        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)t363));
                        gm_b16_8 t365 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t364);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t366;
                        GM_ST(gm_b16_8, ((uint8_t *)&t366 + 0), t365);
                        gm_b16_8 t367 = gm_f_format_nbg44fl((void *)NULL, cx, NULL, t366);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t368 = GM_LD(gm_b16_8, ((uint8_t *)&t367));
                        gm_b0_1 t369 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t362, t368);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t370 = gm_l31;
                        {
                            {
                                {
                                    uint8_t t371 = GM_LD(uint8_t, ((((uint8_t *)t370) + 24) + 0));
                                    uint8_t t372 = (uint8_t)(t371 == ((uint8_t)0ULL));
                                    if (!t372) {
                                        goto gm_lb29;
                                    }
                                    memmove(((uint8_t *)&F.l32), ((((uint8_t *)t370) + 24) + 8), 48);
                                    {
                                        {
                                            uint8_t t373 = (uint8_t)(((((uint8_t *)&F.l32) + 40))[4] != 0);
                                            if (t373) {
                                                goto gm_lb31;
                                            }
                                            gm_l65 = ((uint8_t)1);
                                            goto gm_lb30;
                                        }
gm_lb31:;
                                        {
                                            gm_l65 = ((uint8_t)0);
                                            goto gm_lb30;
                                        }
gm_lb32:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 554, 24);
                                    }
gm_lb30:;
                                    uint8_t t374 = gm_l65;
                                    if (t374) {
                                        void * t375 = gm_l0;
                                        gm_t88rcucg1b7uk t376 = gm_l1;
                                        gm_b16_8 t377 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t375, t376);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l33 = t377;
                                        gm_trqfvmjtt4sij t378;
                                        gm_f_list_epvducg((void *)&t378, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l34 = t378;
                                        gm_b16_8 t379 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_b16_8 t380 = GM_LD(gm_b16_8, ((uint8_t *)&t379));
                                        gm_l35 = t380;
                                        gm_l36 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t381 = gm_l36;
                                                uint64_t t382 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                uint8_t t383 = (t381 < t382);
                                                if (!t383) {
                                                    goto gm_lb33;
                                                }
                                                {
                                                    {
                                                        uint64_t t384 = gm_l36;
                                                        void * t385 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                        uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                        uint64_t t387 = gm_l36;
                                                        gm_t0mglksrkfa5e t388 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t385) + (uintptr_t)t387 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l66 + 0), t384);
                                                        GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l66 + 8), t388);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t389 = GM_LD(uint64_t, ((uint8_t *)&gm_l66));
                                                            gm_l37 = t389;
                                                            {
                                                                memmove(((uint8_t *)&F.l38), (((uint8_t *)&gm_l66) + 8), 40);
                                                            }
                                                            void * t390 = gm_l0;
                                                            gm_t88rcucg1b7uk t391 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l38) + 16));
                                                            gm_b16_8 t392 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t390, t391);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l39 = t392;
                                                            {
                                                                void * t393 = (void *)((uint8_t *)&F.l34);
                                                                gm_b16_8 t394 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                                                                gm_b16_8 t395 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t394);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                void * t396 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                uint64_t t397 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                uint64_t t398 = gm_l37;
                                                                if ((uintptr_t)t398 >= (uintptr_t)(t397)) gm_trap_index((uintptr_t)t398, t397, gm_srckfibkpt681aa, 559, 88);
                                                                uint64_t t399 = GM_LD(uint64_t, (((uint8_t *)t396) + (uintptr_t)t398 * 8));
                                                                gm_b16_8 t400 = gm_l39;
                                                                gm_tq3m5qgvkpje8 t401;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t401 + 0), t395);
                                                                GM_ST(uint64_t, ((uint8_t *)&t401 + 16), t399);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t401 + 24), t400);
                                                                gm_b16_8 t402 = gm_f_format_1il5da4((void *)NULL, cx, NULL, &t401);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t403 = GM_LD(gm_b16_8, ((uint8_t *)&t402));
                                                                gm_b0_1 t404 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t393, t403);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            goto gm_lb36;
                                                        }
gm_lb37:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 557, 25);
                                                    }
gm_lb36:;
                                                }
gm_lb35:;
                                                uint64_t t405 = gm_l36;
                                                uint64_t r406; bool o407 = __builtin_add_overflow(t405, ((uint64_t)1ULL), &r406);
                                                uint64_t t408 = r406;
                                                gm_l36 = t408;
                                            }
                                        }
gm_lb33:;
                                        void * t409 = (void *)((uint8_t *)&F.l4);
                                        gm_b16_8 t410;
                                        GM_ST(void *, (uint8_t *)&t410, (void *)(gm_slad86501rp5c));
                                        GM_ST(uintptr_t, (uint8_t *)&t410 + 8, (uintptr_t)(18));
                                        gm_b0_1 t411 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t409, t410);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t412 = gm_l0;
                                        gm_b16_8 t413 = gm_l3;
                                        gm_b16_8 t414 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                        gm_b16_8 t415 = GM_LD(gm_b16_8, ((uint8_t *)&t414));
                                        void * t416 = (void *)((uint8_t *)&F.l4);
                                        gm_b0_1 t417 = gm_f_fields_array_tikg33t((void *)NULL, cx, NULL, t412, t413, t415, t416);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        {
                                            void * t418 = gm_l0;
                                            gm_t88rcucg1b7uk t419 = gm_l1;
                                            gm_f_bits_layout_23rect9((void *)&gm_l67, (void *)NULL, cx, NULL, t418, t419);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t420 = (uint8_t)((((uint8_t *)&gm_l67))[24] != 0);
                                        if (!t420) gm_trap("unwrap of null", gm_srckfibkpt681aa, 564, 31);
                                        {
                                            memmove(((uint8_t *)&gm_l40), ((uint8_t *)&gm_l67), 24);
                                        }
                                        {
                                            gm_trqfvmjtt4sij t421;
                                            gm_f_list_epvducg((void *)&t421, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l41 = t421;
                                        }
                                        gm_b16_8 t422 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_b16_8 t423 = GM_LD(gm_b16_8, ((uint8_t *)&t422));
                                        gm_l42 = t423;
                                        gm_l43 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t424 = gm_l43;
                                                uint64_t t425 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                uint8_t t426 = (t424 < t425);
                                                if (!t426) {
                                                    goto gm_lb38;
                                                }
                                                {
                                                    {
                                                        uint64_t t427 = gm_l43;
                                                        void * t428 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                        uint64_t t429 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                        uint64_t t430 = gm_l43;
                                                        gm_t0mglksrkfa5e t431 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t428) + (uintptr_t)t430 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l68 + 0), t427);
                                                        GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l68 + 8), t431);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t432 = GM_LD(uint64_t, ((uint8_t *)&gm_l68));
                                                            gm_l44 = t432;
                                                            {
                                                                memmove(((uint8_t *)&F.l45), (((uint8_t *)&gm_l68) + 8), 40);
                                                            }
                                                            void * t433 = GM_LD(void *, (((uint8_t *)&gm_l40) + 8));
                                                            uint64_t t434 = GM_LD(uint64_t, ((((uint8_t *)&gm_l40) + 8) + 8));
                                                            uint64_t t435 = gm_l44;
                                                            if ((uintptr_t)t435 >= (uintptr_t)(t434)) gm_trap_index((uintptr_t)t435, t434, gm_srckfibkpt681aa, 567, 35);
                                                            gm_tov4mtrfp5e7v t436 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)t433) + (uintptr_t)t435 * 12));
                                                            gm_l46 = t436;
                                                            void * t437 = gm_l0;
                                                            gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l46) + 8));
                                                            gm_b16_8 t439 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t437, t438);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l47 = t439;
                                                            {
                                                                void * t440 = (void *)((uint8_t *)&F.l41);
                                                                gm_b16_8 t441 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
                                                                gm_b16_8 t442 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t441);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint32_t t443 = GM_LD(uint32_t, ((uint8_t *)&gm_l46));
                                                                gm_b16_8 t444 = gm_l47;
                                                                gm_temv198mna2jp t445;
                                                                GM_ST(uint32_t, (uint8_t *)&t445 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t445 + 0), t442);
                                                                GM_ST(uint32_t, ((uint8_t *)&t445 + 16), t443);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t445 + 24), t444);
                                                                gm_b16_8 t446 = gm_f_format_n3gtmrf((void *)NULL, cx, NULL, &t445);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t447 = GM_LD(gm_b16_8, ((uint8_t *)&t446));
                                                                gm_b0_1 t448 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t440, t447);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            goto gm_lb41;
                                                        }
gm_lb42:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 566, 25);
                                                    }
gm_lb41:;
                                                }
gm_lb40:;
                                                uint64_t t449 = gm_l43;
                                                uint64_t r450; bool o451 = __builtin_add_overflow(t449, ((uint64_t)1ULL), &r450);
                                                uint64_t t452 = r450;
                                                gm_l43 = t452;
                                            }
                                        }
gm_lb38:;
                                        void * t453 = (void *)((uint8_t *)&F.l4);
                                        gm_b16_8 t454;
                                        GM_ST(void *, (uint8_t *)&t454, (void *)(gm_s76d71nockpip));
                                        GM_ST(uintptr_t, (uint8_t *)&t454 + 8, (uintptr_t)(16));
                                        gm_b0_1 t455 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t453, t454);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t456 = (void *)((uint8_t *)&F.l4);
                                        void * t457 = gm_l0;
                                        gm_t88rcucg1b7uk t458 = gm_l1;
                                        uint32_t t459 = gm_f_bit_width_u86m8ir((void *)NULL, cx, NULL, t457, t458);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t88rcucg1b7uk t460;
                                        GM_ST(uint32_t, ((uint8_t *)&t460 + 0), t459);
                                        gm_b16_8 t461 = gm_f_format_ch41dev((void *)NULL, cx, NULL, t460);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t462 = GM_LD(gm_b16_8, ((uint8_t *)&t461));
                                        gm_b0_1 t463 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t456, t462);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t464 = gm_l0;
                                        gm_b16_8 t465 = gm_l3;
                                        gm_b16_8 t466 = GM_LD(gm_b16_8, ((uint8_t *)&F.l41));
                                        gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&t466));
                                        void * t468 = (void *)((uint8_t *)&F.l4);
                                        gm_b0_1 t469 = gm_f_fields_array_tikg33t((void *)NULL, cx, NULL, t464, t465, t467, t468);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb28;
                                }
gm_lb29:;
                            }
                            {
                                {
                                    uint8_t t470 = GM_LD(uint8_t, ((((uint8_t *)t370) + 24) + 0));
                                    uint8_t t471 = (uint8_t)(t470 == ((uint8_t)1ULL));
                                    if (!t471) {
                                        goto gm_lb43;
                                    }
                                    gm_t88rcucg1b7uk t472 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t370) + 24) + 8));
                                    gm_l48 = t472;
                                    gm_b16_8 t473 = GM_LD(gm_b16_8, (((((uint8_t *)t370) + 24) + 8) + 8));
                                    gm_l49 = t473;
                                    void * t474 = gm_l0;
                                    gm_t88rcucg1b7uk t475 = gm_l1;
                                    gm_b16_8 t476 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t474, t475);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l50 = t476;
                                    {
                                        gm_trqfvmjtt4sij t477;
                                        gm_f_list_epvducg((void *)&t477, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l51 = t477;
                                    }
                                    gm_b16_8 t478 = gm_l49;
                                    gm_l52 = t478;
                                    gm_l53 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t479 = gm_l53;
                                            uint64_t t480 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                            uint8_t t481 = (t479 < t480);
                                            if (!t481) {
                                                goto gm_lb44;
                                            }
                                            {
                                                void * t482 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                                uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                                uint64_t t484 = gm_l53;
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l54), (((uint8_t *)t482) + (uintptr_t)t484 * 72), 72);
                                                        }
                                                        {
                                                            {
                                                                uint8_t t485 = (uint8_t)(((((uint8_t *)&F.l54) + 16))[4] != 0);
                                                                if (!t485) {
                                                                    goto gm_lb50;
                                                                }
                                                                gm_t88rcucg1b7uk t486 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l54) + 16));
                                                                gm_l55 = t486;
                                                                void * t487 = gm_l0;
                                                                gm_t88rcucg1b7uk t488 = gm_l55;
                                                                gm_b16_8 t489 = gm_f_desc_0cag2kq((void *)NULL, cx, NULL, t487, t488);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l56 = t489;
                                                                goto gm_lb49;
                                                            }
gm_lb50:;
                                                            gm_b16_8 t490;
                                                            GM_ST(void *, (uint8_t *)&t490, (void *)(gm_s04qus0luoga5));
                                                            GM_ST(uintptr_t, (uint8_t *)&t490 + 8, (uintptr_t)(4));
                                                            gm_l56 = t490;
                                                        }
gm_lb49:;
                                                        {
                                                            void * t491 = (void *)((uint8_t *)&F.l51);
                                                            gm_b16_8 t492 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                                            gm_b16_8 t493 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t492);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t494 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)&F.l54) + 24)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t495 = gm_l56;
                                                            gm_tfeab279c16rr t496;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t496 + 0), t493);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t496 + 16), t494);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t496 + 32), t495);
                                                            gm_b16_8 t497 = gm_f_format_aqb9tiu((void *)NULL, cx, NULL, &t496);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t498 = GM_LD(gm_b16_8, ((uint8_t *)&t497));
                                                            gm_b0_1 t499 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t491, t498);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb47;
                                                    }
gm_lb48:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 579, 21);
                                                }
gm_lb47:;
                                            }
gm_lb46:;
                                            uint64_t t500 = gm_l53;
                                            uint64_t r501; bool o502 = __builtin_add_overflow(t500, ((uint64_t)1ULL), &r501);
                                            uint64_t t503 = r501;
                                            gm_l53 = t503;
                                        }
                                    }
gm_lb44:;
                                    {
                                        void * t504 = gm_l0;
                                        void * t505 = (void *)(((uint8_t *)t504) + 328);
                                        gm_b16_8 t506 = gm_l3;
                                        gm_b16_8 t507 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                        gm_b16_8 t508 = GM_LD(gm_b16_8, ((uint8_t *)&t507));
                                        gm_b16_8 t509;
                                        GM_ST(void *, (uint8_t *)&t509, (void *)(gm_sg5gdnrith2i6));
                                        GM_ST(uintptr_t, (uint8_t *)&t509 + 8, (uintptr_t)(2));
                                        gm_b16_8 t510 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t508, t509);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t6j6smj7qoctu t511;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t511 + 0), t506);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t511 + 16), t510);
                                        gm_b0_1 t512 = gm_f_write_r7au1ks((void *)NULL, cx, NULL, t505, &t511);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t513 = (void *)((uint8_t *)&F.l4);
                                    gm_b16_8 t514;
                                    GM_ST(void *, (uint8_t *)&t514, (void *)(gm_s58f7dj21gtf9));
                                    GM_ST(uintptr_t, (uint8_t *)&t514 + 8, (uintptr_t)(17));
                                    gm_b0_1 t515 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t513, t514);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t516 = (void *)((uint8_t *)&F.l4);
                                    uint64_t t517 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                    gm_t4ce0jd3tdro4 t518;
                                    GM_ST(uint64_t, ((uint8_t *)&t518 + 0), t517);
                                    gm_b16_8 t519 = gm_f_format_ktg7ckd((void *)NULL, cx, NULL, t518);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t520 = GM_LD(gm_b16_8, ((uint8_t *)&t519));
                                    gm_b0_1 t521 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t516, t520);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t522 = (void *)((uint8_t *)&F.l4);
                                    gm_b16_8 t523 = gm_l3;
                                    gm_tnpifv20irnph t524;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t524 + 0), t523);
                                    gm_b16_8 t525 = gm_f_format_ka5ced8((void *)NULL, cx, NULL, t524);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t526 = GM_LD(gm_b16_8, ((uint8_t *)&t525));
                                    gm_b0_1 t527 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t522, t526);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t528 = (void *)((uint8_t *)&F.l4);
                                    void * t529 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                    uint64_t t530 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t530)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t530, gm_srckfibkpt681aa, 587, 58);
                                    uint64_t t531 = GM_LD(uint64_t, (((uint8_t *)t529) + (uintptr_t)((uint64_t)0ULL) * 8));
                                    gm_t4ce0jd3tdro4 t532;
                                    GM_ST(uint64_t, ((uint8_t *)&t532 + 0), t531);
                                    gm_b16_8 t533 = gm_f_format_4v9fh5b((void *)NULL, cx, NULL, t532);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t534 = GM_LD(gm_b16_8, ((uint8_t *)&t533));
                                    gm_b0_1 t535 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t528, t534);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t536 = (void *)((uint8_t *)&F.l4);
                                    uint64_t t537 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                    uint8_t t538 = (t537 > ((uint64_t)1ULL));
                                    if (t538) {
                                        void * t539 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                        uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                        uint64_t t541 = GM_LD(uint64_t, (((uint8_t *)t539) + (uintptr_t)((uint64_t)1ULL) * 8));
                                        gm_l69 = t541;
                                    } else {
                                        gm_l69 = ((uint64_t)0ULL);
                                    }
                                    uint64_t t542 = gm_l69;
                                    gm_t4ce0jd3tdro4 t543;
                                    GM_ST(uint64_t, ((uint8_t *)&t543 + 0), t542);
                                    gm_b16_8 t544 = gm_f_format_io38sjt((void *)NULL, cx, NULL, t543);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t545 = GM_LD(gm_b16_8, ((uint8_t *)&t544));
                                    gm_b0_1 t546 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t536, t545);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t547 = (void *)((uint8_t *)&F.l4);
                                    void * t548 = gm_l0;
                                    gm_t88rcucg1b7uk t549 = gm_l48;
                                    uint64_t t550 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t548, t549);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t4ce0jd3tdro4 t551;
                                    GM_ST(uint64_t, ((uint8_t *)&t551 + 0), t550);
                                    gm_b16_8 t552 = gm_f_format_tbvfjdi((void *)NULL, cx, NULL, t551);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t553 = GM_LD(gm_b16_8, ((uint8_t *)&t552));
                                    gm_b0_1 t554 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t547, t553);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t555 = (void *)((uint8_t *)&F.l4);
                                    void * t556 = gm_l0;
                                    gm_t88rcucg1b7uk t557 = gm_l48;
                                    uint32_t t558 = gm_f_bit_width_u86m8ir((void *)NULL, cx, NULL, t556, t557);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t88rcucg1b7uk t559;
                                    GM_ST(uint32_t, ((uint8_t *)&t559 + 0), t558);
                                    gm_b16_8 t560 = gm_f_format_ch41dev((void *)NULL, cx, NULL, t559);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t561 = GM_LD(gm_b16_8, ((uint8_t *)&t560));
                                    gm_b0_1 t562 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t555, t561);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t563 = (void *)((uint8_t *)&F.l4);
                                    void * t564 = gm_l0;
                                    gm_t88rcucg1b7uk t565 = gm_l48;
                                    uint8_t t566 = gm_f_is_signed_integer_ige9b74(t564, GM_CONV(gm_csguankko4lmhd, t565));
                                    gm_t9qkh0rsooc8d t567;
                                    GM_ST(uint8_t, ((uint8_t *)&t567 + 0), t566);
                                    gm_b16_8 t568 = gm_f_format_onn3qvb((void *)NULL, cx, NULL, t567);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t569 = GM_LD(gm_b16_8, ((uint8_t *)&t568));
                                    gm_b0_1 t570 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t563, t569);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb28;
                                }
gm_lb43:;
                            }
                            {
                                {
                                    uint8_t t571 = GM_LD(uint8_t, ((((uint8_t *)t370) + 24) + 0));
                                    uint8_t t572 = (uint8_t)(t571 == ((uint8_t)2ULL));
                                    if (!t572) {
                                        goto gm_lb51;
                                    }
                                    void * t573 = (void *)((uint8_t *)&F.l4);
                                    gm_b16_8 t574;
                                    GM_ST(void *, (uint8_t *)&t574, (void *)(gm_spi406027g4jo));
                                    GM_ST(uintptr_t, (uint8_t *)&t574 + 8, (uintptr_t)(18));
                                    gm_b0_1 t575 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t573, t574);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t576 = (void *)((uint8_t *)&F.l4);
                                    void * t577 = gm_l31;
                                    gm_b16_8 t578 = GM_LD(gm_b16_8, ((uint8_t *)t577));
                                    gm_tnpifv20irnph t579;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t579 + 0), t578);
                                    gm_b16_8 t580 = gm_f_format_gkjg5ld((void *)NULL, cx, NULL, t579);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t581 = GM_LD(gm_b16_8, ((uint8_t *)&t580));
                                    gm_b16_8 t582 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t581);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t583;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t583 + 0), t582);
                                    gm_b16_8 t584 = gm_f_format_nbg44fl((void *)NULL, cx, NULL, t583);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t585 = GM_LD(gm_b16_8, ((uint8_t *)&t584));
                                    gm_b0_1 t586 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t576, t585);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb28;
                                }
gm_lb51:;
                                gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 552, 13);
                            }
                        }
gm_lb28:;
                    }
                    {
                        goto gm_lb3;
                    }
                }
gm_lb27:;
            }
            {
                {
                    void * t587 = (void *)((uint8_t *)&F.l4);
                    gm_b16_8 t588;
                    GM_ST(void *, (uint8_t *)&t588, (void *)(gm_spi406027g4jo));
                    GM_ST(uintptr_t, (uint8_t *)&t588 + 8, (uintptr_t)(18));
                    gm_b0_1 t589 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t587, t588);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t590 = (void *)((uint8_t *)&F.l4);
                    void * t591 = gm_l0;
                    gm_t88rcucg1b7uk t592 = gm_l1;
                    gm_b16_8 t593 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t591, t592);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t594;
                    GM_ST(gm_b16_8, ((uint8_t *)&t594 + 0), t593);
                    gm_b16_8 t595 = gm_f_format_gkjg5ld((void *)NULL, cx, NULL, t594);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t596 = GM_LD(gm_b16_8, ((uint8_t *)&t595));
                    gm_b16_8 t597 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t596);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t598;
                    GM_ST(gm_b16_8, ((uint8_t *)&t598 + 0), t597);
                    gm_b16_8 t599 = gm_f_format_nbg44fl((void *)NULL, cx, NULL, t598);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t600 = GM_LD(gm_b16_8, ((uint8_t *)&t599));
                    gm_b0_1 t601 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t590, t600);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb52:;
                gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 489, 5);
            }
        }
gm_lb3:;
    }
    {
        gm_trqfvmjtt4sij t602;
        gm_f_list_epvducg((void *)&t602, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l57 = t602;
        gm_b16_8 t603 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_l58 = t603;
        gm_l59 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t604 = gm_l59;
                uint64_t t605 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                uint8_t t606 = (t604 < t605);
                if (!t606) {
                    goto gm_lb53;
                }
                {
                    void * t607 = GM_LD(void *, ((uint8_t *)&gm_l58));
                    uint64_t t608 = GM_LD(uint64_t, (((uint8_t *)&gm_l58) + 8));
                    uint64_t t609 = gm_l59;
                    {
                        {
                            gm_b16_8 t610 = GM_LD(gm_b16_8, (((uint8_t *)t607) + (uintptr_t)t609 * 16));
                            gm_l60 = t610;
                            void * t611 = (void *)((uint8_t *)&F.l57);
                            gm_b16_8 t612 = gm_l60;
                            gm_b16_8 t613;
                            GM_ST(void *, (uint8_t *)&t613, (void *)(gm_sl3q52ep6aa53));
                            GM_ST(uintptr_t, (uint8_t *)&t613 + 8, (uintptr_t)(1));
                            uint8_t t614 = gm_f_starts_with_6vvt01e(t612, t613);
                            if (t614) {
                                gm_b16_8 t615 = gm_l60;
                                gm_l70 = t615;
                            } else {
                                gm_b16_8 t616 = gm_l60;
                                gm_tnpifv20irnph t617;
                                GM_ST(gm_b16_8, ((uint8_t *)&t617 + 0), t616);
                                gm_b16_8 t618 = gm_f_format_g0ibdjv((void *)NULL, cx, NULL, t617);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t619 = GM_LD(gm_b16_8, ((uint8_t *)&t618));
                                gm_l70 = t619;
                            }
                            gm_b16_8 t620 = gm_l70;
                            gm_b0_1 t621 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t611, t620);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 605, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t622 = gm_l59;
                uint64_t r623; bool o624 = __builtin_add_overflow(t622, ((uint64_t)1ULL), &r623);
                uint64_t t625 = r623;
                gm_l59 = t625;
            }
        }
gm_lb53:;
        void * t626 = gm_l0;
        void * t627 = (void *)(((uint8_t *)t626) + 368);
        gm_b16_8 t628 = gm_l3;
        gm_b16_8 t629 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
        gm_b16_8 t630 = GM_LD(gm_b16_8, ((uint8_t *)&t629));
        gm_b16_8 t631;
        GM_ST(void *, (uint8_t *)&t631, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t631 + 8, (uintptr_t)(2));
        gm_b16_8 t632 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t630, t631);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t633;
        GM_ST(gm_b16_8, ((uint8_t *)&t633 + 0), t628);
        GM_ST(gm_b16_8, ((uint8_t *)&t633 + 16), t632);
        gm_b0_1 t634 = gm_f_write_uf08lpv((void *)NULL, cx, NULL, t627, &t633);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t635 = gm_l3;
        gm_tnpifv20irnph t636;
        GM_ST(gm_b16_8, ((uint8_t *)&t636 + 0), t635);
        gm_b16_8 t637 = gm_f_format_h6b2ofo((void *)NULL, cx, NULL, t636);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t638 = GM_LD(gm_b16_8, ((uint8_t *)&t637));
        F.ret = t638;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_descriptors_fnnm3h1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_field_cty_nfj8rcv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_field_cty_nfj8rcv F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* len */
    gm_t88rcucg1b7uk gm_l3; /* elem */
    gm_t6j6smj7qoctu gm_l4; /* inner */
    gm_b16_8 gm_l5; /* m */
    GM_STACK_CHECK(&F, 693u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5v8n6qrn4rh4 gm_l6;
    gm_ttu09lij36f8c gm_l7;
    gm_t53at80pfdus3 gm_l8;
    gm_ttu09lij36f8c gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    {
        void * t18 = gm_l0;
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_f_repr_53quqki((void *)&gm_l6, (void *)NULL, cx, NULL, t18, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)2ULL));
            if (!t21) {
                goto gm_lb2;
            }
            {
                gm_b16_8 t22;
                GM_ST(void *, (uint8_t *)&t22, (void *)(gm_snokcvhtidt97));
                GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(5));
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(0));
                gm_t6j6smj7qoctu t24;
                GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t22);
                GM_ST(gm_b16_8, ((uint8_t *)&t24 + 16), t23);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
                GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t24);
                ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
                    if (!t26) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                    if (!t28) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)3ULL));
                    if (!t30) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            {
                void * t31 = gm_l0;
                gm_t88rcucg1b7uk t32 = gm_l1;
                gm_b16_8 t33 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t34;
                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(0));
                gm_t6j6smj7qoctu t35;
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t33);
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 16), t34);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
                GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t35);
                ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)4ULL));
                    if (!t37) {
                        goto gm_lb10;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)5ULL));
                    if (!t39) {
                        goto gm_lb11;
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                goto gm_lb8;
            }
gm_lb9:;
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
gm_lb8:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)6ULL));
            if (!t41) {
                goto gm_lb12;
            }
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 414, 5);
    }
gm_lb1:;
    {
        void * t42 = gm_l0;
        gm_t88rcucg1b7uk t43 = gm_l1;
        gm_f_kind_ghvav22((void *)&gm_l8, t42, GM_CONV(gm_csguankko4lmhd, t43));
    }
    {
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)11ULL));
            if (!t45) {
                goto gm_lb14;
            }
            uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            gm_l2 = t46;
            gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l8) + 8) + 8));
            gm_l3 = t47;
            uint64_t t48 = gm_l2;
            uint8_t t49 = ((t48 == ((uint64_t)0ULL)));
            if (t49) {
                memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                goto gm_fdone;
            }
            {
                void * t50 = gm_l0;
                gm_t88rcucg1b7uk t51 = gm_l3;
                gm_f_field_cty_nfj8rcv((void *)&gm_l9, (void *)NULL, cx, NULL, t50, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l9))[32] != 0);
            if (t52) {
                memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l9), 32);
            } else {
                memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                goto gm_fdone;
            }
            {
                gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                uint64_t t54 = gm_l2;
                gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 16));
                gm_tf1bjg81u0glv t56;
                GM_ST(uint64_t, ((uint8_t *)&t56 + 0), t54);
                GM_ST(gm_b16_8, ((uint8_t *)&t56 + 8), t55);
                gm_b16_8 t57 = gm_f_format_6a91mh8((void *)NULL, cx, NULL, &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                gm_t6j6smj7qoctu t59;
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t53);
                GM_ST(gm_b16_8, ((uint8_t *)&t59 + 16), t58);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
                GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t59);
                ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
                goto gm_fdone;
            }
        }
gm_lb14:;
        {
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)17ULL));
            if (!t61) {
                goto gm_lb15;
            }
            {
                void * t62 = gm_l0;
                gm_t88rcucg1b7uk t63 = gm_l1;
                gm_f_mirror_lcjegsf((void *)&gm_l10, (void *)NULL, cx, NULL, t62, t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t64) {
                gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l5 = t65;
            } else {
                memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
                goto gm_fdone;
            }
            {
                gm_b16_8 t66 = gm_l5;
                gm_b16_8 t67;
                GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(0));
                gm_t6j6smj7qoctu t68;
                GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t66);
                GM_ST(gm_b16_8, ((uint8_t *)&t68 + 16), t67);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
                GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t68);
                ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
                goto gm_fdone;
            }
        }
gm_lb15:;
        {
            memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
            goto gm_fdone;
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 420, 5);
    }
gm_lb13:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fields_array_tikg33t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_fields_array_tikg33t F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* i */
    gm_b16_8 gm_l2; /* parts */
    void * gm_l3; /* f */
    GM_STACK_CHECK(&F, 321u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        void * t4 = gm_l3;
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_so3qrsvnd4euf));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(11));
        gm_b0_1 t6 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 328);
    gm_b16_8 t9 = gm_l1;
    gm_b16_8 t10 = gm_l2;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sg5gdnrith2i6));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(2));
    gm_b16_8 t12 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t13;
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t9);
    GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
    gm_b0_1 t14 = gm_f_write_3mmgun5((void *)NULL, cx, NULL, t8, &t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = gm_l3;
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_t4ce0jd3tdro4 t17;
    GM_ST(uint64_t, ((uint8_t *)&t17 + 0), t16);
    gm_b16_8 t18 = gm_f_format_aiomp5b((void *)NULL, cx, NULL, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
    gm_b0_1 t20 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t15, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t21 = gm_l3;
    gm_b16_8 t22 = gm_l1;
    gm_tnpifv20irnph t23;
    GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
    gm_b16_8 t24 = gm_f_format_s51nisc((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
    gm_b0_1 t26 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t21, t25);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_int_cty_s62af0i(uint8_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_cty_s62af0i F;
    uint8_t gm_l0; /* signed */
    uint64_t gm_l1; /* storage */
    GM_STACK_CHECK_SHALLOW(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    gm_b16_8 gm_l3;
    gm_b16_8 gm_l4;
    gm_b16_8 gm_l5;
    gm_b16_8 gm_l6;
    gm_b16_8 gm_l7;
    {
        {
            uint64_t t8 = gm_l1;
            uint8_t t9 = ((t8 == ((uint64_t)1ULL)));
            if (!t9) {
                goto gm_lb2;
            }
            uint8_t t10 = gm_l0;
            if (t10) {
                gm_b16_8 t11;
                GM_ST(void *, (uint8_t *)&t11, (void *)(gm_suuq26jjqhul4));
                GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(6));
                gm_l3 = t11;
            } else {
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s9grtrvtmi962));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(7));
                gm_l3 = t12;
            }
            gm_b16_8 t13 = gm_l3;
            gm_l2 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint64_t t14 = gm_l1;
            uint8_t t15 = ((t14 == ((uint64_t)2ULL)));
            if (!t15) {
                goto gm_lb3;
            }
            uint8_t t16 = gm_l0;
            if (t16) {
                gm_b16_8 t17;
                GM_ST(void *, (uint8_t *)&t17, (void *)(gm_std3g89n1j9ln));
                GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(7));
                gm_l4 = t17;
            } else {
                gm_b16_8 t18;
                GM_ST(void *, (uint8_t *)&t18, (void *)(gm_suggn3kp9dfmg));
                GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(8));
                gm_l4 = t18;
            }
            gm_b16_8 t19 = gm_l4;
            gm_l2 = t19;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint64_t t20 = gm_l1;
            uint8_t t21 = ((t20 == ((uint64_t)4ULL)));
            if (!t21) {
                goto gm_lb4;
            }
            uint8_t t22 = gm_l0;
            if (t22) {
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_ska87i9f7924f));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(7));
                gm_l5 = t23;
            } else {
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s6r94a2k1goos));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(8));
                gm_l5 = t24;
            }
            gm_b16_8 t25 = gm_l5;
            gm_l2 = t25;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint64_t t26 = gm_l1;
            uint8_t t27 = ((t26 == ((uint64_t)8ULL)));
            if (!t27) {
                goto gm_lb5;
            }
            uint8_t t28 = gm_l0;
            if (t28) {
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(gm_so4g53vn8c2d4));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(7));
                gm_l6 = t29;
            } else {
                gm_b16_8 t30;
                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_shn8mjp9kc2n2));
                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(8));
                gm_l6 = t30;
            }
            gm_b16_8 t31 = gm_l6;
            gm_l2 = t31;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t32 = gm_l0;
            if (t32) {
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s1a1r1qe3ssot));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(8));
                gm_l7 = t33;
            } else {
                gm_b16_8 t34;
                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_st9g0aublffth));
                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(17));
                gm_l7 = t34;
            }
            gm_b16_8 t35 = gm_l7;
            gm_l2 = t35;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 629, 56);
    }
gm_lb1:;
    gm_b16_8 t36 = gm_l2;
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ty_7nma1b7(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
extern __attribute__((aligned(4))) uint8_t gm_f_is_float_gthejtb(void * a0, gm_csguankko4lmhd a1);
extern __attribute__((aligned(4))) uint8_t gm_f_is_integer_eo6jkc5(void * a0, gm_csguankko4lmhd a1);
extern __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1);
extern __attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_ige9b74(void * a0, gm_csguankko4lmhd a1);
extern __attribute__((aligned(4))) uint8_t gm_f_is_unit_17uennd(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_vector_fm7q9br(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_vector_fm7q9br F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_t53at80pfdus3 gm_l3;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_t88rcucg1b7uk t9 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t8, GM_CONV(gm_csguankko4lmhd, t9));
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)11ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = GM_LD(uint8_t, (((((uint8_t *)&gm_l3) + 8) + 12) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)2ULL));
            if (!t13) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)11ULL));
            if (!t15) {
                goto gm_lb3;
            }
            uint8_t t16 = GM_LD(uint8_t, (((((uint8_t *)&gm_l3) + 8) + 12) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)3ULL));
            if (!t17) {
                goto gm_lb3;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 115, 54);
    }
gm_lb1:;
    uint8_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_void_vs2outo(void * a0, gm_csguankko4lmhd a1);
extern __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t53at80pfdus3 gm_f_kind_ghvav22_c(void * a0, gm_csguankko4lmhd a1) { gm_t53at80pfdus3 gm_r; gm_f_kind_ghvav22(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) uint8_t gm_f_kind_rank_g1kdlst(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_rank_g1kdlst F;
    gm_tl572d7579hns gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l1;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)0ULL));
            if (!t8) {
                goto gm_lb2;
            }
            gm_l1 = ((uint8_t)0ULL);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)1ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_l1 = ((uint8_t)1ULL);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)2ULL));
            if (!t12) {
                goto gm_lb4;
            }
            gm_l1 = ((uint8_t)2ULL);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)3ULL));
            if (!t14) {
                goto gm_lb5;
            }
            gm_l1 = ((uint8_t)3ULL);
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 691, 39);
    }
gm_lb1:;
    uint8_t t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_kind_rank_g1kdlst_c(gm_tl572d7579hns a0) { return gm_f_kind_rank_g1kdlst(&a0); }
__attribute__((aligned(4))) gm_b16_8 gm_f_make_cty_3kvgdd5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_make_cty_3kvgdd5 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* signed */
    uint64_t gm_l3; /* storage */
    gm_b16_8 gm_l4; /* n */
    uint64_t gm_l5; /* s */
    uint64_t gm_l6; /* a */
    gm_tl572d7579hns gm_l7; /* kind */
    gm_b16_8 gm_l8; /* name */
    GM_STACK_CHECK(&F, 795u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l9;
    gm_t5v8n6qrn4rh4 gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    uint8_t gm_l12;
    gm_tqs5p4n2tq19v gm_l13;
    void * t17 = gm_l0;
    gm_t88rcucg1b7uk t18 = gm_l1;
    gm_f_repr_53quqki((void *)&gm_l10, (void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 8));
            gm_l2 = t21;
            uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)&gm_l10) + 8) + 8));
            gm_l3 = t22;
            uint8_t t23 = gm_l2;
            uint64_t t24 = gm_l3;
            gm_b16_8 t25 = gm_f_int_cty_s62af0i(t23, t24);
            F.ret = t25;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)1ULL));
            if (!t27) {
                goto gm_lb3;
            }
            uint16_t t28 = GM_LD(uint16_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t29 = ((t28 == ((uint16_t)16ULL)));
            if (!t29) {
                goto gm_lb3;
            }
            gm_b16_8 t30;
            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_scj0sm2kpivk4));
            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(8));
            F.ret = t30;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)1ULL));
            if (!t32) {
                goto gm_lb4;
            }
            uint16_t t33 = GM_LD(uint16_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t34 = ((t33 == ((uint16_t)32ULL)));
            if (!t34) {
                goto gm_lb4;
            }
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s4cess8gum6i7));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(5));
            F.ret = t35;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)1ULL));
            if (!t37) {
                goto gm_lb5;
            }
            gm_b16_8 t38;
            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s866ofni9sb8u));
            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(6));
            F.ret = t38;
            goto gm_fret;
        }
gm_lb5:;
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)2ULL));
            if (!t40) {
                goto gm_lb6;
            }
            gm_b16_8 t41;
            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_s9grtrvtmi962));
            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(7));
            F.ret = t41;
            goto gm_fret;
        }
gm_lb6:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)3ULL));
            if (!t43) {
                goto gm_lb7;
            }
            gm_b16_8 t44;
            GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s44ek1gecbajs));
            GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(6));
            F.ret = t44;
            goto gm_fret;
        }
gm_lb7:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)4ULL));
            if (!t46) {
                goto gm_lb8;
            }
            gm_b16_8 t47;
            GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s6g2mpli2mu72));
            GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(10));
            F.ret = t47;
            goto gm_fret;
        }
gm_lb8:;
        {
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)5ULL));
            if (!t49) {
                goto gm_lb9;
            }
            gm_b16_8 t50;
            GM_ST(void *, (uint8_t *)&t50, (void *)(gm_smiavg3q7ucd9));
            GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(7));
            F.ret = t50;
            goto gm_fret;
        }
gm_lb9:;
        {
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)6ULL));
            if (!t52) {
                goto gm_lb10;
            }
            {
                {
                    void * t53 = gm_l0;
                    gm_t88rcucg1b7uk t54 = gm_l1;
                    gm_f_typed_stkcgvr((void *)&gm_l11, (void *)NULL, cx, NULL, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                    if (!t55) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                    gm_l4 = t56;
                    gm_b16_8 t57 = gm_l4;
                    F.ret = t57;
                    goto gm_fret;
                }
gm_lb12:;
            }
gm_lb11:;
            void * t58 = gm_l0;
            gm_t88rcucg1b7uk t59 = gm_l1;
            uint64_t t60 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t58, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t60;
            void * t61 = gm_l0;
            gm_t88rcucg1b7uk t62 = gm_l1;
            uint64_t t63 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t64 = (t63 > ((uint64_t)1ULL) ? t63 : ((uint64_t)1ULL));
            gm_l6 = t64;
            {
                void * t65 = gm_l0;
                gm_t88rcucg1b7uk t66 = gm_l1;
                uint64_t t67 = gm_l5;
                uint64_t t68 = gm_l6;
                gm_f_blob_kind_kp13j9k((void *)&gm_l7, (void *)NULL, cx, NULL, t65, t66, t67, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                uint64_t t69 = gm_l5;
                uint64_t t70 = gm_l6;
                gm_b16_8 t71 = gm_f_blob_name_sjpa1ub((void *)NULL, cx, NULL, t69, t70, &(*(gm_tl572d7579hns *)((uint8_t *)&gm_l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t71;
            }
            void * t72 = gm_l0;
            void * t73 = (void *)(((uint8_t *)t72) + 120);
            gm_b16_8 t74 = gm_l8;
            gm_tqs5p4n2tq19v t75 = gm_f_get_p217beu(t73, t74);
            gm_l13 = t75;
            {
                {
                    uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l13))[1] != 0);
                    if (t76) {
                        goto gm_lb14;
                    }
                    gm_l12 = ((uint8_t)1);
                    goto gm_lb13;
                }
gm_lb14:;
                {
                    gm_l12 = ((uint8_t)0);
                    goto gm_lb13;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 184, 16);
            }
gm_lb13:;
            uint8_t t77 = gm_l12;
            if (t77) {
                void * t78 = gm_l0;
                void * t79 = (void *)(((uint8_t *)t78) + 120);
                gm_b16_8 t80 = gm_l8;
                gm_b0_1 t81 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t79, t80, ((uint8_t)1));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t82 = gm_l0;
                    void * t83 = (void *)(((uint8_t *)t82) + 80);
                    uint64_t t84 = gm_l5;
                    uint64_t t85 = gm_l6;
                    void * t86 = gm_l0;
                    uint64_t t87 = gm_l5;
                    uint64_t t88 = gm_l6;
                    gm_b16_8 t89 = gm_l8;
                    gm_tl572d7579hns t90 = GM_LD(gm_tl572d7579hns, ((uint8_t *)&gm_l7));
                    gm_b16_8 t91 = gm_f_blob_typedef_8ta3rbi((void *)NULL, cx, NULL, t86, t87, t88, &(*(gm_tl572d7579hns *)((uint8_t *)&gm_l7)), t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tulpvg6gm4fqa t92;
                    GM_ST(uint64_t, ((uint8_t *)&t92 + 0), t84);
                    GM_ST(uint64_t, ((uint8_t *)&t92 + 8), t85);
                    GM_ST(gm_tl572d7579hns, ((uint8_t *)&t92 + 16), t90);
                    GM_ST(gm_b16_8, ((uint8_t *)&t92 + 40), t91);
                    gm_b0_1 t93 = gm_f_push_pmmlu39((void *)NULL, cx, NULL, t83, &t92);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            gm_b16_8 t94 = gm_l8;
            F.ret = t94;
            goto gm_fret;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 169, 5);
    }
gm_lb1:;
    gm_b16_8 t95 = gm_l9;
    F.ret = t95;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_make_mirror_rudvl6p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_make_mirror_rudvl6p F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* id */
    gm_b16_8 gm_l3; /* keyword */
    gm_b16_8 gm_l4; /* fields */
    uint8_t gm_l5; /* packed */
    gm_tf5srh4mp4b3i gm_l6; /* explicit */
    gm_t88rcucg1b7uk gm_l8; /* u */
    gm_b16_8 gm_l9; /* fs */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* i */
    gm_th2lqbo77pvsc gm_l19; /* n */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* i */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* i */
    gm_t6j6smj7qoctu gm_l28; /* fc */
    uint64_t gm_l29; /* a */
    gm_b16_8 gm_l30; /* al */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    gm_b16_8 gm_l33; /* n */
    uint64_t gm_l35; /* a */
    gm_b16_8 gm_l36; /* attr_text */
    gm_b16_8 gm_l37; /* content */
    gm_b16_8 gm_l38; /* n */
    gm_b16_8 gm_l39; /* name */
    gm_b16_8 gm_l40; /* offs */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* i */
    GM_STACK_CHECK(&F, 3562u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l44;
    gm_t53at80pfdus3 gm_l45;
    uint8_t gm_l46;
    gm_t13urt52695sh gm_l47;
    gm_b16_8 gm_l48;
    gm_t8ta482bl6be0 gm_l49;
    gm_ttu09lij36f8c gm_l50;
    uint8_t gm_l51;
    gm_th2lqbo77pvsc gm_l52;
    gm_th2lqbo77pvsc gm_l53;
    {
        {
            {
                {
                    {
                        void * t49 = gm_l0;
                        gm_t88rcucg1b7uk t50 = gm_l1;
                        gm_f_kind_ghvav22((void *)&gm_l45, t49, GM_CONV(gm_csguankko4lmhd, t50));
                        uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                        uint8_t t52 = (uint8_t)(t51 == ((uint8_t)17ULL));
                        if (!t52) {
                            goto gm_lb2;
                        }
                        uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)&gm_l45) + 8));
                        gm_l2 = t53;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sc49g68j2cekh));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(6));
                        gm_l3 = t54;
                        gm_b16_8 t55 = gm_f_empty_slice_ose1ba9();
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                        gm_l4 = t56;
                        gm_l5 = ((uint8_t)0);
                        gm_tf5srh4mp4b3i t57;
                        memset(&t57, 0, sizeof t57);
                        gm_l6 = t57;
                        void * t58 = gm_l0;
                        void * t59 = GM_LD(void *, ((uint8_t *)t58));
                        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 1088));
                        uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 1088) + 8));
                        uint32_t t62 = gm_l2;
                        if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srckfibkpt681aa, 351, 11);
                        {
                            {
                                uint8_t t63 = GM_LD(uint8_t, (((((uint8_t *)t60) + (uintptr_t)t62 * 208) + 24) + 0));
                                uint8_t t64 = (uint8_t)(t63 == ((uint8_t)0ULL));
                                if (!t64) {
                                    goto gm_lb4;
                                }
                                memmove(((uint8_t *)&F.l7), (((((uint8_t *)t60) + (uintptr_t)t62 * 208) + 24) + 8), 48);
                                {
                                    {
                                        uint8_t t65 = (uint8_t)(((((uint8_t *)&F.l7) + 40))[4] != 0);
                                        if (!t65) {
                                            goto gm_lb6;
                                        }
                                        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 40));
                                        gm_l8 = t66;
                                        void * t67 = gm_l0;
                                        gm_t88rcucg1b7uk t68 = gm_l8;
                                        gm_b16_8 t69 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t67, t68);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t69);
                                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                                        goto gm_fdone;
                                    }
gm_lb6:;
                                }
gm_lb5:;
                                gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                                gm_l4 = t71;
                                uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 16));
                                gm_l5 = t72;
                                gm_tf5srh4mp4b3i t73 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)&F.l7) + 24));
                                gm_l6 = t73;
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                uint8_t t74 = GM_LD(uint8_t, (((((uint8_t *)t60) + (uintptr_t)t62 * 208) + 24) + 0));
                                uint8_t t75 = (uint8_t)(t74 == ((uint8_t)2ULL));
                                if (!t75) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t76 = GM_LD(gm_b16_8, (((((uint8_t *)t60) + (uintptr_t)t62 * 208) + 24) + 8));
                                gm_l9 = t76;
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s8p1h96ji9kh0));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(5));
                                gm_l3 = t77;
                                gm_b16_8 t78 = gm_l9;
                                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                                gm_l4 = t79;
                                goto gm_lb3;
                            }
gm_lb7:;
                            {
                                uint8_t t80 = GM_LD(uint8_t, (((((uint8_t *)t60) + (uintptr_t)t62 * 208) + 24) + 0));
                                uint8_t t81 = (uint8_t)(t80 == ((uint8_t)1ULL));
                                if (!t81) {
                                    goto gm_lb8;
                                }
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 351, 5);
                        }
gm_lb3:;
                    }
                    {
                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t83 = ((t82 == ((uint64_t)0ULL)));
                        if (t83) {
                            gm_l46 = ((uint8_t)1);
                        } else {
                            void * t84 = gm_l0;
                            gm_t88rcucg1b7uk t85 = gm_l1;
                            uint64_t t86 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t84, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t87 = ((t86 == ((uint64_t)0ULL)));
                            gm_l46 = t87;
                        }
                        uint8_t t88 = gm_l46;
                        if (t88) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        gm_trqfvmjtt4sij t89;
                        gm_f_list_epvducg((void *)&t89, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t89;
                        void * t90 = gm_l0;
                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t90) + 808));
                        if (t91) {
                            {
                                gm_trqfvmjtt4sij t92;
                                gm_f_list_epvducg((void *)&t92, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l11 = t92;
                            }
                            gm_b16_8 t93 = gm_l4;
                            gm_l12 = t93;
                            gm_l13 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t94 = gm_l13;
                                    uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint8_t t96 = (t94 < t95);
                                    if (!t96) {
                                        goto gm_lb9;
                                    }
                                    {
                                        void * t97 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                        uint64_t t99 = gm_l13;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t97) + (uintptr_t)t99 * 40), 40);
                                                void * t100 = (void *)((uint8_t *)&F.l11);
                                                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                                gm_b0_1 t102 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t100, t101);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb12;
                                            }
gm_lb13:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 369, 9);
                                        }
gm_lb12:;
                                    }
gm_lb11:;
                                    uint64_t t103 = gm_l13;
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                                    uint64_t t106 = r104;
                                    gm_l13 = t106;
                                }
                            }
gm_lb9:;
                            {
                                gm_t4c7ipjj9s3fp t107;
                                gm_f_hash_map_cuh4fs9((void *)&t107, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l15 = t107;
                            }
                            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
                            void * t110 = (void *)((uint8_t *)&F.l15);
                            gm_b16_8 t111 = gm_f_unique_members_mrojmjf((void *)NULL, cx, NULL, t109, t110);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&t111));
                            gm_l16 = t112;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t113 = gm_l17;
                                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t115 = (t113 < t114);
                                    if (!t115) {
                                        goto gm_lb14;
                                    }
                                    {
                                        {
                                            uint64_t t116 = gm_l17;
                                            void * t117 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t119 = gm_l17;
                                            gm_th2lqbo77pvsc t120 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)t117) + (uintptr_t)t119 * 24));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l47 + 0), t116);
                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l47 + 8), t120);
                                        }
                                        {
                                            {
                                                uint64_t t121 = GM_LD(uint64_t, ((uint8_t *)&gm_l47));
                                                gm_l18 = t121;
                                                memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l47) + 8), 24);
                                                void * t122 = (void *)((uint8_t *)&F.l10);
                                                uint8_t t123 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                                                if (t123) {
                                                    gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                                                    gm_l48 = t124;
                                                } else {
                                                    uint64_t t125 = gm_l18;
                                                    gm_t4ce0jd3tdro4 t126;
                                                    GM_ST(uint64_t, ((uint8_t *)&t126 + 0), t125);
                                                    gm_b16_8 t127 = gm_f_format_tc7tn98((void *)NULL, cx, NULL, t126);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                                                    gm_l48 = t128;
                                                }
                                                gm_b16_8 t129 = gm_l48;
                                                gm_b0_1 t130 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t122, t129);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb17;
                                            }
gm_lb18:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 371, 9);
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    uint64_t t131 = gm_l17;
                                    uint64_t r132; bool o133 = __builtin_add_overflow(t131, ((uint64_t)1ULL), &r132);
                                    uint64_t t134 = r132;
                                    gm_l17 = t134;
                                }
                            }
gm_lb14:;
                        } else {
                            gm_l21 = ((uint64_t)0ULL);
                            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            gm_l20 = t135;
                            {
                                for (;;) {
                                    uint64_t t136 = gm_l21;
                                    uint64_t t137 = gm_l20;
                                    uint8_t t138 = (t136 < t137);
                                    if (!t138) {
                                        goto gm_lb19;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t139 = gm_l21;
                                                gm_l22 = t139;
                                                void * t140 = (void *)((uint8_t *)&F.l10);
                                                uint64_t t141 = gm_l22;
                                                gm_t4ce0jd3tdro4 t142;
                                                GM_ST(uint64_t, ((uint8_t *)&t142 + 0), t141);
                                                gm_b16_8 t143 = gm_f_format_tc7tn98((void *)NULL, cx, NULL, t142);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
                                                gm_b0_1 t145 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t140, t144);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb22;
                                            }
gm_lb23:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 373, 9);
                                        }
gm_lb22:;
                                    }
gm_lb21:;
                                    uint64_t t146 = gm_l21;
                                    uint64_t r147; bool o148 = __builtin_add_overflow(t146, ((uint64_t)1ULL), &r147);
                                    uint64_t t149 = r147;
                                    gm_l21 = t149;
                                }
                            }
gm_lb19:;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t150;
                        gm_f_list_epvducg((void *)&t150, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l23 = t150;
                        gm_b16_8 t151 = gm_l4;
                        gm_l24 = t151;
                        gm_l25 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t152 = gm_l25;
                                uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint8_t t154 = (t152 < t153);
                                if (!t154) {
                                    goto gm_lb24;
                                }
                                {
                                    {
                                        uint64_t t155 = gm_l25;
                                        void * t156 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                        uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                        uint64_t t158 = gm_l25;
                                        gm_t0mglksrkfa5e t159 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t156) + (uintptr_t)t158 * 40));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l49 + 0), t155);
                                        GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l49 + 8), t159);
                                    }
                                    {
                                        {
                                            uint64_t t160 = GM_LD(uint64_t, ((uint8_t *)&gm_l49));
                                            gm_l26 = t160;
                                            {
                                                memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l49) + 8), 40);
                                            }
                                            {
                                                void * t161 = gm_l0;
                                                gm_t88rcucg1b7uk t162 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                                gm_f_field_cty_nfj8rcv((void *)&gm_l50, (void *)NULL, cx, NULL, t161, t162);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t163 = (uint8_t)((((uint8_t *)&gm_l50))[32] != 0);
                                            if (t163) {
                                                memmove(((uint8_t *)&gm_l28), ((uint8_t *)&gm_l50), 32);
                                            } else {
                                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                goto gm_fdone;
                                            }
                                            {
                                                {
                                                    uint8_t t164 = (uint8_t)(((((uint8_t *)&F.l27) + 24))[8] != 0);
                                                    if (!t164) {
                                                        goto gm_lb30;
                                                    }
                                                    uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 24));
                                                    gm_l29 = t165;
                                                    uint64_t t166 = gm_l29;
                                                    gm_t4ce0jd3tdro4 t167;
                                                    GM_ST(uint64_t, ((uint8_t *)&t167 + 0), t166);
                                                    gm_b16_8 t168 = gm_f_format_irg2n6e((void *)NULL, cx, NULL, t167);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
                                                    gm_l30 = t169;
                                                    goto gm_lb29;
                                                }
gm_lb30:;
                                                gm_b16_8 t170;
                                                GM_ST(void *, (uint8_t *)&t170, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t170 + 8, (uintptr_t)(0));
                                                gm_l30 = t170;
                                            }
gm_lb29:;
                                            {
                                                void * t171 = (void *)((uint8_t *)&F.l23);
                                                gm_b16_8 t172 = gm_l30;
                                                gm_b16_8 t173 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l28));
                                                void * t174 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                uint64_t t176 = gm_l26;
                                                if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_srckfibkpt681aa, 379, 59);
                                                gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)t176 * 16));
                                                gm_b16_8 t178 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 16));
                                                gm_t0uuhaljsf410 t179;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t179 + 0), t172);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t179 + 16), t173);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t179 + 32), t177);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t179 + 48), t178);
                                                gm_b16_8 t180 = gm_f_format_tra8sop((void *)NULL, cx, NULL, &t179);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&t180));
                                                gm_b0_1 t182 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t171, t181);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 376, 5);
                                    }
gm_lb27:;
                                }
gm_lb26:;
                                uint64_t t183 = gm_l25;
                                uint64_t r184; bool o185 = __builtin_add_overflow(t183, ((uint64_t)1ULL), &r184);
                                uint64_t t186 = r184;
                                gm_l25 = t186;
                            }
                        }
gm_lb24:;
                    }
                    {
                        void * t187 = gm_l0;
                        uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)t187) + 808));
                        if (t188) {
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                            gm_l31 = t189;
                            gm_l32 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t190 = gm_l32;
                                    uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint8_t t192 = (t190 < t191);
                                    if (!t192) {
                                        goto gm_lb31;
                                    }
                                    {
                                        void * t193 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                        uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                        uint64_t t195 = gm_l32;
                                        {
                                            {
                                                gm_b16_8 t196 = GM_LD(gm_b16_8, (((uint8_t *)t193) + (uintptr_t)t195 * 16));
                                                gm_l33 = t196;
                                                gm_b16_8 t197 = gm_l33;
                                                gm_f_member_name_mj2bvs3((void *)&gm_l52, (void *)NULL, cx, NULL, t197);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                {
                                                    {
                                                        uint8_t t198 = (uint8_t)((((uint8_t *)&gm_l52))[16] != 0);
                                                        if (t198) {
                                                            goto gm_lb37;
                                                        }
                                                        gm_l51 = ((uint8_t)0);
                                                        goto gm_lb36;
                                                    }
gm_lb37:;
                                                    {
                                                        gm_l51 = ((uint8_t)1);
                                                        goto gm_lb36;
                                                    }
gm_lb38:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 383, 16);
                                                }
gm_lb36:;
                                                uint8_t t199 = gm_l51;
                                                if (t199) {
                                                    void * t200 = gm_l0;
                                                    gm_b16_8 t201 = gm_l33;
                                                    gm_b0_1 t202 = gm_f_add_member_name_j3i0eje((void *)NULL, cx, NULL, t200, t201);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb34;
                                            }
gm_lb35:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 382, 9);
                                        }
gm_lb34:;
                                    }
gm_lb33:;
                                    uint64_t t203 = gm_l32;
                                    uint64_t r204; bool o205 = __builtin_add_overflow(t203, ((uint64_t)1ULL), &r204);
                                    uint64_t t206 = r204;
                                    gm_l32 = t206;
                                }
                            }
gm_lb31:;
                        }
                        gm_trqfvmjtt4sij t207;
                        gm_f_list_epvducg((void *)&t207, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l34 = t207;
                        uint8_t t208 = gm_l5;
                        if (t208) {
                            void * t209 = (void *)((uint8_t *)&F.l34);
                            gm_b16_8 t210;
                            GM_ST(void *, (uint8_t *)&t210, (void *)(gm_s2ph9f020upd2));
                            GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(6));
                            gm_b0_1 t211 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t209, t210);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                                if (!t212) {
                                    goto gm_lb40;
                                }
                                uint64_t t213 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                                gm_l35 = t213;
                                void * t214 = (void *)((uint8_t *)&F.l34);
                                uint64_t t215 = gm_l35;
                                gm_t4ce0jd3tdro4 t216;
                                GM_ST(uint64_t, ((uint8_t *)&t216 + 0), t215);
                                gm_b16_8 t217 = gm_f_format_mfspujt((void *)NULL, cx, NULL, t216);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t218 = GM_LD(gm_b16_8, ((uint8_t *)&t217));
                                gm_b0_1 t219 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t214, t218);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb39;
                            }
gm_lb40:;
                        }
gm_lb39:;
                        uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&F.l34) + 8));
                        uint8_t t221 = ((t220 == ((uint64_t)0ULL)));
                        if (t221) {
                            gm_b16_8 t222;
                            GM_ST(void *, (uint8_t *)&t222, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t222 + 8, (uintptr_t)(0));
                            gm_l36 = t222;
                        } else {
                            gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                            gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&t223));
                            gm_b16_8 t225;
                            GM_ST(void *, (uint8_t *)&t225, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t225 + 8, (uintptr_t)(2));
                            gm_b16_8 t226 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t224, t225);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t227;
                            GM_ST(gm_b16_8, ((uint8_t *)&t227 + 0), t226);
                            gm_b16_8 t228 = gm_f_format_p144a0o((void *)NULL, cx, NULL, t227);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                            gm_l36 = t229;
                        }
                    }
                    {
                        gm_b16_8 t230 = gm_l3;
                        gm_b16_8 t231 = gm_l36;
                        gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                        gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&t232));
                        gm_b16_8 t234;
                        GM_ST(void *, (uint8_t *)&t234, (void *)(gm_s3p0rbs9hc3lg));
                        GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(1));
                        gm_b16_8 t235 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t233, t234);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t236;
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 0), t230);
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 16), t231);
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 32), t235);
                        gm_b16_8 t237 = gm_f_format_19e6va7((void *)NULL, cx, NULL, &t236);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l37 = t237;
                        {
                            {
                                {
                                    void * t238 = gm_l0;
                                    void * t239 = (void *)(((uint8_t *)t238) + 656);
                                    gm_b16_8 t240 = gm_l37;
                                    gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                                    gm_f_get_e3joqcc((void *)&gm_l53, t239, t241);
                                }
                                uint8_t t242 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                                if (!t242) {
                                    goto gm_lb42;
                                }
                                gm_b16_8 t243 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
                                gm_l38 = t243;
                                {
                                    gm_b16_8 t244 = gm_l38;
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t244);
                                    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                                    goto gm_fdone;
                                }
                            }
gm_lb42:;
                        }
gm_lb41:;
                        gm_b16_8 t245;
                        GM_ST(void *, (uint8_t *)&t245, (void *)(gm_scttf7jtr4fn9));
                        GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(5));
                        gm_b16_8 t246 = gm_l37;
                        gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&t246));
                        gm_b16_8 t248 = gm_f_content_name_83mn5uf((void *)NULL, cx, NULL, t245, t247);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l39 = t248;
                        void * t249 = gm_l0;
                        void * t250 = (void *)(((uint8_t *)t249) + 656);
                        gm_b16_8 t251 = gm_l37;
                        gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                        gm_b16_8 t253 = gm_l39;
                        gm_b0_1 t254 = gm_f_put_7shfu9u((void *)NULL, cx, NULL, t250, t252, t253);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t255 = gm_l0;
                        void * t256 = (void *)(((uint8_t *)t255) + 712);
                        gm_b16_8 t257 = gm_l3;
                        gm_b16_8 t258 = gm_l36;
                        gm_b16_8 t259 = gm_l39;
                        gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                        gm_b16_8 t261 = GM_LD(gm_b16_8, ((uint8_t *)&t260));
                        gm_b16_8 t262;
                        GM_ST(void *, (uint8_t *)&t262, (void *)(gm_s3p0rbs9hc3lg));
                        GM_ST(uintptr_t, (uint8_t *)&t262 + 8, (uintptr_t)(1));
                        gm_b16_8 t263 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t261, t262);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t264 = gm_l39;
                        gm_tud7oovfvnf43 t265;
                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 0), t257);
                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 16), t258);
                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 32), t259);
                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 48), t263);
                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 64), t264);
                        gm_b0_1 t266 = gm_f_write_712qp7n((void *)NULL, cx, NULL, t256, &t265);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t267 = gm_l0;
                        void * t268 = (void *)(((uint8_t *)t267) + 712);
                        gm_b16_8 t269 = gm_l39;
                        void * t270 = gm_l0;
                        gm_t88rcucg1b7uk t271 = gm_l1;
                        uint64_t t272 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t270, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t273 = gm_l39;
                        void * t274 = gm_l0;
                        gm_t88rcucg1b7uk t275 = gm_l1;
                        uint64_t t276 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t274, t275);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_thddbqb6snabm t277;
                        GM_ST(gm_b16_8, ((uint8_t *)&t277 + 0), t269);
                        GM_ST(uint64_t, ((uint8_t *)&t277 + 16), t272);
                        GM_ST(gm_b16_8, ((uint8_t *)&t277 + 24), t273);
                        GM_ST(uint64_t, ((uint8_t *)&t277 + 40), t276);
                        gm_b0_1 t278 = gm_f_write_cscq5c8((void *)NULL, cx, NULL, t268, &t277);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t279 = gm_l0;
                        gm_t88rcucg1b7uk t280 = gm_l1;
                        gm_b16_8 t281 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t279, t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t281;
                        gm_l42 = ((uint64_t)0ULL);
                    }
                    {
                        uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        gm_l41 = t282;
                        {
                            for (;;) {
                                uint64_t t283 = gm_l42;
                                uint64_t t284 = gm_l41;
                                uint8_t t285 = (t283 < t284);
                                if (!t285) {
                                    goto gm_lb43;
                                }
                                {
                                    {
                                        {
                                            uint64_t t286 = gm_l42;
                                            gm_l43 = t286;
                                            uint64_t t287 = gm_l43;
                                            uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                            uint8_t t289 = (t287 < t288);
                                            if (t289) {
                                                void * t290 = gm_l0;
                                                void * t291 = (void *)(((uint8_t *)t290) + 712);
                                                gm_b16_8 t292 = gm_l39;
                                                void * t293 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                uint64_t t295 = gm_l43;
                                                if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srckfibkpt681aa, 400, 84);
                                                gm_b16_8 t296 = GM_LD(gm_b16_8, (((uint8_t *)t293) + (uintptr_t)t295 * 16));
                                                void * t297 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                                uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                uint64_t t299 = gm_l43;
                                                uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)t297) + (uintptr_t)t299 * 8));
                                                gm_tftksr4op114e t301;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t301 + 0), t292);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t301 + 16), t296);
                                                GM_ST(uint64_t, ((uint8_t *)&t301 + 32), t300);
                                                gm_b0_1 t302 = gm_f_write_3f2sd55((void *)NULL, cx, NULL, t291, &t301);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb46;
                                        }
gm_lb47:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 399, 5);
                                    }
gm_lb46:;
                                }
gm_lb45:;
                                uint64_t t303 = gm_l42;
                                uint64_t r304; bool o305 = __builtin_add_overflow(t303, ((uint64_t)1ULL), &r304);
                                uint64_t t306 = r304;
                                gm_l42 = t306;
                            }
                        }
gm_lb43:;
                        void * t307 = gm_l0;
                        void * t308 = (void *)(((uint8_t *)t307) + 712);
                        void * t309 = gm_l0;
                        gm_t88rcucg1b7uk t310 = gm_l1;
                        gm_b16_8 t311 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t309, t310);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t312;
                        GM_ST(gm_b16_8, ((uint8_t *)&t312 + 0), t311);
                        gm_b16_8 t313 = gm_f_format_1cgbgnn((void *)NULL, cx, NULL, t312);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t314 = GM_LD(gm_b16_8, ((uint8_t *)&t313));
                        gm_b16_8 t315 = gm_f_assert_message_6bd9l6u((void *)NULL, cx, NULL, t314);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t316;
                        GM_ST(gm_b16_8, ((uint8_t *)&t316 + 0), t315);
                        gm_b0_1 t317 = gm_f_write_pecnce5((void *)NULL, cx, NULL, t308, t316);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t318 = gm_l39;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t318);
                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                        goto gm_fdone;
                        gm_l44 = GM_ZERO(gm_th2lqbo77pvsc);
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l44 = GM_ZERO(gm_th2lqbo77pvsc);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l44), 24);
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
__attribute__((aligned(4))) void gm_f_make_typed_2bh0dpj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_make_typed_2bh0dpj F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l3; /* len */
    gm_t88rcucg1b7uk gm_l4; /* elem */
    gm_b16_8 gm_l5; /* ec */
    gm_b16_8 gm_l6; /* members */
    gm_b16_8 gm_l8; /* elems */
    gm_b16_8 gm_l9; /* offs */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    gm_t88rcucg1b7uk gm_l13; /* ft */
    gm_t88rcucg1b7uk gm_l14; /* inner */
    gm_b16_8 gm_l15; /* offs */
    gm_t88rcucg1b7uk gm_l16; /* err */
    gm_t88rcucg1b7uk gm_l17; /* ok */
    gm_b16_8 gm_l18; /* offs */
    gm_tqsk8dt6ib3qq gm_l19; /* pair */
    gm_tgbgti82mf879 gm_l20; /* p */
    uint32_t gm_l21; /* id */
    gm_b16_8 gm_l23; /* offs */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* i */
    gm_t88rcucg1b7uk gm_l28; /* tag */
    gm_b16_8 gm_l29; /* variants */
    gm_b16_8 gm_l30; /* offs */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_t88rcucg1b7uk gm_l35; /* pt */
    gm_tgbgti82mf879 gm_l36; /* p */
    uint64_t gm_l39; /* cursor */
    uint64_t gm_l40; /* natural */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* i */
    uint64_t gm_l45; /* x */
    uint64_t gm_l46; /* x */
    gm_b16_8 gm_l47; /* alignas */
    uint64_t gm_l48; /* a */
    GM_STACK_CHECK(&F, 4150u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l49;
    uint8_t gm_l50;
    gm_t53at80pfdus3 gm_l51;
    uint8_t gm_l52;
    gm_tlcm4lvu3g1a8 gm_l53;
    gm_t8ldkt09h6492 gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    gm_t8ta482bl6be0 gm_l57;
    gm_t8ldkt09h6492 gm_l58;
    gm_ttos9gukqrqer gm_l59;
    uint64_t gm_l60;
    {
        void * t46 = gm_l0;
        uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)t46) + 8) + 56));
        if (t47) {
            gm_l50 = ((uint8_t)1);
        } else {
            void * t48 = gm_l0;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 8));
            uint8_t t50 = (!(t49 == ((uint64_t)8ULL)));
            gm_l50 = t50;
        }
        uint8_t t51 = gm_l50;
        if (t51) {
            gm_l49 = ((uint8_t)1);
        } else {
            void * t52 = gm_l0;
            gm_t88rcucg1b7uk t53 = gm_l1;
            uint64_t t54 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t55 = ((t54 == ((uint64_t)0ULL)));
            gm_l49 = t55;
        }
        uint8_t t56 = gm_l49;
        if (t56) {
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        gm_trqfvmjtt4sij t57;
        gm_f_list_792g2go((void *)&t57, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t57;
        void * t58 = gm_l0;
        gm_t88rcucg1b7uk t59 = gm_l1;
        gm_f_kind_ghvav22((void *)&gm_l51, t58, GM_CONV(gm_csguankko4lmhd, t59));
        {
            {
                {
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)11ULL));
                    if (!t61) {
                        goto gm_lb2;
                    }
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                    gm_l3 = t62;
                    gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 8));
                    gm_l4 = t63;
                    uint64_t t64 = gm_l3;
                    uint8_t t65 = ((t64 == ((uint64_t)0ULL)));
                    if (t65) {
                        gm_l52 = ((uint8_t)1);
                    } else {
                        void * t66 = gm_l0;
                        gm_t88rcucg1b7uk t67 = gm_l4;
                        uint64_t t68 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t66, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t69 = ((t68 == ((uint64_t)0ULL)));
                        gm_l52 = t69;
                    }
                    uint8_t t70 = gm_l52;
                    if (t70) {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                    void * t71 = gm_l0;
                    gm_t88rcucg1b7uk t72 = gm_l4;
                    gm_b16_8 t73 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t71, t72);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l5 = t73;
                    {
                        gm_b16_8 t74 = gm_l5;
                        uint64_t t75 = gm_l3;
                        gm_t3877pk7lv748 t76;
                        GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t74);
                        GM_ST(uint64_t, ((uint8_t *)&t76 + 16), t75);
                        gm_b16_8 t77 = gm_f_format_19ftgop((void *)NULL, cx, NULL, &t76);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l6 = t77;
                    }
                    {
                        gm_trqfvmjtt4sij t78;
                        gm_f_list_cfvjofe((void *)&t78, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l7 = t78;
                    }
                    {
                        void * t79 = (void *)((uint8_t *)&F.l7);
                        gm_b0_1 t80 = gm_f_push_q9fsb22((void *)NULL, cx, NULL, t79, &(*(gm_t3877pk7lv748 *)((uint8_t *)gm_kr85ffi32os)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t81 = gm_l0;
                        gm_t88rcucg1b7uk t82 = gm_l1;
                        gm_b16_8 t83 = gm_l6;
                        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
                        void * t87 = gm_l0;
                        gm_t88rcucg1b7uk t88 = gm_l4;
                        uint64_t t89 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t87, t88);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t90 = gm_f_define_typed_m3mqpm3((void *)NULL, cx, NULL, t81, t82, t84, t86, t89);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t90);
                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                        goto gm_fdone;
                    }
                }
gm_lb2:;
                {
                    uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t92 = (uint8_t)(t91 == ((uint8_t)12ULL));
                    if (!t92) {
                        goto gm_lb3;
                    }
                    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 8));
                    gm_l8 = t93;
                    void * t94 = gm_l0;
                    gm_t88rcucg1b7uk t95 = gm_l1;
                    gm_b16_8 t96 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t94, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t96;
                    gm_b16_8 t97 = gm_l8;
                    gm_l10 = t97;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t98 = gm_l11;
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t100 = (t98 < t99);
                            if (!t100) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t101 = gm_l11;
                                void * t102 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t104 = gm_l11;
                                gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t102) + (uintptr_t)t104 * 4));
                                gm_tlcm4lvu3g1a8 t106;
                                GM_ST(uint32_t, (uint8_t *)&t106 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t106 + 0), t101);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106 + 8), t105);
                                gm_l53 = t106;
                                {
                                    {
                                        uint64_t t107 = GM_LD(uint64_t, ((uint8_t *)&gm_l53));
                                        gm_l12 = t107;
                                        gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l53) + 8));
                                        gm_l13 = t108;
                                        void * t109 = (void *)((uint8_t *)&F.l2);
                                        void * t110 = gm_l0;
                                        gm_t88rcucg1b7uk t111 = gm_l13;
                                        gm_b16_8 t112 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t110, t111);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t113 = gm_l0;
                                        gm_t88rcucg1b7uk t114 = gm_l13;
                                        uint64_t t115 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t113, t114);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t116 = gm_l0;
                                        gm_t88rcucg1b7uk t117 = gm_l13;
                                        uint64_t t118 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t116, t117);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tf5srh4mp4b3i t119;
                                        memset(&t119, 0, sizeof t119);
                                        void * t120 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint64_t t122 = gm_l12;
                                        if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srckfibkpt681aa, 232, 141);
                                        uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)t120) + (uintptr_t)t122 * 8));
                                        gm_tml3m6miq9l2k t124;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t112);
                                        GM_ST(uint64_t, ((uint8_t *)&t124 + 16), t115);
                                        GM_ST(uint64_t, ((uint8_t *)&t124 + 24), t118);
                                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t124 + 32), t119);
                                        GM_ST(uint64_t, ((uint8_t *)&t124 + 48), t123);
                                        gm_b0_1 t125 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t109, &t124);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 232, 13);
                                }
gm_lb7:;
                            }
gm_lb6:;
                            uint64_t t126 = gm_l11;
                            uint64_t r127; bool o128 = __builtin_add_overflow(t126, ((uint64_t)1ULL), &r127);
                            uint64_t t129 = r127;
                            gm_l11 = t129;
                        }
                    }
gm_lb4:;
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t131 = (uint8_t)(t130 == ((uint8_t)13ULL));
                    if (!t131) {
                        goto gm_lb9;
                    }
                    gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                    gm_l14 = t132;
                    void * t133 = gm_l0;
                    gm_t88rcucg1b7uk t134 = gm_l1;
                    gm_b16_8 t135 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t133, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l15 = t135;
                    {
                        void * t136 = (void *)((uint8_t *)&F.l2);
                        void * t137 = gm_l0;
                        gm_t88rcucg1b7uk t138 = gm_l14;
                        gm_b16_8 t139 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t137, t138);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t140 = gm_l0;
                        gm_t88rcucg1b7uk t141 = gm_l14;
                        uint64_t t142 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t140, t141);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t143 = gm_l0;
                        gm_t88rcucg1b7uk t144 = gm_l14;
                        uint64_t t145 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t143, t144);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tf5srh4mp4b3i t146;
                        memset(&t146, 0, sizeof t146);
                        void * t147 = GM_LD(void *, ((uint8_t *)&gm_l15));
                        uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t148)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t148, gm_srckfibkpt681aa, 236, 118);
                        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t147) + (uintptr_t)((uint64_t)0ULL) * 8));
                        gm_tml3m6miq9l2k t150;
                        GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t139);
                        GM_ST(uint64_t, ((uint8_t *)&t150 + 16), t142);
                        GM_ST(uint64_t, ((uint8_t *)&t150 + 24), t145);
                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t150 + 32), t146);
                        GM_ST(uint64_t, ((uint8_t *)&t150 + 48), t149);
                        gm_b0_1 t151 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t136, &t150);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t152 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t153;
                        GM_ST(void *, (uint8_t *)&t153, (void *)(gm_s9grtrvtmi962));
                        GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(7));
                        gm_tf5srh4mp4b3i t154;
                        memset(&t154, 0, sizeof t154);
                        void * t155 = GM_LD(void *, ((uint8_t *)&gm_l15));
                        uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t156, gm_srckfibkpt681aa, 237, 87);
                        uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)t155) + (uintptr_t)((uint64_t)1ULL) * 8));
                        gm_tml3m6miq9l2k t158;
                        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 0), t153);
                        GM_ST(uint64_t, ((uint8_t *)&t158 + 16), ((uint64_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t158 + 24), ((uint64_t)1ULL));
                        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t158 + 32), t154);
                        GM_ST(uint64_t, ((uint8_t *)&t158 + 48), t157);
                        gm_b0_1 t159 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t152, &t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)14ULL));
                    if (!t161) {
                        goto gm_lb10;
                    }
                    gm_t88rcucg1b7uk t162 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l51) + 8));
                    gm_l16 = t162;
                    gm_t88rcucg1b7uk t163 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l51) + 8) + 4));
                    gm_l17 = t163;
                    void * t164 = gm_l0;
                    gm_t88rcucg1b7uk t165 = gm_l1;
                    gm_b16_8 t166 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t164, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l18 = t166;
                    void * t167 = (void *)((uint8_t *)&F.l2);
                    gm_b16_8 t168;
                    GM_ST(void *, (uint8_t *)&t168, (void *)(gm_s9grtrvtmi962));
                    GM_ST(uintptr_t, (uint8_t *)&t168 + 8, (uintptr_t)(7));
                    gm_tf5srh4mp4b3i t169;
                    memset(&t169, 0, sizeof t169);
                    void * t170 = GM_LD(void *, ((uint8_t *)&gm_l18));
                    uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t171, gm_srckfibkpt681aa, 241, 87);
                    uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)t170) + (uintptr_t)((uint64_t)0ULL) * 8));
                    gm_tml3m6miq9l2k t173;
                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 0), t168);
                    GM_ST(uint64_t, ((uint8_t *)&t173 + 16), ((uint64_t)1ULL));
                    GM_ST(uint64_t, ((uint8_t *)&t173 + 24), ((uint64_t)1ULL));
                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t173 + 32), t169);
                    GM_ST(uint64_t, ((uint8_t *)&t173 + 48), t172);
                    gm_b0_1 t174 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t167, &t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t175 = gm_l16;
                    gm_t88rcucg1b7uk t176 = gm_l17;
                    gm_tqsk8dt6ib3qq t177;
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t177 + 0), t175);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t177 + 4), t176);
                    gm_l19 = t177;
                    {
                        {
                            {
                                void * t178 = gm_l0;
                                void * t179 = (void *)((uint8_t *)&gm_l19);
                                uint64_t t180 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t181;
                                GM_ST(void *, (uint8_t *)&t181, (void *)(((uint8_t *)t179 + (uintptr_t)((uint64_t)0ULL) * 4)));
                                GM_ST(uintptr_t, (uint8_t *)&t181 + 8, (uintptr_t)(t180));
                                gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&t181));
                                gm_f_payload_union_feshns2((void *)&gm_l54, (void *)NULL, cx, NULL, t178, t182);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t183 = (uint8_t)((((uint8_t *)&gm_l54))[32] != 0);
                            if (!t183) {
                                goto gm_lb12;
                            }
                            {
                                memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l54), 32);
                            }
                            {
                                void * t184 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 16));
                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 24));
                                gm_tf5srh4mp4b3i t188;
                                memset(&t188, 0, sizeof t188);
                                void * t189 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t190, gm_srckfibkpt681aa, 243, 132);
                                uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)t189) + (uintptr_t)((uint64_t)1ULL) * 8));
                                gm_tml3m6miq9l2k t192;
                                GM_ST(gm_b16_8, ((uint8_t *)&t192 + 0), t185);
                                GM_ST(uint64_t, ((uint8_t *)&t192 + 16), t186);
                                GM_ST(uint64_t, ((uint8_t *)&t192 + 24), t187);
                                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t192 + 32), t188);
                                GM_ST(uint64_t, ((uint8_t *)&t192 + 48), t191);
                                gm_b0_1 t193 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t184, &t192);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                    }
gm_lb11:;
                    goto gm_lb1;
                }
gm_lb10:;
            }
            {
                {
                    uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)17ULL));
                    if (!t195) {
                        goto gm_lb13;
                    }
                    uint32_t t196 = GM_LD(uint32_t, (((uint8_t *)&gm_l51) + 8));
                    gm_l21 = t196;
                    void * t197 = gm_l0;
                    void * t198 = GM_LD(void *, ((uint8_t *)t197));
                    void * t199 = GM_LD(void *, (((uint8_t *)t198) + 1088));
                    uint64_t t200 = GM_LD(uint64_t, ((((uint8_t *)t198) + 1088) + 8));
                    uint32_t t201 = gm_l21;
                    if ((uintptr_t)t201 >= (uintptr_t)(t200)) gm_trap_index((uintptr_t)t201, t200, gm_srckfibkpt681aa, 245, 30);
                    {
                        {
                            uint8_t t202 = GM_LD(uint8_t, (((((uint8_t *)t199) + (uintptr_t)t201 * 208) + 24) + 0));
                            uint8_t t203 = (uint8_t)(t202 == ((uint8_t)0ULL));
                            if (!t203) {
                                goto gm_lb15;
                            }
                            memmove(((uint8_t *)&F.l22), (((((uint8_t *)t199) + (uintptr_t)t201 * 208) + 24) + 8), 48);
                            uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 16));
                            if (t204) {
                                gm_l55 = ((uint8_t)1);
                            } else {
                                {
                                    {
                                        uint8_t t205 = (uint8_t)(((((uint8_t *)&F.l22) + 40))[4] != 0);
                                        if (t205) {
                                            goto gm_lb17;
                                        }
                                        gm_l56 = ((uint8_t)0);
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        gm_l56 = ((uint8_t)1);
                                        goto gm_lb16;
                                    }
gm_lb18:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 247, 34);
                                }
gm_lb16:;
                                uint8_t t206 = gm_l56;
                                gm_l55 = t206;
                            }
                            uint8_t t207 = gm_l55;
                            if (t207) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                            void * t208 = gm_l0;
                            gm_t88rcucg1b7uk t209 = gm_l1;
                            gm_b16_8 t210 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t208, t209);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l23 = t210;
                            gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                            gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
                            gm_l24 = t212;
                            gm_l25 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t213 = gm_l25;
                                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                    uint8_t t215 = (t213 < t214);
                                    if (!t215) {
                                        goto gm_lb19;
                                    }
                                    {
                                        {
                                            uint64_t t216 = gm_l25;
                                            void * t217 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                            uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                            uint64_t t219 = gm_l25;
                                            gm_t0mglksrkfa5e t220 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t217) + (uintptr_t)t219 * 40));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l57 + 0), t216);
                                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l57 + 8), t220);
                                        }
                                        {
                                            {
                                                uint64_t t221 = GM_LD(uint64_t, ((uint8_t *)&gm_l57));
                                                gm_l26 = t221;
                                                {
                                                    memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l57) + 8), 40);
                                                }
                                                {
                                                    void * t222 = (void *)((uint8_t *)&F.l2);
                                                    void * t223 = gm_l0;
                                                    gm_t88rcucg1b7uk t224 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                                    gm_b16_8 t225 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t223, t224);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t226 = gm_l0;
                                                    gm_t88rcucg1b7uk t227 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                                    uint64_t t228 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t226, t227);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t229 = gm_l0;
                                                    gm_t88rcucg1b7uk t230 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                                    uint64_t t231 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t229, t230);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tf5srh4mp4b3i t232 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)&F.l27) + 24));
                                                    void * t233 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t234 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    uint64_t t235 = gm_l26;
                                                    if ((uintptr_t)t235 >= (uintptr_t)(t234)) gm_trap_index((uintptr_t)t235, t234, gm_srckfibkpt681aa, 249, 158);
                                                    uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)t233) + (uintptr_t)t235 * 8));
                                                    gm_tml3m6miq9l2k t237;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t237 + 0), t225);
                                                    GM_ST(uint64_t, ((uint8_t *)&t237 + 16), t228);
                                                    GM_ST(uint64_t, ((uint8_t *)&t237 + 24), t231);
                                                    GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t237 + 32), t232);
                                                    GM_ST(uint64_t, ((uint8_t *)&t237 + 48), t236);
                                                    gm_b0_1 t238 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t222, &t237);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb22;
                                            }
gm_lb23:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 249, 17);
                                        }
gm_lb22:;
                                    }
gm_lb21:;
                                    uint64_t t239 = gm_l25;
                                    uint64_t r240; bool o241 = __builtin_add_overflow(t239, ((uint64_t)1ULL), &r240);
                                    uint64_t t242 = r240;
                                    gm_l25 = t242;
                                }
                            }
gm_lb19:;
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            uint8_t t243 = GM_LD(uint8_t, (((((uint8_t *)t199) + (uintptr_t)t201 * 208) + 24) + 0));
                            uint8_t t244 = (uint8_t)(t243 == ((uint8_t)1ULL));
                            if (!t244) {
                                goto gm_lb24;
                            }
                            gm_t88rcucg1b7uk t245 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t199) + (uintptr_t)t201 * 208) + 24) + 8));
                            gm_l28 = t245;
                            gm_b16_8 t246 = GM_LD(gm_b16_8, ((((((uint8_t *)t199) + (uintptr_t)t201 * 208) + 24) + 8) + 8));
                            gm_l29 = t246;
                            void * t247 = gm_l0;
                            gm_t88rcucg1b7uk t248 = gm_l1;
                            gm_b16_8 t249 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t247, t248);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l30 = t249;
                            {
                                void * t250 = (void *)((uint8_t *)&F.l2);
                                void * t251 = gm_l0;
                                gm_t88rcucg1b7uk t252 = gm_l28;
                                gm_b16_8 t253 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t251, t252);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t254 = gm_l0;
                                gm_t88rcucg1b7uk t255 = gm_l28;
                                uint64_t t256 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t254, t255);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t257 = gm_l0;
                                gm_t88rcucg1b7uk t258 = gm_l28;
                                uint64_t t259 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t257, t258);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tf5srh4mp4b3i t260;
                                memset(&t260, 0, sizeof t260);
                                void * t261 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t262, gm_srckfibkpt681aa, 253, 116);
                                uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)t261) + (uintptr_t)((uint64_t)0ULL) * 8));
                                gm_tml3m6miq9l2k t264;
                                GM_ST(gm_b16_8, ((uint8_t *)&t264 + 0), t253);
                                GM_ST(uint64_t, ((uint8_t *)&t264 + 16), t256);
                                GM_ST(uint64_t, ((uint8_t *)&t264 + 24), t259);
                                GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t264 + 32), t260);
                                GM_ST(uint64_t, ((uint8_t *)&t264 + 48), t263);
                                gm_b0_1 t265 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t250, &t264);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                gm_trqfvmjtt4sij t266;
                                gm_f_list_nof7vfj((void *)&t266, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l31 = t266;
                            }
                            gm_b16_8 t267 = gm_l29;
                            gm_l32 = t267;
                            gm_l33 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t268 = gm_l33;
                                    uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                    uint8_t t270 = (t268 < t269);
                                    if (!t270) {
                                        goto gm_lb25;
                                    }
                                    {
                                        void * t271 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                        uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                        uint64_t t273 = gm_l33;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l34), (((uint8_t *)t271) + (uintptr_t)t273 * 72), 72);
                                                {
                                                    {
                                                        uint8_t t274 = (uint8_t)(((((uint8_t *)&F.l34) + 16))[4] != 0);
                                                        if (!t274) {
                                                            goto gm_lb31;
                                                        }
                                                        gm_t88rcucg1b7uk t275 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l34) + 16));
                                                        gm_l35 = t275;
                                                        void * t276 = (void *)((uint8_t *)&F.l31);
                                                        gm_t88rcucg1b7uk t277 = gm_l35;
                                                        gm_b0_1 t278 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t276, t277);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb30;
                                                    }
gm_lb31:;
                                                }
gm_lb30:;
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                            gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 255, 17);
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    uint64_t t279 = gm_l33;
                                    uint64_t r280; bool o281 = __builtin_add_overflow(t279, ((uint64_t)1ULL), &r280);
                                    uint64_t t282 = r280;
                                    gm_l33 = t282;
                                }
                            }
gm_lb25:;
                            uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint8_t t284 = (t283 > ((uint64_t)1ULL));
                            if (t284) {
                                {
                                    {
                                        {
                                            void * t285 = gm_l0;
                                            gm_b16_8 t286 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                            gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&t286));
                                            gm_f_payload_union_feshns2((void *)&gm_l58, (void *)NULL, cx, NULL, t285, t287);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t288 = (uint8_t)((((uint8_t *)&gm_l58))[32] != 0);
                                        if (!t288) {
                                            goto gm_lb33;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l36), ((uint8_t *)&gm_l58), 32);
                                        }
                                        {
                                            void * t289 = (void *)((uint8_t *)&F.l2);
                                            gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
                                            uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 16));
                                            uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 24));
                                            gm_tf5srh4mp4b3i t293;
                                            memset(&t293, 0, sizeof t293);
                                            void * t294 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                            uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                            uint64_t t296 = GM_LD(uint64_t, (((uint8_t *)t294) + (uintptr_t)((uint64_t)1ULL) * 8));
                                            gm_tml3m6miq9l2k t297;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t290);
                                            GM_ST(uint64_t, ((uint8_t *)&t297 + 16), t291);
                                            GM_ST(uint64_t, ((uint8_t *)&t297 + 24), t292);
                                            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&t297 + 32), t293);
                                            GM_ST(uint64_t, ((uint8_t *)&t297 + 48), t296);
                                            gm_b0_1 t298 = gm_f_push_m55rf90((void *)NULL, cx, NULL, t289, &t297);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb32;
                                    }
gm_lb33:;
                                }
gm_lb32:;
                            }
                            goto gm_lb14;
                        }
gm_lb24:;
                        {
                            uint8_t t299 = GM_LD(uint8_t, (((((uint8_t *)t199) + (uintptr_t)t201 * 208) + 24) + 0));
                            uint8_t t300 = (uint8_t)(t299 == ((uint8_t)2ULL));
                            if (!t300) {
                                goto gm_lb34;
                            }
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
gm_lb34:;
                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 245, 24);
                    }
gm_lb14:;
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                    goto gm_fdone;
                }
gm_lb35:;
                gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 221, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t301;
        gm_f_list_epvducg((void *)&t301, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l37 = t301;
        gm_trqfvmjtt4sij t302;
        gm_f_list_cfvjofe((void *)&t302, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l38 = t302;
        gm_l39 = ((uint64_t)0ULL);
        gm_l40 = ((uint64_t)1ULL);
        gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t304 = GM_LD(gm_b16_8, ((uint8_t *)&t303));
        gm_l41 = t304;
        gm_l42 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t305 = gm_l42;
                uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                uint8_t t307 = (t305 < t306);
                if (!t307) {
                    goto gm_lb36;
                }
                {
                    {
                        uint64_t t308 = gm_l42;
                        void * t309 = GM_LD(void *, ((uint8_t *)&gm_l41));
                        uint64_t t310 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                        uint64_t t311 = gm_l42;
                        gm_tml3m6miq9l2k t312 = GM_LD(gm_tml3m6miq9l2k, (((uint8_t *)t309) + (uintptr_t)t311 * 56));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l59 + 0), t308);
                        GM_ST(gm_tml3m6miq9l2k, ((uint8_t *)&gm_l59 + 8), t312);
                    }
                    {
                        {
                            uint64_t t313 = GM_LD(uint64_t, ((uint8_t *)&gm_l59));
                            gm_l43 = t313;
                            {
                                memmove(((uint8_t *)&F.l44), (((uint8_t *)&gm_l59) + 8), 56);
                            }
                            uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 16));
                            uint8_t t315 = ((t314 == ((uint64_t)0ULL)));
                            if (t315) {
                                goto gm_lb38;
                            }
                            uint64_t t316 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 48));
                            uint64_t t317 = gm_l39;
                            uint8_t t318 = (t316 > t317);
                            if (t318) {
                                void * t319 = (void *)((uint8_t *)&F.l37);
                                uint64_t t320 = gm_l43;
                                uint64_t t321 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 48));
                                uint64_t t322 = gm_l39;
                                uint64_t r323; bool o324 = __builtin_sub_overflow(t321, t322, &r323);
                                if (o324) gm_trap("integer overflow in `-`", gm_srckfibkpt681aa, 272, 76);
                                uint64_t t325 = r323;
                                gm_t2lqu8jsj511d t326;
                                GM_ST(uint64_t, ((uint8_t *)&t326 + 0), t320);
                                GM_ST(uint64_t, ((uint8_t *)&t326 + 8), t325);
                                gm_b16_8 t327 = gm_f_format_38m1q8c((void *)NULL, cx, NULL, t326);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t328 = GM_LD(gm_b16_8, ((uint8_t *)&t327));
                                gm_b0_1 t329 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t319, t328);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint64_t t330 = gm_l40;
                            {
                                {
                                    uint8_t t331 = (uint8_t)(((((uint8_t *)&F.l44) + 32))[8] != 0);
                                    if (!t331) {
                                        goto gm_lb42;
                                    }
                                    uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 32));
                                    gm_l45 = t332;
                                    uint64_t t333 = gm_l45;
                                    uint64_t t334 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 24));
                                    uint64_t t335 = (t333 > t334 ? t333 : t334);
                                    gm_l60 = t335;
                                    goto gm_lb41;
                                }
gm_lb42:;
                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 24));
                                gm_l60 = t336;
                            }
gm_lb41:;
                            uint64_t t337 = gm_l60;
                            uint64_t t338 = (t330 > t337 ? t330 : t337);
                            gm_l40 = t338;
                            {
                                {
                                    uint8_t t339 = (uint8_t)(((((uint8_t *)&F.l44) + 32))[8] != 0);
                                    if (!t339) {
                                        goto gm_lb44;
                                    }
                                    uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 32));
                                    gm_l46 = t340;
                                    uint64_t t341 = gm_l46;
                                    gm_t4ce0jd3tdro4 t342;
                                    GM_ST(uint64_t, ((uint8_t *)&t342 + 0), t341);
                                    gm_b16_8 t343 = gm_f_format_irg2n6e((void *)NULL, cx, NULL, t342);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&t343));
                                    gm_l47 = t344;
                                    goto gm_lb43;
                                }
gm_lb44:;
                                gm_b16_8 t345;
                                GM_ST(void *, (uint8_t *)&t345, (void *)(gm_sr4qbrk6tlgaa));
                                GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(0));
                                gm_l47 = t345;
                            }
gm_lb43:;
                            {
                                void * t346 = (void *)((uint8_t *)&F.l37);
                                gm_b16_8 t347 = gm_l47;
                                gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&F.l44));
                                uint64_t t349 = gm_l43;
                                gm_tftksr4op114e t350;
                                GM_ST(gm_b16_8, ((uint8_t *)&t350 + 0), t347);
                                GM_ST(gm_b16_8, ((uint8_t *)&t350 + 16), t348);
                                GM_ST(uint64_t, ((uint8_t *)&t350 + 32), t349);
                                gm_b16_8 t351 = gm_f_format_1dfo4pq((void *)NULL, cx, NULL, &t350);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&t351));
                                gm_b0_1 t353 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t346, t352);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t354 = (void *)((uint8_t *)&F.l38);
                                uint64_t t355 = gm_l43;
                                gm_t4ce0jd3tdro4 t356;
                                GM_ST(uint64_t, ((uint8_t *)&t356 + 0), t355);
                                gm_b16_8 t357 = gm_f_format_tc7tn98((void *)NULL, cx, NULL, t356);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t358 = GM_LD(gm_b16_8, ((uint8_t *)&t357));
                                uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 48));
                                gm_t3877pk7lv748 t360;
                                GM_ST(gm_b16_8, ((uint8_t *)&t360 + 0), t358);
                                GM_ST(uint64_t, ((uint8_t *)&t360 + 16), t359);
                                gm_b0_1 t361 = gm_f_push_q9fsb22((void *)NULL, cx, NULL, t354, &t360);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint64_t t362 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 24));
                            uint64_t t363 = (t362 > ((uint64_t)1ULL) ? t362 : ((uint64_t)1ULL));
                            gm_l48 = t363;
                            uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 48));
                            uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)&F.l44) + 16));
                            uint64_t t366 = gm_l48;
                            uint64_t r367; bool o368 = __builtin_add_overflow(t365, t366, &r367);
                            if (o368) gm_trap("integer overflow in `+`", gm_srckfibkpt681aa, 279, 27);
                            uint64_t t369 = r367;
                            uint64_t r370; bool o371 = __builtin_sub_overflow(t369, ((uint64_t)1ULL), &r370);
                            if (o371) gm_trap("integer overflow in `-`", gm_srckfibkpt681aa, 279, 27);
                            uint64_t t372 = r370;
                            uint64_t t373 = gm_l48;
                            if (t373 == 0) gm_trap("division by zero", gm_srckfibkpt681aa, 279, 26);
                            uint64_t t374 = (uint64_t)(t372 / t373);
                            uint64_t t375 = gm_l48;
                            uint64_t r376; bool o377 = __builtin_mul_overflow(t374, t375, &r376);
                            if (o377) gm_trap("integer overflow in `*`", gm_srckfibkpt681aa, 279, 26);
                            uint64_t t378 = r376;
                            uint64_t r379; bool o380 = __builtin_add_overflow(t364, t378, &r379);
                            if (o380) gm_trap("integer overflow in `+`", gm_srckfibkpt681aa, 279, 18);
                            uint64_t t381 = r379;
                            gm_l39 = t381;
                            goto gm_lb39;
                        }
gm_lb40:;
                        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 270, 5);
                    }
gm_lb39:;
                }
gm_lb38:;
                uint64_t t382 = gm_l42;
                uint64_t r383; bool o384 = __builtin_add_overflow(t382, ((uint64_t)1ULL), &r383);
                uint64_t t385 = r383;
                gm_l42 = t385;
            }
        }
gm_lb36:;
    }
    {
        void * t386 = gm_l0;
        gm_t88rcucg1b7uk t387 = gm_l1;
        uint64_t t388 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t386, t387);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t389 = gm_l39;
        uint8_t t390 = (t388 > t389);
        if (t390) {
            void * t391 = (void *)((uint8_t *)&F.l37);
            void * t392 = gm_l0;
            gm_t88rcucg1b7uk t393 = gm_l1;
            uint64_t t394 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t392, t393);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t395 = gm_l39;
            uint64_t r396; bool o397 = __builtin_sub_overflow(t394, t395, &r396);
            if (o397) gm_trap("integer overflow in `-`", gm_srckfibkpt681aa, 281, 73);
            uint64_t t398 = r396;
            gm_t4ce0jd3tdro4 t399;
            GM_ST(uint64_t, ((uint8_t *)&t399 + 0), t398);
            gm_b16_8 t400 = gm_f_format_kl8i1sq((void *)NULL, cx, NULL, t399);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t401 = GM_LD(gm_b16_8, ((uint8_t *)&t400));
            gm_b0_1 t402 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t391, t401);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t403 = gm_l0;
        gm_t88rcucg1b7uk t404 = gm_l1;
        gm_b16_8 t405 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
        gm_b16_8 t406 = GM_LD(gm_b16_8, ((uint8_t *)&t405));
        gm_b16_8 t407;
        GM_ST(void *, (uint8_t *)&t407, (void *)(gm_s3p0rbs9hc3lg));
        GM_ST(uintptr_t, (uint8_t *)&t407 + 8, (uintptr_t)(1));
        gm_b16_8 t408 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t406, t407);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t409 = GM_LD(gm_b16_8, ((uint8_t *)&t408));
        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&t410));
        uint64_t t412 = gm_l40;
        gm_b16_8 t413 = gm_f_define_typed_m3mqpm3((void *)NULL, cx, NULL, t403, t404, t409, t411, t412);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t413);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_member_names_17el54k(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_mirror_lcjegsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_mirror_lcjegsf F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_th2lqbo77pvsc gm_l2; /* m */
    gm_th2lqbo77pvsc gm_l3; /* m */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_ti5ramhglnvdt gm_l4;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 600);
                uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_f_get_9k2rdij((void *)&gm_l4, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l4))[24] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l4), 24);
            }
            {
                memmove(gm_out, ((uint8_t *)&gm_l2), 24);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l1;
        gm_f_make_mirror_rudvl6p((void *)&gm_l3, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t10 = gm_l0;
        void * t11 = (void *)(((uint8_t *)t10) + 600);
        uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_b0_1 t13 = gm_f_put_dm7u1sg((void *)NULL, cx, NULL, t11, t12, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 24);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_mirror_text_cr5muc9(void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_param_cty_e8tvhrm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_payload_union_feshns2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_payload_union_feshns2 F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* tys */
    uint64_t gm_l3; /* size */
    uint64_t gm_l4; /* align */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_t88rcucg1b7uk gm_l8; /* t */
    GM_STACK_CHECK(&F, 607u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tlcm4lvu3g1a8 gm_l9;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_epvducg((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    gm_l3 = ((uint64_t)0ULL);
    gm_l4 = ((uint64_t)1ULL);
    gm_b16_8 t8 = gm_l1;
    gm_l5 = t8;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l6;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                uint64_t t12 = gm_l6;
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t15 = gm_l6;
                gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t15 * 4));
                gm_tlcm4lvu3g1a8 t17;
                GM_ST(uint32_t, (uint8_t *)&t17 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t17 + 0), t12);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t17 + 8), t16);
                gm_l9 = t17;
                {
                    {
                        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l7 = t18;
                        gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
                        gm_l8 = t19;
                        void * t20 = gm_l0;
                        gm_t88rcucg1b7uk t21 = gm_l8;
                        uint64_t t22 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t20, t21);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t23 = (t22 > ((uint64_t)0ULL));
                        if (t23) {
                            void * t24 = (void *)((uint8_t *)&F.l2);
                            void * t25 = gm_l0;
                            gm_t88rcucg1b7uk t26 = gm_l8;
                            gm_b16_8 t27 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t25, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t28 = gm_l7;
                            gm_t3877pk7lv748 t29;
                            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t27);
                            GM_ST(uint64_t, ((uint8_t *)&t29 + 16), t28);
                            gm_b16_8 t30 = gm_f_format_3buamil((void *)NULL, cx, NULL, &t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                            gm_b0_1 t32 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t24, t31);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t33 = gm_l3;
                            void * t34 = gm_l0;
                            gm_t88rcucg1b7uk t35 = gm_l8;
                            uint64_t t36 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t34, t35);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t37 = (t33 > t36 ? t33 : t36);
                            gm_l3 = t37;
                            uint64_t t38 = gm_l4;
                            void * t39 = gm_l0;
                            gm_t88rcucg1b7uk t40 = gm_l8;
                            uint64_t t41 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t39, t40);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t42 = (t38 > t41 ? t38 : t41);
                            gm_l4 = t42;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 297, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l6;
            uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
            uint64_t t46 = r44;
            gm_l6 = t46;
        }
    }
gm_lb1:;
    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t48 = ((t47 == ((uint64_t)0ULL)));
    if (t48) {
        memset(&(*(gm_t8ldkt09h6492 *)gm_out), 0, sizeof (*(gm_t8ldkt09h6492 *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&t49));
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(gm_s3p0rbs9hc3lg));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(1));
        gm_b16_8 t52 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t53;
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t52);
        gm_b16_8 t54 = gm_f_format_vgl5p2e((void *)NULL, cx, NULL, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&t54));
        uint64_t t56 = gm_l3;
        uint64_t t57 = gm_l4;
        gm_tgbgti82mf879 t58;
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t55);
        GM_ST(uint64_t, ((uint8_t *)&t58 + 16), t56);
        GM_ST(uint64_t, ((uint8_t *)&t58 + 24), t57);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8ldkt09h6492 *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8ldkt09h6492 *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8ldkt09h6492 *)gm_out) + 36, 0);
        GM_ST(gm_tgbgti82mf879, ((uint8_t *)&(*(gm_t8ldkt09h6492 *)gm_out)), t58);
        ((uint8_t *)&(*(gm_t8ldkt09h6492 *)gm_out))[32] = 1;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_plain_cty_q9lhlci(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_repr_53quqki(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_repr_53quqki F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* signed */
    uint16_t gm_l3; /* bits */
    uint16_t gm_l4; /* bits */
    gm_t88rcucg1b7uk gm_l5; /* inner */
    GM_STACK_CHECK(&F, 340u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5v8n6qrn4rh4 gm_l6;
    gm_t53at80pfdus3 gm_l7;
    gm_t5v8n6qrn4rh4 gm_l8;
    {
        void * t18 = gm_l0;
        gm_t88rcucg1b7uk t19 = gm_l1;
        gm_f_kind_ghvav22((void *)&gm_l7, t18, GM_CONV(gm_csguankko4lmhd, t19));
    }
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb2;
            }
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 8));
            gm_l2 = t22;
            uint16_t t23 = GM_LD(uint16_t, ((((uint8_t *)&gm_l7) + 8) + 2));
            gm_l3 = t23;
            uint8_t t24 = gm_l2;
            uint16_t t25 = gm_l3;
            uint32_t t26 = (uint32_t)t25;
            void * t27 = gm_l0;
            gm_t88rcucg1b7uk t28 = gm_l1;
            uint64_t t29 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tuglhjjmj2g58 t30;
            GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), t24);
            GM_ST(uint32_t, ((uint8_t *)&t30 + 4), t26);
            GM_ST(uint64_t, ((uint8_t *)&t30 + 8), t29);
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)0ULL));
            GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l6 + 8), t30);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)1ULL));
            if (!t32) {
                goto gm_lb3;
            }
            void * t33 = gm_l0;
            void * t34 = (void *)(((uint8_t *)t33) + 8);
            uint32_t t35 = gm_f_ptr_bits_glps5i7(t34);
            void * t36 = gm_l0;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t36) + 8));
            gm_tuglhjjmj2g58 t38;
            GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t38 + 4), t35);
            GM_ST(uint64_t, ((uint8_t *)&t38 + 8), t37);
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)0ULL));
            GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l6 + 8), t38);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)2ULL));
            if (!t40) {
                goto gm_lb4;
            }
            void * t41 = gm_l0;
            void * t42 = (void *)(((uint8_t *)t41) + 8);
            uint32_t t43 = gm_f_ptr_bits_glps5i7(t42);
            void * t44 = gm_l0;
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 8));
            gm_tuglhjjmj2g58 t46;
            GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t46 + 4), t43);
            GM_ST(uint64_t, ((uint8_t *)&t46 + 8), t45);
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)0ULL));
            GM_ST(gm_tuglhjjmj2g58, ((uint8_t *)&gm_l6 + 8), t46);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)3ULL));
            if (!t48) {
                goto gm_lb5;
            }
            uint16_t t49 = GM_LD(uint16_t, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t49;
            uint16_t t50 = gm_l4;
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)1ULL));
            GM_ST(uint16_t, ((uint8_t *)&gm_l6 + 8), t50);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)4ULL));
            if (!t52) {
                goto gm_lb6;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)2ULL));
            goto gm_lb1;
        }
gm_lb6:;
        {
            {
                {
                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)8ULL));
                    if (!t54) {
                        goto gm_lb9;
                    }
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t56 = (uint8_t)(t55 == ((uint8_t)9ULL));
                    if (!t56) {
                        goto gm_lb10;
                    }
                    goto gm_lb8;
                }
gm_lb10:;
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)7ULL));
                    if (!t58) {
                        goto gm_lb11;
                    }
                    goto gm_lb8;
                }
gm_lb11:;
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)16ULL));
                    if (!t60) {
                        goto gm_lb12;
                    }
                    goto gm_lb8;
                }
gm_lb12:;
                goto gm_lb7;
            }
gm_lb8:;
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)3ULL));
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)13ULL));
            if (!t62) {
                goto gm_lb13;
            }
            gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
            gm_l5 = t63;
            void * t64 = gm_l0;
            void * t65 = GM_LD(void *, ((uint8_t *)t64));
            gm_t88rcucg1b7uk t66 = gm_l5;
            uint8_t t67 = gm_f_nullable_pointer_7qfmn6o(t65, GM_CONV(gm_csguankko4lmhd, t66));
            if (t67) {
                GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l8 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l8 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)3ULL));
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l8 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l8 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l8 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l8 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l8 + 16, 0);
                GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)6ULL));
            }
            memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l8), 24);
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)15ULL));
            if (!t69) {
                goto gm_lb14;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)4ULL));
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)25ULL));
            if (!t71) {
                goto gm_lb15;
            }
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)5ULL));
            goto gm_lb1;
        }
gm_lb15:;
        {
            GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)6ULL));
            goto gm_lb1;
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 143, 55);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l6), 24);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_kk94re3(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_typed_stkcgvr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_typed_stkcgvr F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_th2lqbo77pvsc gm_l2; /* m */
    gm_th2lqbo77pvsc gm_l3; /* m */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_ti5ramhglnvdt gm_l4;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 408);
                uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                gm_f_get_9k2rdij((void *)&gm_l4, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l4))[24] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)&gm_l4), 24);
            }
            {
                memmove(gm_out, ((uint8_t *)&gm_l2), 24);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l1;
        gm_f_make_typed_2bh0dpj((void *)&gm_l3, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t10 = gm_l0;
        void * t11 = (void *)(((uint8_t *)t10) + 408);
        uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_b0_1 t13 = gm_f_put_dm7u1sg((void *)NULL, cx, NULL, t11, t12, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 24);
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
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_9mijhtc(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_vector_typedef_vpgf6u8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_vector_typedef_vpgf6u8 F;
    void * gm_l0; /* ty */
    gm_b16_8 gm_l1; /* lane */
    gm_b16_8 gm_l2; /* tag */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* bytes */
    gm_b16_8 gm_l5; /* name */
    GM_STACK_CHECK(&F, 415u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l6;
    gm_tqs5p4n2tq19v gm_l7;
    uint64_t t5 = gm_l3;
    gm_b16_8 t6 = gm_l2;
    gm_tf1bjg81u0glv t7;
    GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t6);
    gm_b16_8 t8 = gm_f_format_dtmr1c2((void *)NULL, cx, NULL, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t8;
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 752);
    gm_b16_8 t11 = gm_l5;
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
    gm_tqs5p4n2tq19v t13 = gm_f_get_p217beu(t10, t12);
    gm_l7 = t13;
    {
        {
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (t14) {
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
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 329, 8);
    }
gm_lb1:;
    uint8_t t15 = gm_l6;
    if (t15) {
        void * t16 = gm_l0;
        void * t17 = (void *)(((uint8_t *)t16) + 752);
        gm_b16_8 t18 = gm_l5;
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        gm_b0_1 t20 = gm_f_put_5c6qgui((void *)NULL, cx, NULL, t17, t19, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 560);
        gm_b16_8 t23 = gm_l1;
        gm_b16_8 t24 = gm_l5;
        uint64_t t25 = gm_l3;
        uint64_t t26 = gm_l4;
        uint64_t r27; bool o28 = __builtin_mul_overflow(t25, t26, &r27);
        if (o28) gm_trap("integer overflow in `*`", gm_srckfibkpt681aa, 331, 94);
        uint64_t t29 = r27;
        gm_tftksr4op114e t30;
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t23);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t24);
        GM_ST(uint64_t, ((uint8_t *)&t30 + 32), t29);
        gm_b0_1 t31 = gm_f_write_1h8ac6i((void *)NULL, cx, NULL, t22, &t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t32 = gm_l5;
    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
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
