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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_b16_8 f3; } gm_t26d2uc07m5o2;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; } gm_t2p74ki8sl4an;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; uint64_t f3; gm_t3mf58gv9kf3n f4; } gm_t4c7ipjj9s3fp;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_tg9l3k9j9m9b9;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; gm_tl874t2atnlh3 f3; } gm_tis7ttivmj935;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t f3; uint8_t pe[3]; } gm_tkrkmsnb6m1b7;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tllos8achgacq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t f3; uint8_t pe[2]; } gm_tppdoi1slt2pr;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_tl874t2atnlh3 f2; gm_b16_8 f3; } gm_tt384v6n8ojib;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t pe[3]; } gm_tt7dbdq4n1egc;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t26d2uc07m5o2) == 48 && _Alignof(gm_t26d2uc07m5o2) == 8 && offsetof(gm_t26d2uc07m5o2, f0) == 0 && offsetof(gm_t26d2uc07m5o2, f1) == 16 && offsetof(gm_t26d2uc07m5o2, f2) == 28 && offsetof(gm_t26d2uc07m5o2, f3) == 32, "layout of `(name: string, span: Span, vis: Visibility, what: string)`");
_Static_assert(sizeof(gm_t2p74ki8sl4an) == 24 && _Alignof(gm_t2p74ki8sl4an) == 4 && offsetof(gm_t2p74ki8sl4an, f0) == 0 && offsetof(gm_t2p74ki8sl4an, f1) == 12, "layout of `(Span, Span)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4c7ipjj9s3fp) == 56 && _Alignof(gm_t4c7ipjj9s3fp) == 8 && offsetof(gm_t4c7ipjj9s3fp, f0) == 0 && offsetof(gm_t4c7ipjj9s3fp, f1) == 16 && offsetof(gm_t4c7ipjj9s3fp, f2) == 24 && offsetof(gm_t4c7ipjj9s3fp, f3) == 32 && offsetof(gm_t4c7ipjj9s3fp, f4) == 40, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; } gm_t6htphat2tk14;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { void * f0; uint8_t f1; uint8_t p2[7]; gm_t4c7ipjj9s3fp f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_t4c7ipjj9s3fp f5; gm_trqfvmjtt4sij f6; } gm_tad8216qc9dro;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tg9l3k9j9m9b9) == 72 && _Alignof(gm_tg9l3k9j9m9b9) == 8 && offsetof(gm_tg9l3k9j9m9b9, f0) == 0 && offsetof(gm_tg9l3k9j9m9b9, f1) == 16 && offsetof(gm_tg9l3k9j9m9b9, f2) == 32 && offsetof(gm_tg9l3k9j9m9b9, f3) == 48 && offsetof(gm_tg9l3k9j9m9b9, f4) == 64, "layout of `Dangling`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tppdoi1slt2pr v0; gm_t08olq97rscn3 v1; gm_tt384v6n8ojib v2; gm_tt7dbdq4n1egc v3; gm_toceffb697p0u v4; gm_tl874t2atnlh3 v5; gm_t26d2uc07m5o2 v6; gm_tllos8achgacq v7; gm_tkrkmsnb6m1b7 v8; gm_tis7ttivmj935 v9; gm_tis7ttivmj935 v10; gm_tl874t2atnlh3 v11; gm_t2p74ki8sl4an v12; gm_t2p74ki8sl4an v13; } f1; } gm_tgitt824hikn0;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tis7ttivmj935) == 56 && _Alignof(gm_tis7ttivmj935) == 8 && offsetof(gm_tis7ttivmj935, f0) == 0 && offsetof(gm_tis7ttivmj935, f1) == 16 && offsetof(gm_tis7ttivmj935, f2) == 32 && offsetof(gm_tis7ttivmj935, f3) == 44, "layout of `(span: Span, name: string, local: Span, origin: Span)`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
_Static_assert(sizeof(gm_tkrkmsnb6m1b7) == 48 && _Alignof(gm_tkrkmsnb6m1b7) == 8 && offsetof(gm_tkrkmsnb6m1b7, f0) == 0 && offsetof(gm_tkrkmsnb6m1b7, f1) == 16 && offsetof(gm_tkrkmsnb6m1b7, f2) == 32 && offsetof(gm_tkrkmsnb6m1b7, f3) == 44, "layout of `(span: Span, name: string, catch_all: Span, is_result: bool)`");
_Static_assert(sizeof(gm_tllos8achgacq) == 64 && _Alignof(gm_tllos8achgacq) == 8 && offsetof(gm_tllos8achgacq, f0) == 0 && offsetof(gm_tllos8achgacq, f1) == 16 && offsetof(gm_tllos8achgacq, f2) == 32 && offsetof(gm_tllos8achgacq, f3) == 48, "layout of `(span: Span, name: string, local: Span, why: string)`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tppdoi1slt2pr) == 32 && _Alignof(gm_tppdoi1slt2pr) == 8 && offsetof(gm_tppdoi1slt2pr, f0) == 0 && offsetof(gm_tppdoi1slt2pr, f1) == 16 && offsetof(gm_tppdoi1slt2pr, f2) == 28 && offsetof(gm_tppdoi1slt2pr, f3) == 29, "layout of `(name: string, span: Span, param: bool, assigned: bool)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt384v6n8ojib) == 56 && _Alignof(gm_tt384v6n8ojib) == 8 && offsetof(gm_tt384v6n8ojib, f0) == 0 && offsetof(gm_tt384v6n8ojib, f1) == 16 && offsetof(gm_tt384v6n8ojib, f2) == 28 && offsetof(gm_tt384v6n8ojib, f3) == 40, "layout of `(name: string, span: Span, item: Span, what: string)`");
_Static_assert(sizeof(gm_tt7dbdq4n1egc) == 28 && _Alignof(gm_tt7dbdq4n1egc) == 4 && offsetof(gm_tt7dbdq4n1egc, f0) == 0 && offsetof(gm_tt7dbdq4n1egc, f1) == 12 && offsetof(gm_tt7dbdq4n1egc, f2) == 24, "layout of `(span: Span, operand: Span, same: bool)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { uint64_t f0; gm_tmb01slovb6mb f1; } gm_tv6kfc58ckdtk;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t6htphat2tk14) == 8 && _Alignof(gm_t6htphat2tk14) == 1 && offsetof(gm_t6htphat2tk14, f0) == 0 && offsetof(gm_t6htphat2tk14, f1) == 2 && offsetof(gm_t6htphat2tk14, f2) == 4 && offsetof(gm_t6htphat2tk14, f3) == 6, "layout of `(BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_tad8216qc9dro) == 248 && _Alignof(gm_tad8216qc9dro) == 8 && offsetof(gm_tad8216qc9dro, f0) == 0 && offsetof(gm_tad8216qc9dro, f1) == 8 && offsetof(gm_tad8216qc9dro, f2) == 16 && offsetof(gm_tad8216qc9dro, f3) == 72 && offsetof(gm_tad8216qc9dro, f4) == 112 && offsetof(gm_tad8216qc9dro, f5) == 152 && offsetof(gm_tad8216qc9dro, f6) == 208, "layout of `Checked`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tgitt824hikn0) == 72 && _Alignof(gm_tgitt824hikn0) == 8 && offsetof(gm_tgitt824hikn0, f0) == 0 && offsetof(gm_tgitt824hikn0, f1) == 8, "layout of `Finding`");
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tv6kfc58ckdtk) == 48 && _Alignof(gm_tv6kfc58ckdtk) == 8 && offsetof(gm_tv6kfc58ckdtk, f0) == 0 && offsetof(gm_tv6kfc58ckdtk, f1) == 8, "layout of `(i: usize, x: LocalDecl)`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; gm_tiilmfd16v3fc v3; gm_tnpifv20irnph v4; uint32_t v5; gm_tcc1rq4n1avb2 v6; gm_t88rcucg1b7uk v7; gm_tkhefsnf04npe v8; uint64_t v9; gm_t88rcucg1b7uk v10; } f1; } gm_tp38dar543rag;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tp38dar543rag v0; } f1; } gm_tp1trk42ge821;
_Static_assert(sizeof(gm_tp38dar543rag) == 112 && _Alignof(gm_tp38dar543rag) == 8 && offsetof(gm_tp38dar543rag, f0) == 0 && offsetof(gm_tp38dar543rag, f1) == 8, "layout of `DeclValue`");
_Static_assert(sizeof(gm_tp1trk42ge821) == 120 && _Alignof(gm_tp1trk42ge821) == 8 && offsetof(gm_tp1trk42ge821, f0) == 0 && offsetof(gm_tp1trk42ge821, f1) == 8, "layout of `DeclState`");
struct gm_fr_analyze_np1m50h {
    gm_frame h;
    gm_tad8216qc9dro l4; /* c */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_assigned_53ipnmg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_binds_busqeo0 {
    gm_frame h;
    void * l0; /* c */
    uint32_t l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_block_stmts_c2nnk6m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bool_lit_q44074e {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_contains_14ai471 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_empty_slice_behvl9q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gk4cjgd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gm6v230 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_otc7v7a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_60fjn21 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
};
struct gm_fr_file_ok_4j31vl0 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_89mc34p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_qhhgftb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_generic_of_1861hm9 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_ptr_1a4voen {
    gm_frame h;
    void * ret;
};
struct gm_fr_get_q3uemcr {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_rlnefnq {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_hash_map_t9h7o8p {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_hash_map_tvpcibu {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_is_array_p7ehais {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_decl_used_oldf2ja {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_used_outside_tbk81ks {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_1aqn740 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fsi5en1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mutate_oi1s4vs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_needless_pub_jqsnq13 {
    gm_frame h;
    gm_tkacitepg5fk0 l11; /* a */
    gm_tv2uf4leil5hq l12; /* b */
    gm_tp1trk42ge821 l13; /* state */
    gm_tp38dar543rag l14; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_path_eq_l3qbb7v {
    gm_frame h;
    gm_tbci5ospk5nnn l20; /* x */
    gm_tbci5ospk5nnn l21; /* y */
    uint8_t ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_rqlbv1e {
    gm_frame h;
    gm_tgitt824hikn0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s4q134v {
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
struct gm_fr_regrow_3n5udep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vm8t3ct {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_root_oq23mha {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_run_checks_c17ks6r {
    gm_frame h;
    gm_b16_8 l1; /* scoped */
    gm_trqfvmjtt4sij l4; /* fn_decl */
    gm_tp38dar543rag l10; /* v */
    gm_trqfvmjtt4sij l17; /* calls */
    gm_trqfvmjtt4sij l29; /* calls */
    gm_trqfvmjtt4sij l37; /* growth */
    gm_trqfvmjtt4sij l42; /* dangling */
    gm_tg9l3k9j9m9b9 l45; /* d */
    gm_tmb01slovb6mb l51; /* l */
    gm_tv2uf4leil5hq l65; /* b */
    gm_tkacitepg5fk0 l69; /* a */
    gm_tp1trk42ge821 l70; /* state */
    gm_tp38dar543rag l73; /* v */
    gm_trqfvmjtt4sij l85; /* kept */
    gm_tgitt824hikn0 l88; /* f */
    gm_b0_1 ret;
};
struct gm_fr_same_value_7pehjnc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_use_of_q9agaul {
    gm_frame h;
    void * ret;
};
struct gm_fr_visit_unu9ms6 {
    gm_frame h;
    void * l0; /* c */
    uint32_t l1; /* f */
    void * l3; /* calls */
    gm_tsth9qu1dv0g3 l9; /* callee */
    gm_t710lsrq1m8gk l23; /* x */
    gm_t710lsrq1m8gk l40; /* x */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_analyze_np1m50h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_14ai471(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_behvl9q(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gk4cjgd(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gm6v230(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_file_ok_4j31vl0(void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_c753csd(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_dlnutct(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_efqiqfc(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_89mc34p(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_qhhgftb(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_frame_up_h0ddp1d(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_generic_of_1861hm9(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_get_ptr_1a4voen(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_rlnefnq(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_growth_summaries_dguakce(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_is_array_p7ehais(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_decl_used_oldf2ja(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_used_outside_tbk81ks(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_1aqn740(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_s39veq6(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mutated_copies_vc6lpss(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_path_eq_l3qbb7v(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_possible_dangling_addres_d403vr0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_present_only_bindings_ug2i6dq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_3g1tdpr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_he2q4rq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t736djc66po0l gm_f_root_oq23mha(void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_same_value_7pehjnc(void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_stale_element_pointers_jjgn0ll(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void * gm_f_use_of_q9agaul(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3);
extern uint8_t gm_c9b4lh7gft4[4] __attribute__((aligned(4)));
extern uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1ft2nrvnhcbp[10];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_sa0amdcmvej1l[14];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sg3kpa3h16no3[7];
extern const uint8_t gm_skr6p9lfc5ftp[11];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_spe8t3e79vnal[7];
extern const uint8_t gm_sptnm8c6c52dr[7];
extern const uint8_t gm_sq0dqiq83b924[9];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_src6lm8esmv16p1[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srco9vbah234t6e[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_svklio0qebpog[9];
extern const uint8_t gm_svqdrhms9i231[7];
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
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bool_lit_q44074e F;
    void * gm_l0; /* x */
    uint8_t gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 29u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)3ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 8));
            gm_l1 = t7;
            uint8_t t8 = gm_l1;
            gm_tqs5p4n2tq19v t9;
            GM_ST(uint8_t, ((uint8_t *)&t9), t8);
            ((uint8_t *)&t9)[1] = 1;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tqs5p4n2tq19v t10;
    memset(&t10, 0, sizeof t10);
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_contains_14ai471(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_14ai471 F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t7 = gm_f_find_efqiqfc(t5, t6);
    gm_l3 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
            if (t8) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 173, 12);
    }
gm_lb1:;
    uint8_t t9 = gm_l2;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_behvl9q(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_behvl9q F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 689, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 689, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gk4cjgd(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gk4cjgd F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 689, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gm6v230(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gm6v230 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 689, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_otc7v7a F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 689, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 689, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 689, 10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_89mc34p(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_89mc34p F;
    void * gm_l0; /* child */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l3));
    gm_b0_1 t6 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_qhhgftb(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_qhhgftb F;
    void * gm_l0; /* q */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_binds_busqeo0 *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_binds_busqeo0 *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    gm_b0_1 t5 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_generic_of_1861hm9(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_generic_of_1861hm9 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tiilmfd16v3fc gm_l2; /* inst */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, (((uint8_t *)t4) + 344));
            uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 344) + 8));
            uint32_t t7 = gm_l1;
            if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srclv0dcbbfhves, 627, 16);
            uint8_t t8 = (uint8_t)((((((uint8_t *)t5) + (uintptr_t)t7 * 136) + 96))[24] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t5) + (uintptr_t)t7 * 136) + 96), 24);
            uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    uint32_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_get_ptr_1a4voen(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ptr_1a4voen F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_c753csd(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l2;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbsc23is03ttm, 147, 13);
    void * t11 = (void *)((((uint8_t *)t8) + (uintptr_t)t10 * 64) + 16);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_q3uemcr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_iegifbl(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 139, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 12) + 8));
    gm_t9805qtonbsag t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_rlnefnq(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_rlnefnq F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_dlnutct(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 139, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 20) + 16));
    gm_t9805qtonbsag t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_t9h7o8p F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gm6v230();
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
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_tvpcibu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gk4cjgd();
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_decl_used_oldf2ja(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_decl_used_oldf2ja F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 2792) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 2792));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 2792) + 8));
        uint64_t t9 = gm_l1;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_src6lm8esmv16p1, 61, 85);
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t7) + (uintptr_t)t9 * 1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_used_outside_tbk81ks(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_used_outside_tbk81ks F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 2832) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 2832));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 2832) + 8));
        uint64_t t9 = gm_l1;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_src6lm8esmv16p1, 64, 91);
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t7) + (uintptr_t)t9 * 1));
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
inline __attribute__((aligned(4))) void gm_f_list_1aqn740(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1aqn740 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_behvl9q();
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
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fsi5en1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_otc7v7a();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_mutate_oi1s4vs F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t736djc66po0l gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            void * t6 = gm_l2;
            gm_t736djc66po0l t7 = gm_f_root_oq23mha(t4, t5, t6);
            gm_l4 = t7;
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tcc1rq4n1avb2 t9 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            void * t10 = gm_l0;
            gm_tcc1rq4n1avb2 t11 = gm_l3;
            void * t12 = gm_f_use_of_q9agaul((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (((uint8_t *)t12) + 40), ((uint8_t)1));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rqlbv1e F;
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
        gm_b16_8 t9 = gm_f_empty_slice_behvl9q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3n5udep((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1) {
    struct gm_fr_push_s4q134v F;
    void * gm_l0; /* l */
    gm_tf5srh4mp4b3i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_otc7v7a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vm8t3ct((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tf5srh4mp4b3i t15 = gm_l1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3n5udep F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vm8t3ct F;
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
__attribute__((aligned(4))) void gm_f_analyze_np1m50h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_analyze_np1m50h F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* program */
    gm_b16_8 gm_l2; /* scoped */
    uint64_t gm_l3; /* cn */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 873u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            void * t16 = gm_l0;
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t16) + 2096) + 8));
            uint8_t t18 = (t15 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 2096));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 2096) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srco9vbah234t6e, 85, 12);
                gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t20) + (uintptr_t)t22 * 88) + 72));
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                uint8_t t25 = (uint8_t)((t24 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
                if (t25) {
                    void * t27 = gm_l0;
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2096));
                    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2096) + 8));
                    uint64_t t31 = gm_l3;
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srco9vbah234t6e, 86, 38);
                    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t29) + (uintptr_t)t31 * 88) + 16));
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 2096));
                    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 2096) + 8));
                    uint64_t t36 = gm_l3;
                    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srco9vbah234t6e, 86, 57);
                    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 28));
                    void * t38 = gm_f_const_value_fr4coi4((void *)NULL, cx, NULL, t27, t32, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t39 = gm_l3;
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srco9vbah234t6e, 88, 9);
                uint64_t t42 = r40;
                gm_l3 = t42;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t43 = gm_l0;
        uint8_t t44 = gm_l1;
        gm_t4c7ipjj9s3fp t45;
        gm_f_hash_map_tvpcibu((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t46;
        gm_f_list_s83jn2q((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t47;
        gm_f_list_s83jn2q((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4c7ipjj9s3fp t48;
        gm_f_hash_map_t9h7o8p((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t49;
        gm_f_list_1aqn740((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tad8216qc9dro t50;
        GM_ST(uint8_t, (uint8_t *)&t50 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t50 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t50 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t50 + 0), t43);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 8), t44);
        GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&t50 + 16), t45);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 72), t46);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 112), t47);
        GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&t50 + 152), t48);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 208), t49);
        F.l4 = t50;
    }
    gm_l6 = ((uint64_t)0ULL);
    void * t51 = gm_l0;
    void * t52 = GM_LD(void *, ((uint8_t *)t51));
    uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t52) + 240) + 8));
    gm_l5 = t53;
    {
        for (;;) {
            uint64_t t54 = gm_l6;
            uint64_t t55 = gm_l5;
            uint8_t t56 = (t54 < t55);
            if (!t56) {
                goto gm_lb4;
            }
            {
                {
                    {
                        void * t57 = (void *)(((uint8_t *)&F.l4) + 72);
                        gm_b0_1 t58 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t57, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 99, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t59 = gm_l6;
            uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
            uint64_t t62 = r60;
            gm_l6 = t62;
        }
    }
gm_lb4:;
    gm_l8 = ((uint64_t)0ULL);
    void * t63 = gm_l0;
    uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)t63) + 344) + 8));
    gm_l7 = t64;
    {
        for (;;) {
            uint64_t t65 = gm_l8;
            uint64_t t66 = gm_l7;
            uint8_t t67 = (t65 < t66);
            if (!t67) {
                goto gm_lb9;
            }
            {
                {
                    {
                        void * t68 = (void *)(((uint8_t *)&F.l4) + 112);
                        gm_b0_1 t69 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t68, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 100, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t70 = gm_l8;
            uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
            uint64_t t73 = r71;
            gm_l8 = t73;
        }
    }
gm_lb9:;
    void * t74 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t75 = gm_l2;
    gm_b0_1 t76 = gm_f_run_checks_c17ks6r((void *)NULL, cx, NULL, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, (((uint8_t *)&F.l4) + 208), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_assigned_53ipnmg F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    void * gm_l4; /* u */
    uint8_t gm_l5; /* seen */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tl874t2atnlh3 gm_l8; /* w */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t736djc66po0l gm_l12;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l1;
    void * t17 = gm_l2;
    gm_b0_1 t18 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l2;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)14ULL));
            if (!t21) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 392, 8);
    }
gm_lb1:;
    uint8_t t22 = gm_l10;
    if (t22) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t23 = gm_l2;
        {
            {
                uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)15ULL));
                if (!t25) {
                    goto gm_lb5;
                }
                gm_l11 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l11 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 392, 35);
        }
gm_lb4:;
        uint8_t t26 = gm_l11;
        gm_l9 = t26;
    }
    uint8_t t27 = gm_l9;
    if (t27) {
        {
            {
                void * t28 = gm_l0;
                uint32_t t29 = gm_l1;
                void * t30 = gm_l2;
                gm_t736djc66po0l t31 = gm_f_root_oq23mha(t28, t29, t30);
                gm_l12 = t31;
                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (!t32) {
                    goto gm_lb8;
                }
                gm_tcc1rq4n1avb2 t33 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l12));
                gm_l3 = t33;
                void * t34 = gm_l0;
                gm_tcc1rq4n1avb2 t35 = gm_l3;
                void * t36 = gm_f_use_of_q9agaul((void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t36;
                gm_l5 = ((uint8_t)0);
                void * t37 = gm_l4;
                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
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
                                    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + (uintptr_t)t44 * 12));
                                    gm_l8 = t45;
                                    gm_tl874t2atnlh3 t46 = gm_l8;
                                    void * t47 = gm_l2;
                                    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
                                    uint8_t t49 = (gm_eqff85ac10o3(((uint8_t *)&t46), ((uint8_t *)&t48)));
                                    if (t49) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 396, 13);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t50 = gm_l7;
                        uint64_t r51; bool o52 = __builtin_add_overflow(t50, ((uint64_t)1ULL), &r51);
                        uint64_t t53 = r51;
                        gm_l7 = t53;
                    }
                }
gm_lb9:;
                uint8_t t54 = gm_l5;
                uint8_t t55 = (uint8_t)!t54;
                if (t55) {
                    void * t56 = gm_l4;
                    void * t57 = (void *)((uint8_t *)t56);
                    void * t58 = gm_l2;
                    gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t58) + 72));
                    gm_b0_1 t60 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t57, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_binds_busqeo0 F;
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t5 = gm_l2;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)t5) + 8) + 8));
            gm_l3 = t8;
            void * t9 = F.l0;
            void * t10 = (void *)(((uint8_t *)t9) + 152);
            uint32_t t11 = F.l1;
            uint32_t t12 = gm_l3;
            gm_tcc1rq4n1avb2 t13;
            GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t11);
            GM_ST(uint32_t, ((uint8_t *)&t13 + 4), t12);
            gm_b0_1 t14 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t10, t13, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t15 = gm_l2;
            gm_closure t16 = ((gm_closure){(void *)gm_f_fn_qhhgftb, (void *)&F.h, cx});
            gm_f_for_each_subpat_arlrtrm(t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 358, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_block_stmts_c2nnk6m F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* stmts */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_trcmmd12cefb1 gm_l5; /* st */
    uint32_t gm_l6; /* local */
    gm_b16_8 gm_l7; /* locals */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t9805qtonbsag gm_l10; /* l */
    uint32_t gm_l11; /* id */
    void * gm_l12; /* place */
    void * gm_l13; /* value */
    gm_b16_8 gm_l14; /* places */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    void * gm_l17; /* p */
    void * gm_l18; /* x */
    GM_STACK_CHECK(&F, 856u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t29 = gm_l2;
    gm_l3 = t29;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l4;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t35 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t33) + (uintptr_t)t35 * 32), 32);
                        {
                            {
                                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t38;
                                void * t39 = gm_l0;
                                void * t40 = (void *)(((uint8_t *)t39) + 152);
                                uint32_t t41 = gm_l1;
                                uint32_t t42 = gm_l6;
                                gm_tcc1rq4n1avb2 t43;
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 0), t41);
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t42);
                                gm_b0_1 t44 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t40, t43, ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)1ULL));
                                if (!t46) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l7 = t47;
                                gm_b16_8 t48 = gm_l7;
                                gm_l8 = t48;
                                gm_l9 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t49 = gm_l9;
                                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint8_t t51 = (t49 < t50);
                                        if (!t51) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t54 = gm_l9;
                                            {
                                                {
                                                    gm_t9805qtonbsag t55 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t52) + (uintptr_t)t54 * 8));
                                                    gm_l10 = t55;
                                                    {
                                                        {
                                                            uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
                                                            if (!t56) {
                                                                goto gm_lb15;
                                                            }
                                                            uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                                            gm_l11 = t57;
                                                            void * t58 = gm_l0;
                                                            void * t59 = (void *)(((uint8_t *)t58) + 152);
                                                            uint32_t t60 = gm_l1;
                                                            uint32_t t61 = gm_l11;
                                                            gm_tcc1rq4n1avb2 t62;
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 0), t60);
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 4), t61);
                                                            gm_b0_1 t63 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t59, t62, ((uint8_t)1));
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
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 370, 17);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t64 = gm_l9;
                                        uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                                        uint64_t t67 = r65;
                                        gm_l9 = t67;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t69 = (uint8_t)(t68 == ((uint8_t)2ULL));
                                if (!t69) {
                                    goto gm_lb16;
                                }
                                void * t70 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l12 = t70;
                                void * t71 = GM_LD(void *, ((((uint8_t *)&gm_l5) + 8) + 8));
                                gm_l13 = t71;
                                void * t72 = gm_l0;
                                uint32_t t73 = gm_l1;
                                void * t74 = gm_l12;
                                gm_b0_1 t75 = gm_f_assigned_53ipnmg((void *)NULL, cx, NULL, t72, t73, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        void * t76 = gm_l0;
                                        void * t77 = gm_l12;
                                        void * t78 = gm_l13;
                                        uint8_t t79 = gm_f_same_value_7pehjnc(t76, t77, t78);
                                        if (!t79) {
                                            goto gm_lb18;
                                        }
                                        void * t80 = gm_l12;
                                        gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t80) + 72));
                                        gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t83 = (!gm_eqff85ac10o3(((uint8_t *)&t81), ((uint8_t *)&t82)));
                                        if (!t83) {
                                            goto gm_lb18;
                                        }
                                        void * t84 = gm_l13;
                                        gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 72));
                                        gm_tl874t2atnlh3 t86 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t87 = (!gm_eqff85ac10o3(((uint8_t *)&t85), ((uint8_t *)&t86)));
                                        if (!t87) {
                                            goto gm_lb18;
                                        }
                                        void * t88 = gm_l0;
                                        void * t89 = (void *)(((uint8_t *)t88) + 208);
                                        void * t90 = gm_l12;
                                        gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 72));
                                        void * t92 = gm_l13;
                                        gm_tl874t2atnlh3 t93 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t92) + 72));
                                        gm_tl874t2atnlh3 t94 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t91), GM_CONV(gm_cseahvg8v7p0vs, t93)));
                                        gm_tgitt824hikn0 t95;
                                        memset(&t95, 0, sizeof t95);
                                        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)5ULL));
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t95 + 8), t94);
                                        gm_b0_1 t96 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t89, &t95);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                }
gm_lb17:;
                                goto gm_lb6;
                            }
gm_lb16:;
                            {
                                uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t98 = (uint8_t)(t97 == ((uint8_t)3ULL));
                                if (!t98) {
                                    goto gm_lb19;
                                }
                                gm_b16_8 t99 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l14 = t99;
                                gm_b16_8 t100 = gm_l14;
                                gm_l15 = t100;
                                gm_l16 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t101 = gm_l16;
                                        uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t103 = (t101 < t102);
                                        if (!t103) {
                                            goto gm_lb20;
                                        }
                                        {
                                            void * t104 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t106 = gm_l16;
                                            {
                                                {
                                                    void * t107 = GM_LD(void *, (((uint8_t *)t104) + (uintptr_t)t106 * 8));
                                                    gm_l17 = t107;
                                                    {
                                                        {
                                                            uint8_t t108 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                                                            if (!t108) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t109 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                            gm_l18 = t109;
                                                            void * t110 = gm_l0;
                                                            uint32_t t111 = gm_l1;
                                                            void * t112 = gm_l18;
                                                            gm_b0_1 t113 = gm_f_assigned_53ipnmg((void *)NULL, cx, NULL, t110, t111, t112);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    goto gm_lb23;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 381, 17);
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                        uint64_t t114 = gm_l16;
                                        uint64_t r115; bool o116 = __builtin_add_overflow(t114, ((uint64_t)1ULL), &r115);
                                        uint64_t t117 = r115;
                                        gm_l16 = t117;
                                    }
                                }
gm_lb20:;
                                goto gm_lb6;
                            }
gm_lb19:;
                            {
                                goto gm_lb6;
                            }
gm_lb27:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 367, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 366, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t118 = gm_l4;
            uint64_t r119; bool o120 = __builtin_add_overflow(t118, ((uint64_t)1ULL), &r119);
            uint64_t t121 = r119;
            gm_l4 = t121;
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
extern __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_file_ok_4j31vl0(void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0) {
    struct gm_fr_file_ok_4j31vl0 F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_tl874t2atnlh3 t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (!gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1) + 8));
        if (!((uint64_t)(t6) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 107, 90);
        uint32_t t7 = (uint32_t)t6;
        uint8_t t8 = (t5 < t7);
        gm_l2 = t8;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t9 = gm_l2;
    if (t9) {
        void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1) + 8));
        uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srco9vbah234t6e, 107, 113);
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1));
        gm_l1 = t13;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_89mc34p(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_qhhgftb(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_array_p7ehais(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_array_p7ehais F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_t53at80pfdus3 gm_l3;
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t9, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            {
                {
                    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t12 = (uint8_t)(t11 == ((uint8_t)11ULL));
                    if (!t12) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)20ULL));
                    if (!t14) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 279, 61);
    }
gm_lb1:;
    uint8_t t15 = gm_l2;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_needless_pub_jqsnq13 F;
    void * gm_l0; /* c */
    uint64_t gm_l1; /* d */
    gm_b16_8 gm_l2; /* scoped */
    void * gm_l3; /* s */
    void * gm_l4; /* decl */
    gm_b16_8 gm_l5; /* name */
    uint8_t gm_l6; /* candidate */
    gm_tl874t2atnlh3 gm_l7; /* span */
    uint8_t gm_l8; /* file_ok */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 660u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    gm_l3 = t28;
    void * t29 = gm_l3;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 240));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 240) + 8));
    uint64_t t33 = gm_l1;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srco9vbah234t6e, 237, 14);
    void * t34 = (void *)(((uint8_t *)t31) + (uintptr_t)t33 * 216);
    gm_l4 = t34;
    void * t35 = gm_l4;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)t35));
    gm_l5 = t36;
    void * t37 = gm_l4;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
            if (!t43) {
                goto gm_lb4;
            }
            void * t44 = gm_l0;
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t44) + 8));
            gm_l6 = t45;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 239, 18);
    }
gm_lb1:;
    void * t46 = gm_l4;
    gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 16));
    gm_l7 = t47;
    gm_tl874t2atnlh3 t48 = gm_l7;
    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t50 = (!gm_eqff85ac10o3(((uint8_t *)&t48), ((uint8_t *)&t49)));
    if (t50) {
        uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 245, 57);
        uint32_t t53 = (uint32_t)t52;
        uint8_t t54 = (t51 < t53);
        gm_l16 = t54;
    } else {
        gm_l16 = ((uint8_t)0);
    }
    uint8_t t55 = gm_l16;
    if (t55) {
        void * t56 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srco9vbah234t6e, 245, 80);
        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t58 * 1));
        gm_l15 = t59;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t60 = gm_l15;
    gm_l8 = t60;
    uint8_t t61 = gm_l6;
    uint8_t t62 = (uint8_t)!t61;
    if (t62) {
        gm_l20 = ((uint8_t)1);
    } else {
        gm_b16_8 t63 = gm_l5;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(4));
        uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
        gm_l20 = t65;
    }
    uint8_t t66 = gm_l20;
    if (t66) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t67 = gm_l3;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = GM_LD(void *, (((uint8_t *)t68) + 200));
        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 200) + 8));
        void * t71 = gm_l4;
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t71) + 32));
        if ((uintptr_t)t72 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t72, t70, gm_srco9vbah234t6e, 246, 43);
        uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t69) + (uintptr_t)t72 * 184) + 112));
        gm_l19 = t73;
    }
    uint8_t t74 = gm_l19;
    if (t74) {
        gm_l18 = ((uint8_t)1);
    } else {
        uint8_t t75 = gm_l8;
        uint8_t t76 = (uint8_t)!t75;
        gm_l18 = t76;
    }
    uint8_t t77 = gm_l18;
    if (t77) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t78 = gm_l3;
        uint64_t t79 = gm_l1;
        uint8_t t80 = gm_f_is_used_outside_tbk81ks(t78, t79);
        gm_l17 = t80;
    }
    uint8_t t81 = gm_l17;
    if (t81) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t82 = gm_l4;
    gm_b16_8 t83 = GM_LD(gm_b16_8, ((((uint8_t *)t82) + 40) + 40));
    gm_l9 = t83;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t84 = gm_l10;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t86 = (t84 < t85);
            if (!t86) {
                goto gm_lb5;
            }
            {
                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t89 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t87) + (uintptr_t)t89 * 72), 72);
                        }
                        {
                            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_spe8t3e79vnal));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(6));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s1ft2nrvnhcbp));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(9));
                            gm_t6j6smj7qoctu t93;
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t91);
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t92);
                            uint8_t t94 = 0;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 0, ((uint8_t *)&t90))) t94 = 1;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 16, ((uint8_t *)&t90))) t94 = 1;
                            uint8_t t95 = (uint8_t)(t94);
                            if (t95) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 249, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t96 = gm_l10;
            uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)1ULL), &r97);
            uint64_t t99 = r97;
            gm_l10 = t99;
        }
    }
gm_lb5:;
    {
        {
            {
                void * t100 = gm_l4;
                uint8_t t101 = GM_LD(uint8_t, (((((uint8_t *)t100) + 40) + 64) + 0));
                uint8_t t102 = (uint8_t)(t101 == ((uint8_t)0ULL));
                if (!t102) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&F.l12), (((((uint8_t *)t100) + 40) + 64) + 8), 64);
            }
            {
                void * t103 = gm_l3;
                uint64_t t104 = gm_l1;
                gm_f_state_a5bnsjb((void *)&F.l13, (void *)NULL, cx, NULL, t103, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)2ULL));
                    if (!t106) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 112);
                    }
                    void * t107 = GM_LD(void *, (((uint8_t *)&F.l12) + 40));
                    {
                        {
                            uint8_t t108 = GM_LD(uint8_t, ((((uint8_t *)t107) + 8) + 0));
                            uint8_t t109 = (uint8_t)(t108 == ((uint8_t)37ULL));
                            if (!t109) {
                                goto gm_lb15;
                            }
                            gm_l21 = ((uint8_t)1);
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_l21 = ((uint8_t)0);
                            goto gm_lb14;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 255, 8);
                    }
gm_lb14:;
                    uint8_t t110 = gm_l21;
                    if (t110) {
                        {
                            {
                                uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t112 = (uint8_t)(t111 == ((uint8_t)5ULL));
                                if (!t112) {
                                    goto gm_lb18;
                                }
                                gm_l22 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l22 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 256, 12);
                        }
gm_lb17:;
                        uint8_t t113 = gm_l22;
                        if (t113) {
                            gm_b16_8 t114;
                            GM_ST(void *, (uint8_t *)&t114, (void *)(gm_sq0dqiq83b924));
                            GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t114);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                            uint8_t t116 = (uint8_t)(t115 == ((uint8_t)7ULL));
                            if (!t116) {
                                goto gm_lb21;
                            }
                            gm_l24 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            gm_l24 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 258, 8);
                    }
gm_lb20:;
                    uint8_t t117 = gm_l24;
                    if (t117) {
                        gm_l23 = ((uint8_t)1);
                    } else {
                        {
                            {
                                uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t119 = (uint8_t)(t118 == ((uint8_t)8ULL));
                                if (!t119) {
                                    goto gm_lb24;
                                }
                                gm_l25 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l25 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 258, 26);
                        }
gm_lb23:;
                        uint8_t t120 = gm_l25;
                        gm_l23 = t120;
                    }
                    uint8_t t121 = gm_l23;
                    if (t121) {
                        gm_b16_8 t122;
                        GM_ST(void *, (uint8_t *)&t122, (void *)(gm_svklio0qebpog));
                        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t122);
                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                        goto gm_fdone;
                    }
                    {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                }
gm_lb13:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
gm_lb12:;
        }
gm_lb11:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
gm_lb10:;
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
__attribute__((aligned(4))) uint8_t gm_f_path_eq_l3qbb7v(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_path_eq_l3qbb7v F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    uint32_t gm_l4; /* l1 */
    uint32_t gm_l5; /* x */
    uint32_t gm_l6; /* l2 */
    uint32_t gm_l7; /* y */
    uint64_t gm_l8; /* x */
    uint64_t gm_l9; /* y */
    void * gm_l10; /* b1 */
    uint32_t gm_l11; /* x1 */
    void * gm_l12; /* b2 */
    uint32_t gm_l13; /* x2 */
    void * gm_l14; /* x */
    void * gm_l15; /* y */
    void * gm_l16; /* b1 */
    void * gm_l17; /* x1 */
    void * gm_l18; /* b2 */
    void * gm_l19; /* x2 */
    GM_STACK_CHECK(&F, 469u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l22;
    uint8_t gm_l23;
    void * t26 = gm_l0;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)14ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 8));
            gm_l2 = t29;
            {
                {
                    void * t30 = gm_l1;
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)14ULL));
                    if (!t32) {
                        goto gm_lb4;
                    }
                    uint32_t t33 = GM_LD(uint32_t, ((((uint8_t *)t30) + 8) + 8));
                    gm_l3 = t33;
                    uint32_t t34 = gm_l2;
                    uint32_t t35 = gm_l3;
                    uint8_t t36 = ((t34 == t35));
                    F.ret = t36;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)15ULL));
            if (!t38) {
                goto gm_lb5;
            }
            uint32_t t39 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 8));
            gm_l4 = t39;
            uint32_t t40 = GM_LD(uint32_t, (((((uint8_t *)t26) + 8) + 8) + 4));
            gm_l5 = t40;
            {
                {
                    void * t41 = gm_l1;
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t41) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)15ULL));
                    if (!t43) {
                        goto gm_lb7;
                    }
                    uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)t41) + 8) + 8));
                    gm_l6 = t44;
                    uint32_t t45 = GM_LD(uint32_t, (((((uint8_t *)t41) + 8) + 8) + 4));
                    gm_l7 = t45;
                    uint32_t t46 = gm_l4;
                    uint32_t t47 = gm_l6;
                    uint8_t t48 = ((t46 == t47));
                    if (t48) {
                        uint32_t t49 = gm_l5;
                        uint32_t t50 = gm_l7;
                        uint8_t t51 = ((t49 == t50));
                        gm_l22 = t51;
                    } else {
                        gm_l22 = ((uint8_t)0);
                    }
                    uint8_t t52 = gm_l22;
                    F.ret = t52;
                    goto gm_fret;
                }
gm_lb7:;
            }
gm_lb6:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb5:;
        {
            uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)16ULL));
            if (!t54) {
                goto gm_lb8;
            }
            uint64_t t55 = GM_LD(uint64_t, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l8 = t55;
            {
                {
                    void * t56 = gm_l1;
                    uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)16ULL));
                    if (!t58) {
                        goto gm_lb10;
                    }
                    uint64_t t59 = GM_LD(uint64_t, (((((uint8_t *)t56) + 8) + 8) + 16));
                    gm_l9 = t59;
                    uint64_t t60 = gm_l8;
                    uint64_t t61 = gm_l9;
                    uint8_t t62 = ((t60 == t61));
                    F.ret = t62;
                    goto gm_fret;
                }
gm_lb10:;
            }
gm_lb9:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb8:;
        {
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)18ULL));
            if (!t64) {
                goto gm_lb11;
            }
            void * t65 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l10 = t65;
            uint32_t t66 = GM_LD(uint32_t, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l11 = t66;
            {
                {
                    void * t67 = gm_l1;
                    uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)18ULL));
                    if (!t69) {
                        goto gm_lb13;
                    }
                    void * t70 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                    gm_l12 = t70;
                    uint32_t t71 = GM_LD(uint32_t, (((((uint8_t *)t67) + 8) + 8) + 8));
                    gm_l13 = t71;
                    uint32_t t72 = gm_l11;
                    uint32_t t73 = gm_l13;
                    uint8_t t74 = ((t72 == t73));
                    if (t74) {
                        void * t75 = gm_l10;
                        void * t76 = gm_l12;
                        uint8_t t77 = gm_f_path_eq_l3qbb7v(t75, t76);
                        gm_l23 = t77;
                    } else {
                        gm_l23 = ((uint8_t)0);
                    }
                    uint8_t t78 = gm_l23;
                    F.ret = t78;
                    goto gm_fret;
                }
gm_lb13:;
            }
gm_lb12:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb11:;
        {
            uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)17ULL));
            if (!t80) {
                goto gm_lb14;
            }
            void * t81 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l14 = t81;
            {
                {
                    void * t82 = gm_l1;
                    uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)t82) + 8) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)17ULL));
                    if (!t84) {
                        goto gm_lb16;
                    }
                    void * t85 = GM_LD(void *, ((((uint8_t *)t82) + 8) + 8));
                    gm_l15 = t85;
                    void * t86 = gm_l14;
                    void * t87 = gm_l15;
                    uint8_t t88 = gm_f_path_eq_l3qbb7v(t86, t87);
                    F.ret = t88;
                    goto gm_fret;
                }
gm_lb16:;
            }
gm_lb15:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb14:;
        {
            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)19ULL));
            if (!t90) {
                goto gm_lb17;
            }
            void * t91 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l16 = t91;
            void * t92 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l17 = t92;
            {
                {
                    void * t93 = gm_l1;
                    uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t93) + 8) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)19ULL));
                    if (!t95) {
                        goto gm_lb19;
                    }
                    void * t96 = GM_LD(void *, ((((uint8_t *)t93) + 8) + 8));
                    gm_l18 = t96;
                    void * t97 = GM_LD(void *, (((((uint8_t *)t93) + 8) + 8) + 8));
                    gm_l19 = t97;
                    void * t98 = gm_l16;
                    void * t99 = gm_l18;
                    uint8_t t100 = gm_f_path_eq_l3qbb7v(t98, t99);
                    uint8_t t101 = (uint8_t)!t100;
                    if (t101) {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    {
                        {
                            void * t102 = gm_l17;
                            uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t102) + 8) + 0));
                            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)0ULL));
                            if (!t104) {
                                goto gm_lb21;
                            }
                            memmove(((uint8_t *)&F.l20), ((((uint8_t *)t102) + 8) + 8), 48);
                            {
                                {
                                    {
                                        void * t105 = gm_l19;
                                        uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 8) + 0));
                                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
                                        if (!t107) {
                                            goto gm_lb23;
                                        }
                                        memmove(((uint8_t *)&F.l21), ((((uint8_t *)t105) + 8) + 8), 48);
                                    }
                                    {
                                        uint8_t t108 = gm_f_eq_60fjn21(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l20)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l21)));
                                        F.ret = t108;
                                        goto gm_fret;
                                    }
                                }
gm_lb23:;
                            }
gm_lb22:;
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    void * t109 = gm_l17;
                    void * t110 = gm_l19;
                    uint8_t t111 = gm_f_path_eq_l3qbb7v(t109, t110);
                    F.ret = t111;
                    goto gm_fret;
                }
gm_lb19:;
            }
gm_lb18:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb17:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 418, 5);
    }
gm_lb1:;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_root_oq23mha(void * a0, uint32_t a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_root_oq23mha F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* e */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* local */
    uint32_t gm_l6; /* fr */
    void * gm_l7; /* base */
    void * gm_l8; /* base */
    gm_tao63pk3r18v5 gm_l9; /* sl */
    GM_STACK_CHECK(&F, 433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l10;
    void * t9 = gm_l2;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)14ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + 8) + 8));
            gm_l3 = t12;
            uint32_t t13 = gm_l1;
            uint32_t t14 = gm_l3;
            gm_tcc1rq4n1avb2 t15;
            GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t13);
            GM_ST(uint32_t, ((uint8_t *)&t15 + 4), t14);
            gm_t736djc66po0l t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 10, 0);
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[8] = 1;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)15ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint32_t t19 = GM_LD(uint32_t, ((((uint8_t *)t9) + 8) + 8));
            gm_l4 = t19;
            uint32_t t20 = GM_LD(uint32_t, (((((uint8_t *)t9) + 8) + 8) + 4));
            gm_l5 = t20;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            uint32_t t23 = gm_l1;
            uint32_t t24 = gm_l4;
            gm_t9805qtonbsag t25 = gm_f_frame_up_h0ddp1d(t22, t23, t24);
            gm_l10 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t26) {
                uint32_t t27 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                gm_l6 = t27;
            } else {
                gm_t736djc66po0l t28;
                memset(&t28, 0, sizeof t28);
                F.ret = t28;
                goto gm_fret;
            }
            uint32_t t29 = gm_l6;
            uint32_t t30 = gm_l5;
            gm_tcc1rq4n1avb2 t31;
            GM_ST(uint32_t, ((uint8_t *)&t31 + 0), t29);
            GM_ST(uint32_t, ((uint8_t *)&t31 + 4), t30);
            gm_t736djc66po0l t32;
            GM_ST(uint8_t, (uint8_t *)&t32 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t32 + 10, 0);
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t32), t31);
            ((uint8_t *)&t32)[8] = 1;
            F.ret = t32;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)18ULL));
            if (!t34) {
                goto gm_lb4;
            }
            void * t35 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l7 = t35;
            void * t36 = gm_l0;
            uint32_t t37 = gm_l1;
            void * t38 = gm_l7;
            gm_t736djc66po0l t39 = gm_f_root_oq23mha(t36, t37, t38);
            F.ret = t39;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)19ULL));
            if (!t41) {
                goto gm_lb5;
            }
            void * t42 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l8 = t42;
            void * t43 = gm_l0;
            void * t44 = GM_LD(void *, ((uint8_t *)t43));
            void * t45 = gm_l8;
            gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
            uint8_t t47 = gm_f_is_array_p7ehais(t44, GM_CONV(gm_csguankko4lmhd, t46));
            if (t47) {
                void * t48 = gm_l0;
                uint32_t t49 = gm_l1;
                void * t50 = gm_l8;
                gm_t736djc66po0l t51 = gm_f_root_oq23mha(t48, t49, t50);
                F.ret = t51;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)20ULL));
            if (!t53) {
                goto gm_lb6;
            }
            memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t9) + 8) + 8), 32);
            void * t54 = gm_l0;
            void * t55 = GM_LD(void *, ((uint8_t *)t54));
            void * t56 = GM_LD(void *, ((uint8_t *)&gm_l9));
            gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t56));
            uint8_t t58 = gm_f_is_array_p7ehais(t55, GM_CONV(gm_csguankko4lmhd, t57));
            if (t58) {
                void * t59 = gm_l0;
                uint32_t t60 = gm_l1;
                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                gm_t736djc66po0l t62 = gm_f_root_oq23mha(t59, t60, t61);
                F.ret = t62;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 265, 5);
    }
gm_lb1:;
    gm_t736djc66po0l t63;
    memset(&t63, 0, sizeof t63);
    F.ret = t63;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_run_checks_c17ks6r F;
    void * gm_l0; /* c */
    void * gm_l2; /* s */
    gm_closure gm_l3; /* file_ok */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint32_t gm_l11; /* f */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint32_t gm_l15; /* f */
    void * gm_l16; /* body */
    uint32_t gm_l18; /* outer */
    gm_tf5srh4mp4b3i gm_l19; /* me */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* callee */
    uint32_t gm_l23; /* g */
    uint64_t gm_l24; /* d */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    void * gm_l28; /* init */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint32_t gm_l32; /* callee */
    uint64_t gm_l33; /* d */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* f */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* i */
    uint32_t gm_l41; /* f */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    void * gm_l46; /* def */
    uint8_t gm_l47; /* own_params */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    uint64_t gm_l50; /* j */
    uint32_t gm_l52; /* lid */
    uint8_t gm_l53; /* param */
    uint64_t gm_l54; /* writes */
    uint8_t gm_l55; /* mutated */
    void * gm_l56; /* u */
    uint64_t gm_l57; /* uses */
    uint32_t gm_l58; /* n */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* i */
    void * gm_l62; /* d */
    gm_b16_8 gm_l63; /* name */
    gm_b16_8 gm_l64; /* what */
    uint8_t gm_l66; /* skip */
    gm_b16_8 gm_l67; /* <tmp> */
    uint64_t gm_l68; /* <tmp> */
    gm_b16_8 gm_l71; /* what */
    void * gm_l72; /* inner */
    gm_b16_8 gm_l74; /* <tmp> */
    uint64_t gm_l75; /* <tmp> */
    gm_tl874t2atnlh3 gm_l76; /* span */
    gm_b16_8 gm_l77; /* <tmp> */
    uint64_t gm_l78; /* <tmp> */
    gm_tl874t2atnlh3 gm_l79; /* span */
    gm_tl874t2atnlh3 gm_l80; /* arg */
    gm_b16_8 gm_l81; /* <tmp> */
    uint64_t gm_l82; /* <tmp> */
    gm_tl874t2atnlh3 gm_l83; /* span */
    gm_tl874t2atnlh3 gm_l84; /* qual */
    gm_b16_8 gm_l86; /* <tmp> */
    uint64_t gm_l87; /* <tmp> */
    gm_tl874t2atnlh3 gm_l89; /* span */
    gm_tl874t2atnlh3 gm_l90; /* span */
    gm_tl874t2atnlh3 gm_l91; /* span */
    gm_tl874t2atnlh3 gm_l92; /* span */
    gm_tl874t2atnlh3 gm_l93; /* span */
    gm_tl874t2atnlh3 gm_l94; /* span */
    uint8_t gm_l95; /* keep */
    GM_STACK_CHECK(&F, 6481u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_tp1trk42ge821 gm_l96;
    uint8_t gm_l97;
    uint8_t gm_l98;
    gm_t9805qtonbsag gm_l99;
    uint8_t gm_l100;
    uint8_t gm_l101;
    uint8_t gm_l102;
    uint8_t gm_l103;
    uint8_t gm_l104;
    uint8_t gm_l105;
    gm_tv6kfc58ckdtk gm_l106;
    uint8_t gm_l107;
    uint8_t gm_l108;
    uint8_t gm_l109;
    void * gm_l110;
    gm_t9805qtonbsag gm_l111;
    gm_th2lqbo77pvsc gm_l112;
    uint8_t gm_l113;
    uint8_t gm_l114;
    uint8_t gm_l115;
    uint8_t gm_l116;
    uint8_t gm_l117;
    uint8_t gm_l118;
    uint8_t gm_l119;
    uint8_t gm_l120;
    uint8_t gm_l121;
    uint8_t gm_l122;
    {
        void * t158 = gm_l0;
        void * t159 = GM_LD(void *, ((uint8_t *)t158));
        gm_l2 = t159;
        gm_closure t160 = ((gm_closure){(void *)gm_f_file_ok_4j31vl0, (void *)&F.h, cx});
        gm_l3 = t160;
        gm_trqfvmjtt4sij t161;
        gm_f_list_fsi5en1((void *)&t161, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t161;
        gm_l6 = ((uint64_t)0ULL);
        void * t162 = gm_l2;
        uint64_t t163 = GM_LD(uint64_t, ((((uint8_t *)t162) + 344) + 8));
        gm_l5 = t163;
        {
            for (;;) {
                uint64_t t165 = gm_l6;
                uint64_t t166 = gm_l5;
                uint8_t t167 = (t165 < t166);
                if (!t167) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t168 = (void *)((uint8_t *)&F.l4);
                            gm_tf5srh4mp4b3i t169;
                            memset(&t169, 0, sizeof t169);
                            gm_b0_1 t170 = gm_f_push_s4q134v((void *)NULL, cx, NULL, t168, t169);
                            if (gm_unw.kind) {
                                goto gm_ll164;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 109, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t171 = gm_l6;
                uint64_t r172; bool o173 = __builtin_add_overflow(t171, ((uint64_t)1ULL), &r172);
                uint64_t t174 = r172;
                gm_l6 = t174;
            }
        }
        goto gm_ls175;
gm_ll164:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls175:;
gm_lb1:;
        gm_l8 = ((uint64_t)0ULL);
        void * t176 = gm_l2;
        void * t177 = GM_LD(void *, ((uint8_t *)t176));
        uint64_t t178 = GM_LD(uint64_t, ((((uint8_t *)t177) + 240) + 8));
        gm_l7 = t178;
        {
            for (;;) {
                uint64_t t180 = gm_l8;
                uint64_t t181 = gm_l7;
                uint8_t t182 = (t180 < t181);
                if (!t182) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t183 = gm_l8;
                            gm_l9 = t183;
                            {
                                {
                                    {
                                        void * t184 = gm_l2;
                                        uint64_t t185 = gm_l9;
                                        gm_f_state_a5bnsjb((void *)&gm_l96, (void *)NULL, cx, NULL, t184, t185);
                                        if (gm_unw.kind) {
                                            goto gm_ll179;
                                        }
                                    }
                                    uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t187 = (uint8_t)(t186 == ((uint8_t)2ULL));
                                    if (!t187) {
                                        goto gm_lb12;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l96) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t188 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                            uint8_t t189 = (uint8_t)(t188 == ((uint8_t)5ULL));
                                            if (!t189) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t190 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 8));
                                            gm_l11 = t190;
                                            void * t191 = GM_LD(void *, ((uint8_t *)&F.l4));
                                            uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                            uint32_t t193 = gm_l11;
                                            if ((uintptr_t)t193 >= (uintptr_t)(t192)) gm_trap_index((uintptr_t)t193, t192, gm_srco9vbah234t6e, 113, 20);
                                            {
                                                {
                                                    uint8_t t194 = (uint8_t)(((((uint8_t *)t191) + (uintptr_t)t193 * 16))[8] != 0);
                                                    if (t194) {
                                                        goto gm_lb16;
                                                    }
                                                    gm_l97 = ((uint8_t)1);
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                                {
                                                    gm_l97 = ((uint8_t)0);
                                                    goto gm_lb15;
                                                }
gm_lb17:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 113, 20);
                                            }
gm_lb15:;
                                            uint8_t t195 = gm_l97;
                                            if (t195) {
                                                void * t196 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                uint32_t t198 = gm_l11;
                                                if ((uintptr_t)t198 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t198, t197, gm_srco9vbah234t6e, 113, 41);
                                                uint64_t t199 = gm_l9;
                                                gm_tf5srh4mp4b3i t200;
                                                GM_ST(uint8_t, (uint8_t *)&t200 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t200 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t200 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t200), t199);
                                                ((uint8_t *)&t200)[8] = 1;
                                                GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t196) + (uintptr_t)t198 * 16), t200);
                                            }
                                            goto gm_lb13;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 110, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t201 = gm_l8;
                uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                uint64_t t204 = r202;
                gm_l8 = t204;
            }
        }
        goto gm_ls205;
gm_ll179:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb6; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls205:;
gm_lb6:;
    }
    {
        gm_l13 = ((uint64_t)0ULL);
        void * t206 = gm_l2;
        uint64_t t207 = GM_LD(uint64_t, ((((uint8_t *)t206) + 384) + 8));
        gm_l12 = t207;
        {
            for (;;) {
                uint64_t t209 = gm_l13;
                uint64_t t210 = gm_l12;
                uint8_t t211 = (t209 < t210);
                if (!t211) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t212 = gm_l13;
                            gm_l14 = t212;
                            uint64_t t213 = gm_l14;
                            if (!((uint64_t)(t213) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 119, 14);
                            uint32_t t214 = (uint32_t)t213;
                            gm_l15 = t214;
                            void * t215 = gm_l2;
                            void * t216 = GM_LD(void *, (((uint8_t *)t215) + 344));
                            uint64_t t217 = GM_LD(uint64_t, ((((uint8_t *)t215) + 344) + 8));
                            uint64_t t218 = gm_l14;
                            if ((uintptr_t)t218 >= (uintptr_t)(t217)) gm_trap_index((uintptr_t)t218, t217, gm_srco9vbah234t6e, 120, 12);
                            {
                                {
                                    uint8_t t219 = (uint8_t)((((((uint8_t *)t216) + (uintptr_t)t218 * 136) + 96))[24] != 0);
                                    if (t219) {
                                        goto gm_lb24;
                                    }
                                    gm_l98 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l98 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 120, 12);
                            }
gm_lb23:;
                            uint8_t t220 = gm_l98;
                            if (t220) {
                                goto gm_lb20;
                            }
                            void * t221 = gm_l2;
                            void * t222 = GM_LD(void *, (((uint8_t *)t221) + 384));
                            uint64_t t223 = GM_LD(uint64_t, ((((uint8_t *)t221) + 384) + 8));
                            uint64_t t224 = gm_l14;
                            if ((uintptr_t)t224 >= (uintptr_t)(t223)) gm_trap_index((uintptr_t)t224, t223, gm_srco9vbah234t6e, 121, 17);
                            uint8_t t225 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t222) + (uintptr_t)t224 * 64) + 40)) != 0);
                            if (t225) {
                                void * t226 = GM_LD(void *, ((((uint8_t *)t222) + (uintptr_t)t224 * 64) + 40));
                                gm_l16 = t226;
                            } else {
                                goto gm_lb20;
                            }
                            gm_trqfvmjtt4sij t227;
                            gm_f_list_go2qg0b((void *)&t227, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll208;
                            }
                            F.l17 = t227;
                            void * t228 = gm_l0;
                            uint32_t t229 = gm_l15;
                            void * t230 = gm_l16;
                            void * t231 = (void *)((uint8_t *)&F.l17);
                            gm_b0_1 t232 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t228, t229, t230, t231);
                            if (gm_unw.kind) {
                                goto gm_ll208;
                            }
                            void * t233 = gm_l2;
                            void * t234 = (void *)(((uint8_t *)t233) + 2984);
                            uint32_t t235 = gm_l15;
                            gm_t9805qtonbsag t236 = gm_f_get_q3uemcr(t234, t235);
                            gm_l99 = t236;
                            uint8_t t237 = (uint8_t)((((uint8_t *)&gm_l99))[4] != 0);
                            if (t237) {
                                uint32_t t238 = GM_LD(uint32_t, ((uint8_t *)&gm_l99));
                                gm_l18 = t238;
                            } else {
                                uint32_t t239 = gm_l15;
                                gm_l18 = t239;
                            }
                            void * t240 = GM_LD(void *, ((uint8_t *)&F.l4));
                            uint64_t t241 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint32_t t242 = gm_l18;
                            if ((uintptr_t)t242 >= (uintptr_t)(t241)) gm_trap_index((uintptr_t)t242, t241, gm_srco9vbah234t6e, 125, 15);
                            gm_tf5srh4mp4b3i t243 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)t240) + (uintptr_t)t242 * 16));
                            gm_l19 = t243;
                            gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_l20 = t244;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t246 = gm_l21;
                                    uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t248 = (t246 < t247);
                                    if (!t248) {
                                        goto gm_lb26;
                                    }
                                    {
                                        void * t249 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t251 = gm_l21;
                                        {
                                            {
                                                uint32_t t252 = GM_LD(uint32_t, (((uint8_t *)t249) + (uintptr_t)t251 * 4));
                                                gm_l22 = t252;
                                                void * t253 = gm_l2;
                                                uint32_t t254 = gm_l22;
                                                uint32_t t255 = gm_f_generic_of_1861hm9(t253, t254);
                                                gm_l23 = t255;
                                                {
                                                    {
                                                        void * t256 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        uint32_t t258 = gm_l23;
                                                        if ((uintptr_t)t258 >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)t258, t257, gm_srco9vbah234t6e, 128, 21);
                                                        uint8_t t259 = (uint8_t)(((((uint8_t *)t256) + (uintptr_t)t258 * 16))[8] != 0);
                                                        if (!t259) {
                                                            goto gm_lb32;
                                                        }
                                                        uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)t256) + (uintptr_t)t258 * 16));
                                                        gm_l24 = t260;
                                                        gm_tf5srh4mp4b3i t261 = gm_l19;
                                                        uint64_t t262 = gm_l24;
                                                        gm_tf5srh4mp4b3i t263;
                                                        GM_ST(uint8_t, (uint8_t *)&t263 + 9, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t263 + 10, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t263 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t263), t262);
                                                        ((uint8_t *)&t263)[8] = 1;
                                                        uint8_t t264 = (!gm_eq7mri15hk78(((uint8_t *)&t261), ((uint8_t *)&t263)));
                                                        if (t264) {
                                                            void * t265 = gm_l0;
                                                            void * t266 = GM_LD(void *, (((uint8_t *)t265) + 72));
                                                            uint64_t t267 = GM_LD(uint64_t, ((((uint8_t *)t265) + 72) + 8));
                                                            uint64_t t268 = gm_l24;
                                                            if ((uintptr_t)t268 >= (uintptr_t)(t267)) gm_trap_index((uintptr_t)t268, t267, gm_srco9vbah234t6e, 129, 34);
                                                            GM_ST(uint8_t, (((uint8_t *)t266) + (uintptr_t)t268 * 1), ((uint8_t)1));
                                                        }
                                                        goto gm_lb31;
                                                    }
gm_lb32:;
                                                }
gm_lb31:;
                                                goto gm_lb29;
                                            }
gm_lb30:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 126, 9);
                                        }
gm_lb29:;
                                    }
gm_lb28:;
                                    uint64_t t269 = gm_l21;
                                    uint64_t r270; bool o271 = __builtin_add_overflow(t269, ((uint64_t)1ULL), &r270);
                                    uint64_t t272 = r270;
                                    gm_l21 = t272;
                                }
                            }
gm_lb26:;
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 118, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t273 = gm_l13;
                uint64_t r274; bool o275 = __builtin_add_overflow(t273, ((uint64_t)1ULL), &r274);
                uint64_t t276 = r274;
                gm_l13 = t276;
            }
        }
        goto gm_ls277;
gm_ll208:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb18; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls277:;
gm_lb18:;
    }
    {
        gm_l26 = ((uint64_t)0ULL);
        void * t278 = gm_l2;
        uint64_t t279 = GM_LD(uint64_t, ((((uint8_t *)t278) + 2096) + 8));
        gm_l25 = t279;
        {
            for (;;) {
                uint64_t t281 = gm_l26;
                uint64_t t282 = gm_l25;
                uint8_t t283 = (t281 < t282);
                if (!t283) {
                    goto gm_lb33;
                }
                {
                    {
                        {
                            uint64_t t284 = gm_l26;
                            gm_l27 = t284;
                            void * t285 = gm_l2;
                            void * t286 = GM_LD(void *, (((uint8_t *)t285) + 2096));
                            uint64_t t287 = GM_LD(uint64_t, ((((uint8_t *)t285) + 2096) + 8));
                            uint64_t t288 = gm_l27;
                            if ((uintptr_t)t288 >= (uintptr_t)(t287)) gm_trap_index((uintptr_t)t288, t287, gm_srco9vbah234t6e, 134, 17);
                            uint8_t t289 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t286) + (uintptr_t)t288 * 88) + 64)) != 0);
                            if (t289) {
                                void * t290 = GM_LD(void *, ((((uint8_t *)t286) + (uintptr_t)t288 * 88) + 64));
                                gm_l28 = t290;
                            } else {
                                goto gm_lb35;
                            }
                            gm_trqfvmjtt4sij t291;
                            gm_f_list_go2qg0b((void *)&t291, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll280;
                            }
                            F.l29 = t291;
                            void * t292 = gm_l0;
                            uint32_t t293 = GM_LD(uint32_t, ((uint8_t *)gm_c9b4lh7gft4));
                            void * t294 = gm_l28;
                            void * t295 = (void *)((uint8_t *)&F.l29);
                            gm_b0_1 t296 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t292, t293, t294, t295);
                            if (gm_unw.kind) {
                                goto gm_ll280;
                            }
                            gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                            gm_l30 = t297;
                            gm_l31 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t299 = gm_l31;
                                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint8_t t301 = (t299 < t300);
                                    if (!t301) {
                                        goto gm_lb38;
                                    }
                                    {
                                        void * t302 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                        uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                        uint64_t t304 = gm_l31;
                                        {
                                            {
                                                uint32_t t305 = GM_LD(uint32_t, (((uint8_t *)t302) + (uintptr_t)t304 * 4));
                                                gm_l32 = t305;
                                                {
                                                    {
                                                        void * t306 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        void * t308 = gm_l2;
                                                        uint32_t t309 = gm_l32;
                                                        uint32_t t310 = gm_f_generic_of_1861hm9(t308, t309);
                                                        if ((uintptr_t)t310 >= (uintptr_t)(t307)) gm_trap_index((uintptr_t)t310, t307, gm_srco9vbah234t6e, 138, 21);
                                                        uint8_t t311 = (uint8_t)(((((uint8_t *)t306) + (uintptr_t)t310 * 16))[8] != 0);
                                                        if (!t311) {
                                                            goto gm_lb44;
                                                        }
                                                        uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)t306) + (uintptr_t)t310 * 16));
                                                        gm_l33 = t312;
                                                        void * t313 = gm_l0;
                                                        void * t314 = GM_LD(void *, (((uint8_t *)t313) + 72));
                                                        uint64_t t315 = GM_LD(uint64_t, ((((uint8_t *)t313) + 72) + 8));
                                                        uint64_t t316 = gm_l33;
                                                        if ((uintptr_t)t316 >= (uintptr_t)(t315)) gm_trap_index((uintptr_t)t316, t315, gm_srco9vbah234t6e, 138, 59);
                                                        GM_ST(uint8_t, (((uint8_t *)t314) + (uintptr_t)t316 * 1), ((uint8_t)1));
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                }
gm_lb43:;
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 137, 9);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t317 = gm_l31;
                                    uint64_t r318; bool o319 = __builtin_add_overflow(t317, ((uint64_t)1ULL), &r318);
                                    uint64_t t320 = r318;
                                    gm_l31 = t320;
                                }
                            }
gm_lb38:;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 133, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t321 = gm_l26;
                uint64_t r322; bool o323 = __builtin_add_overflow(t321, ((uint64_t)1ULL), &r322);
                uint64_t t324 = r322;
                gm_l26 = t324;
            }
        }
        goto gm_ls325;
gm_ll280:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb33; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls325:;
gm_lb33:;
    }
    {
        void * t326 = gm_l2;
        gm_b16_8 t327 = GM_LD(gm_b16_8, (((uint8_t *)t326) + 920));
        gm_l34 = t327;
        gm_l35 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t329 = gm_l35;
                uint64_t t330 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                uint8_t t331 = (t329 < t330);
                if (!t331) {
                    goto gm_lb45;
                }
                {
                    void * t332 = GM_LD(void *, ((uint8_t *)&gm_l34));
                    uint64_t t333 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t334 = gm_l35;
                    {
                        {
                            uint32_t t335 = GM_LD(uint32_t, (((uint8_t *)t332) + (uintptr_t)t334 * 4));
                            gm_l36 = t335;
                            void * t336 = gm_l0;
                            void * t337 = GM_LD(void *, (((uint8_t *)t336) + 112));
                            uint64_t t338 = GM_LD(uint64_t, ((((uint8_t *)t336) + 112) + 8));
                            uint32_t t339 = gm_l36;
                            if ((uintptr_t)t339 >= (uintptr_t)(t338)) gm_trap_index((uintptr_t)t339, t338, gm_srco9vbah234t6e, 141, 29);
                            GM_ST(uint8_t, (((uint8_t *)t337) + (uintptr_t)t339 * 1), ((uint8_t)1));
                            goto gm_lb48;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 141, 5);
                    }
gm_lb48:;
                }
gm_lb47:;
                uint64_t t340 = gm_l35;
                uint64_t r341; bool o342 = __builtin_add_overflow(t340, ((uint64_t)1ULL), &r341);
                uint64_t t343 = r341;
                gm_l35 = t343;
            }
        }
gm_lb45:;
        void * t344 = gm_l2;
        gm_f_growth_summaries_dguakce((void *)&F.l37, (void *)NULL, cx, NULL, t344);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l39 = ((uint64_t)0ULL);
        void * t345 = gm_l2;
        uint64_t t346 = GM_LD(uint64_t, ((((uint8_t *)t345) + 384) + 8));
        gm_l38 = t346;
        {
            for (;;) {
                {
                    uint64_t t348 = gm_l39;
                    uint64_t t349 = gm_l38;
                    uint8_t t350 = (t348 < t349);
                    if (!t350) {
                        goto gm_lb50;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t351 = gm_l39;
                                        gm_l40 = t351;
                                        uint64_t t352 = gm_l40;
                                        if (!((uint64_t)(t352) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 145, 14);
                                        uint32_t t353 = (uint32_t)t352;
                                        gm_l41 = t353;
                                        void * t354 = gm_l2;
                                        void * t355 = GM_LD(void *, (((uint8_t *)t354) + 344));
                                        uint64_t t356 = GM_LD(uint64_t, ((((uint8_t *)t354) + 344) + 8));
                                        uint64_t t357 = gm_l40;
                                        if ((uintptr_t)t357 >= (uintptr_t)(t356)) gm_trap_index((uintptr_t)t357, t356, gm_srco9vbah234t6e, 146, 12);
                                        {
                                            {
                                                uint8_t t358 = (uint8_t)((((((uint8_t *)t355) + (uintptr_t)t357 * 136) + 96))[24] != 0);
                                                if (t358) {
                                                    goto gm_lb56;
                                                }
                                                gm_l102 = ((uint8_t)0);
                                                goto gm_lb55;
                                            }
gm_lb56:;
                                            {
                                                gm_l102 = ((uint8_t)1);
                                                goto gm_lb55;
                                            }
gm_lb57:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 146, 12);
                                        }
gm_lb55:;
                                        uint8_t t359 = gm_l102;
                                        if (t359) {
                                            gm_l101 = ((uint8_t)1);
                                        } else {
                                            void * t360 = gm_l2;
                                            void * t361 = GM_LD(void *, (((uint8_t *)t360) + 384));
                                            uint64_t t362 = GM_LD(uint64_t, ((((uint8_t *)t360) + 384) + 8));
                                            uint64_t t363 = gm_l40;
                                            if ((uintptr_t)t363 >= (uintptr_t)(t362)) gm_trap_index((uintptr_t)t363, t362, gm_srco9vbah234t6e, 146, 45);
                                            {
                                                {
                                                    uint8_t t364 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t361) + (uintptr_t)t363 * 64) + 40)) != 0);
                                                    if (t364) {
                                                        goto gm_lb59;
                                                    }
                                                    gm_l103 = ((uint8_t)1);
                                                    goto gm_lb58;
                                                }
gm_lb59:;
                                                {
                                                    gm_l103 = ((uint8_t)0);
                                                    goto gm_lb58;
                                                }
gm_lb60:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 146, 45);
                                            }
gm_lb58:;
                                            uint8_t t365 = gm_l103;
                                            gm_l101 = t365;
                                        }
                                        uint8_t t366 = gm_l101;
                                        if (t366) {
                                            gm_l100 = ((uint8_t)1);
                                        } else {
                                            gm_closure t367 = gm_l3;
                                            void * t368 = gm_l2;
                                            void * t369 = GM_LD(void *, (((uint8_t *)t368) + 344));
                                            uint64_t t370 = GM_LD(uint64_t, ((((uint8_t *)t368) + 344) + 8));
                                            uint64_t t371 = gm_l40;
                                            if ((uintptr_t)t371 >= (uintptr_t)(t370)) gm_trap_index((uintptr_t)t371, t370, gm_srco9vbah234t6e, 146, 83);
                                            gm_tl874t2atnlh3 t372 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t369) + (uintptr_t)t371 * 136) + 16));
                                            gm_closure t373 = t367;
                                            gm_node *ccx374 = t373.cx;
                                            void * t375 = t373.code;
                                            uint8_t t376;
                                            if (GM_PTR_TAGGED(t375)) {
                                                t376 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t375))(GM_CONV(gm_cseahvg8v7p0vs, t372));
                                            } else {
                                                t376 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t375)(t373.env, ccx374, NULL, t372);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll347;
                                            }
                                            uint8_t t377 = (uint8_t)!t376;
                                            gm_l100 = t377;
                                        }
                                        uint8_t t378 = gm_l100;
                                        if (t378) {
                                            goto gm_lb52;
                                        }
                                        void * t379 = gm_l2;
                                        uint64_t t380 = gm_l40;
                                        gm_f_possible_dangling_addres_d403vr0((void *)&F.l42, (void *)NULL, cx, NULL, t379, t380);
                                        if (gm_unw.kind) {
                                            goto gm_ll347;
                                        }
                                        gm_b16_8 t381 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                                        gm_l43 = t381;
                                        gm_l44 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t383 = gm_l44;
                                                uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                uint8_t t385 = (t383 < t384);
                                                if (!t385) {
                                                    goto gm_lb61;
                                                }
                                                {
                                                    void * t386 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                                    uint64_t t387 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                    uint64_t t388 = gm_l44;
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l45), (((uint8_t *)t386) + (uintptr_t)t388 * 72), 72);
                                                            uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)&F.l45) + 64));
                                                            uint8_t t390 = (uint8_t)!t389;
                                                            if (t390) {
                                                                void * t391 = gm_l0;
                                                                void * t392 = (void *)(((uint8_t *)t391) + 208);
                                                                gm_tl874t2atnlh3 t393 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l45));
                                                                gm_b16_8 t394 = GM_LD(gm_b16_8, (((uint8_t *)&F.l45) + 16));
                                                                gm_tl874t2atnlh3 t395 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l45) + 32));
                                                                gm_b16_8 t396 = GM_LD(gm_b16_8, (((uint8_t *)&F.l45) + 48));
                                                                gm_tllos8achgacq t397;
                                                                GM_ST(uint32_t, (uint8_t *)&t397 + 12, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t397 + 44, 0);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t397 + 0), t393);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t397 + 16), t394);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t397 + 32), t395);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t397 + 48), t396);
                                                                gm_tgitt824hikn0 t398;
                                                                GM_ST(uint8_t, (uint8_t *)&t398 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t398 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t398 + 4, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t398 + 0), ((uint8_t)7ULL));
                                                                GM_ST(gm_tllos8achgacq, ((uint8_t *)&t398 + 8), t397);
                                                                gm_b0_1 t399 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t392, &t398);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll382;
                                                                }
                                                            }
                                                            goto gm_lb64;
                                                        }
gm_lb65:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 148, 9);
                                                    }
gm_lb64:;
                                                }
gm_lb63:;
                                                uint64_t t400 = gm_l44;
                                                uint64_t r401; bool o402 = __builtin_add_overflow(t400, ((uint64_t)1ULL), &r401);
                                                uint64_t t403 = r401;
                                                gm_l44 = t403;
                                            }
                                        }
                                        goto gm_ls404;
gm_ll382:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb61; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb63; }
                                        }
                                        goto gm_ll347;
gm_ls404:;
gm_lb61:;
                                    }
                                    {
                                        void * t405 = gm_l2;
                                        uint64_t t406 = gm_l40;
                                        void * t407 = gm_l0;
                                        void * t408 = (void *)(((uint8_t *)t407) + 208);
                                        gm_b0_1 t409 = gm_f_mutated_copies_vc6lpss((void *)NULL, cx, NULL, t405, t406, t408);
                                        if (gm_unw.kind) {
                                            goto gm_ll347;
                                        }
                                        void * t410 = gm_l2;
                                        uint64_t t411 = gm_l40;
                                        gm_b16_8 t412 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                                        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&t412));
                                        void * t414 = gm_l0;
                                        void * t415 = (void *)(((uint8_t *)t414) + 208);
                                        gm_b0_1 t416 = gm_f_stale_element_pointers_jjgn0ll((void *)NULL, cx, NULL, t410, t411, t413, t415);
                                        if (gm_unw.kind) {
                                            goto gm_ll347;
                                        }
                                        void * t417 = gm_l2;
                                        void * t418 = GM_LD(void *, (((uint8_t *)t417) + 384));
                                        uint64_t t419 = GM_LD(uint64_t, ((((uint8_t *)t417) + 384) + 8));
                                        uint64_t t420 = gm_l40;
                                        if ((uintptr_t)t420 >= (uintptr_t)(t419)) gm_trap_index((uintptr_t)t420, t419, gm_srco9vbah234t6e, 153, 17);
                                        void * t421 = (void *)(((uint8_t *)t418) + (uintptr_t)t420 * 64);
                                        gm_l46 = t421;
                                        void * t422 = gm_l46;
                                        gm_t9qkh0rsooc8d t423 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t422));
                                        uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)&t423) + 0));
                                        uint8_t t425 = (uint8_t)((t424 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t426;
                                        GM_ST(uint8_t, ((uint8_t *)&t426 + 0), ((uint8_t)0ULL));
                                        if (t425) {
                                            void * t427 = gm_l0;
                                            void * t428 = GM_LD(void *, (((uint8_t *)t427) + 112));
                                            uint64_t t429 = GM_LD(uint64_t, ((((uint8_t *)t427) + 112) + 8));
                                            uint64_t t430 = gm_l40;
                                            if ((uintptr_t)t430 >= (uintptr_t)(t429)) gm_trap_index((uintptr_t)t430, t429, gm_srco9vbah234t6e, 154, 50);
                                            uint8_t t431 = GM_LD(uint8_t, (((uint8_t *)t428) + (uintptr_t)t430 * 1));
                                            uint8_t t432 = (uint8_t)!t431;
                                            gm_l105 = t432;
                                        } else {
                                            gm_l105 = ((uint8_t)0);
                                        }
                                        uint8_t t433 = gm_l105;
                                        if (t433) {
                                            void * t434 = gm_l2;
                                            void * t435 = GM_LD(void *, (((uint8_t *)t434) + 344));
                                            uint64_t t436 = GM_LD(uint64_t, ((((uint8_t *)t434) + 344) + 8));
                                            uint64_t t437 = gm_l40;
                                            if ((uintptr_t)t437 >= (uintptr_t)(t436)) gm_trap_index((uintptr_t)t437, t436, gm_srco9vbah234t6e, 154, 68);
                                            gm_b16_8 t438 = GM_LD(gm_b16_8, (((uint8_t *)t435) + (uintptr_t)t437 * 136));
                                            gm_b16_8 t439;
                                            GM_ST(void *, (uint8_t *)&t439, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t439 + 8, (uintptr_t)(4));
                                            uint8_t t440 = (!gm_eq0iqiubfm7e(((uint8_t *)&t438), ((uint8_t *)&t439)));
                                            gm_l104 = t440;
                                        } else {
                                            gm_l104 = ((uint8_t)0);
                                        }
                                        uint8_t t441 = gm_l104;
                                        gm_l47 = t441;
                                        void * t442 = gm_l46;
                                        gm_b16_8 t443 = GM_LD(gm_b16_8, (((uint8_t *)t442) + 24));
                                        gm_b16_8 t444 = GM_LD(gm_b16_8, ((uint8_t *)&t443));
                                        gm_l48 = t444;
                                        gm_l49 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t446 = gm_l49;
                                                uint64_t t447 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                uint8_t t448 = (t446 < t447);
                                                if (!t448) {
                                                    goto gm_lb66;
                                                }
                                                {
                                                    {
                                                        uint64_t t449 = gm_l49;
                                                        void * t450 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                                        uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                        uint64_t t452 = gm_l49;
                                                        gm_tmb01slovb6mb t453 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t450) + (uintptr_t)t452 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l106 + 0), t449);
                                                        GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l106 + 8), t453);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t454 = GM_LD(uint64_t, ((uint8_t *)&gm_l106));
                                                            gm_l50 = t454;
                                                            memmove(((uint8_t *)&F.l51), (((uint8_t *)&gm_l106) + 8), 40);
                                                            uint64_t t455 = gm_l50;
                                                            if (!((uint64_t)(t455) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 156, 20);
                                                            uint32_t t456 = (uint32_t)t455;
                                                            gm_l52 = t456;
                                                            gm_tl874t2atnlh3 t457 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l51) + 24));
                                                            gm_tl874t2atnlh3 t458 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                            uint8_t t459 = (gm_eqff85ac10o3(((uint8_t *)&t457), ((uint8_t *)&t458)));
                                                            if (t459) {
                                                                gm_l109 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t460 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                                                gm_b16_8 t461;
                                                                GM_ST(void *, (uint8_t *)&t461, (void *)(gm_s1f440st4mnkp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t461 + 8, (uintptr_t)(1));
                                                                uint8_t t462 = gm_f_starts_with_6vvt01e(t460, t461);
                                                                gm_l109 = t462;
                                                            }
                                                            uint8_t t463 = gm_l109;
                                                            if (t463) {
                                                                gm_l108 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                                                gm_b16_8 t465;
                                                                GM_ST(void *, (uint8_t *)&t465, (void *)(gm_sfdbfrv46lihd));
                                                                GM_ST(uintptr_t, (uint8_t *)&t465 + 8, (uintptr_t)(1));
                                                                uint8_t t466 = gm_f_starts_with_6vvt01e(t464, t465);
                                                                gm_l108 = t466;
                                                            }
                                                            uint8_t t467 = gm_l108;
                                                            if (t467) {
                                                                gm_l107 = ((uint8_t)1);
                                                            } else {
                                                                gm_closure t468 = gm_l3;
                                                                gm_tl874t2atnlh3 t469 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l51) + 24));
                                                                gm_closure t470 = t468;
                                                                gm_node *ccx471 = t470.cx;
                                                                void * t472 = t470.code;
                                                                uint8_t t473;
                                                                if (GM_PTR_TAGGED(t472)) {
                                                                    t473 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t472))(GM_CONV(gm_cseahvg8v7p0vs, t469));
                                                                } else {
                                                                    t473 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t472)(t470.env, ccx471, NULL, t469);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll445;
                                                                }
                                                                uint8_t t474 = (uint8_t)!t473;
                                                                gm_l107 = t474;
                                                            }
                                                            uint8_t t475 = gm_l107;
                                                            if (t475) {
                                                                goto gm_lb68;
                                                            }
                                                            uint32_t t476 = gm_l52;
                                                            void * t477 = gm_l46;
                                                            gm_b16_8 t478 = GM_LD(gm_b16_8, (((uint8_t *)t477) + 8));
                                                            uint8_t t479 = 0;
                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t478) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t478))) + i * 4, ((uint8_t *)&t476))) { t479 = 1; break; }
                                                            uint8_t t480 = (uint8_t)(t479);
                                                            gm_l53 = t480;
                                                            {
                                                                {
                                                                    uint8_t t481 = gm_l53;
                                                                    if (!t481) {
                                                                        goto gm_lb72;
                                                                    }
                                                                    uint8_t t482 = gm_l47;
                                                                    uint8_t t483 = (uint8_t)!t482;
                                                                    if (!t483) {
                                                                        goto gm_lb72;
                                                                    }
                                                                    goto gm_lb68;
                                                                }
gm_lb72:;
                                                            }
gm_lb71:;
                                                            {
                                                                {
                                                                    uint8_t t484 = gm_l53;
                                                                    uint8_t t485 = (uint8_t)!t484;
                                                                    if (!t485) {
                                                                        goto gm_lb74;
                                                                    }
                                                                    void * t486 = gm_l0;
                                                                    void * t487 = (void *)(((uint8_t *)t486) + 152);
                                                                    uint32_t t488 = gm_l41;
                                                                    uint32_t t489 = gm_l52;
                                                                    gm_tcc1rq4n1avb2 t490;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t490 + 0), t488);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t490 + 4), t489);
                                                                    uint8_t t491 = gm_f_contains_14ai471(t487, t490);
                                                                    uint8_t t492 = (uint8_t)!t491;
                                                                    if (!t492) {
                                                                        goto gm_lb74;
                                                                    }
                                                                    goto gm_lb68;
                                                                }
gm_lb74:;
                                                            }
gm_lb73:;
                                                            gm_l54 = ((uint64_t)0ULL);
                                                            gm_l55 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    void * t493 = gm_l0;
                                                                    void * t494 = (void *)(((uint8_t *)t493) + 16);
                                                                    uint32_t t495 = gm_l41;
                                                                    uint32_t t496 = gm_l52;
                                                                    gm_tcc1rq4n1avb2 t497;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t497 + 0), t495);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t497 + 4), t496);
                                                                    void * t498 = gm_f_get_ptr_1a4voen(t494, t497);
                                                                    gm_l110 = t498;
                                                                    uint8_t t499 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l110)) != 0);
                                                                    if (!t499) {
                                                                        goto gm_lb76;
                                                                    }
                                                                    void * t500 = GM_LD(void *, ((uint8_t *)&gm_l110));
                                                                    gm_l56 = t500;
                                                                    void * t501 = gm_l56;
                                                                    uint64_t t502 = GM_LD(uint64_t, (((uint8_t *)t501) + 8));
                                                                    gm_l54 = t502;
                                                                    void * t503 = gm_l56;
                                                                    uint8_t t504 = GM_LD(uint8_t, (((uint8_t *)t503) + 40));
                                                                    gm_l55 = t504;
                                                                    goto gm_lb75;
                                                                }
gm_lb76:;
                                                            }
gm_lb75:;
                                                            gm_l57 = ((uint64_t)0ULL);
                                                            {
                                                                {
                                                                    void * t505 = gm_l2;
                                                                    void * t506 = (void *)(((uint8_t *)t505) + 2928);
                                                                    gm_tl874t2atnlh3 t507 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l51) + 24));
                                                                    gm_t9805qtonbsag t508 = gm_f_get_rlnefnq(t506, GM_CONV(gm_cseahvg8v7p0vs, t507));
                                                                    gm_l111 = t508;
                                                                    uint8_t t509 = (uint8_t)((((uint8_t *)&gm_l111))[4] != 0);
                                                                    if (!t509) {
                                                                        goto gm_lb78;
                                                                    }
                                                                    uint32_t t510 = GM_LD(uint32_t, ((uint8_t *)&gm_l111));
                                                                    gm_l58 = t510;
                                                                    uint32_t t511 = gm_l58;
                                                                    uint64_t t512 = (uint64_t)t511;
                                                                    gm_l57 = t512;
                                                                    goto gm_lb77;
                                                                }
gm_lb78:;
                                                            }
gm_lb77:;
                                                            uint64_t t513 = gm_l57;
                                                            uint64_t t514 = gm_l54;
                                                            uint8_t t515 = ((t513 == t514));
                                                            if (t515) {
                                                                void * t516 = gm_l0;
                                                                void * t517 = (void *)(((uint8_t *)t516) + 208);
                                                                gm_b16_8 t518 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                                                gm_tl874t2atnlh3 t519 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l51) + 24));
                                                                uint8_t t520 = gm_l53;
                                                                uint64_t t521 = gm_l54;
                                                                uint8_t t522 = (t521 > ((uint64_t)0ULL));
                                                                gm_tppdoi1slt2pr t523;
                                                                GM_ST(uint16_t, (uint8_t *)&t523 + 30, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t523 + 0), t518);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t523 + 16), t519);
                                                                GM_ST(uint8_t, ((uint8_t *)&t523 + 28), t520);
                                                                GM_ST(uint8_t, ((uint8_t *)&t523 + 29), t522);
                                                                gm_tgitt824hikn0 t524;
                                                                memset(&t524, 0, sizeof t524);
                                                                GM_ST(uint8_t, ((uint8_t *)&t524 + 0), ((uint8_t)0ULL));
                                                                GM_ST(gm_tppdoi1slt2pr, ((uint8_t *)&t524 + 8), t523);
                                                                gm_b0_1 t525 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t517, &t524);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll445;
                                                                }
                                                            } else {
                                                                {
                                                                    {
                                                                        uint8_t t526 = GM_LD(uint8_t, (((uint8_t *)&F.l51) + 20));
                                                                        if (!t526) {
                                                                            goto gm_lb80;
                                                                        }
                                                                        uint8_t t527 = gm_l53;
                                                                        uint8_t t528 = (uint8_t)!t527;
                                                                        if (!t528) {
                                                                            goto gm_lb80;
                                                                        }
                                                                        uint8_t t529 = gm_l55;
                                                                        uint8_t t530 = (uint8_t)!t529;
                                                                        if (!t530) {
                                                                            goto gm_lb80;
                                                                        }
                                                                        uint64_t t531 = gm_l54;
                                                                        uint8_t t532 = ((t531 == ((uint64_t)0ULL)));
                                                                        if (!t532) {
                                                                            goto gm_lb80;
                                                                        }
                                                                        {
                                                                            void * t533 = gm_l0;
                                                                            void * t534 = (void *)(((uint8_t *)t533) + 208);
                                                                            gm_b16_8 t535 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                                                            gm_tl874t2atnlh3 t536 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l51) + 24));
                                                                            gm_t08olq97rscn3 t537;
                                                                            GM_ST(uint32_t, (uint8_t *)&t537 + 28, 0);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t537 + 0), t535);
                                                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t537 + 16), t536);
                                                                            gm_tgitt824hikn0 t538;
                                                                            memset(&t538, 0, sizeof t538);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t538 + 0), ((uint8_t)1ULL));
                                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t538 + 8), t537);
                                                                            gm_b0_1 t539 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t534, &t538);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll445;
                                                                            }
                                                                        }
                                                                        goto gm_lb79;
                                                                    }
gm_lb80:;
                                                                }
gm_lb79:;
                                                            }
                                                            goto gm_lb69;
                                                        }
gm_lb70:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 155, 9);
                                                    }
gm_lb69:;
                                                }
gm_lb68:;
                                                uint64_t t540 = gm_l49;
                                                uint64_t r541; bool o542 = __builtin_add_overflow(t540, ((uint64_t)1ULL), &r541);
                                                uint64_t t543 = r541;
                                                gm_l49 = t543;
                                            }
                                        }
                                        goto gm_ls544;
gm_ll445:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb66; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb68; }
                                        }
                                        goto gm_ll347;
gm_ls544:;
gm_lb66:;
                                    }
                                    {
                                        goto gm_lb53;
                                    }
                                }
gm_lb54:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 144, 5);
                            }
                        }
gm_lb53:;
                    }
gm_lb52:;
                }
                {
                    uint64_t t545 = gm_l39;
                    uint64_t r546; bool o547 = __builtin_add_overflow(t545, ((uint64_t)1ULL), &r546);
                    uint64_t t548 = r546;
                    gm_l39 = t548;
                }
            }
        }
        goto gm_ls549;
gm_ll347:;
        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb50; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb52; }
        }
        goto gm_lad;
gm_ls549:;
gm_lb50:;
    }
    {
        gm_l60 = ((uint64_t)0ULL);
        void * t550 = gm_l2;
        void * t551 = GM_LD(void *, ((uint8_t *)t550));
        uint64_t t552 = GM_LD(uint64_t, ((((uint8_t *)t551) + 240) + 8));
        gm_l59 = t552;
        {
            for (;;) {
                {
                    uint64_t t554 = gm_l60;
                    uint64_t t555 = gm_l59;
                    uint8_t t556 = (t554 < t555);
                    if (!t556) {
                        goto gm_lb81;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t557 = gm_l60;
                                        gm_l61 = t557;
                                        void * t558 = gm_l2;
                                        void * t559 = GM_LD(void *, ((uint8_t *)t558));
                                        void * t560 = GM_LD(void *, (((uint8_t *)t559) + 240));
                                        uint64_t t561 = GM_LD(uint64_t, ((((uint8_t *)t559) + 240) + 8));
                                        uint64_t t562 = gm_l61;
                                        if ((uintptr_t)t562 >= (uintptr_t)(t561)) gm_trap_index((uintptr_t)t562, t561, gm_srco9vbah234t6e, 178, 15);
                                        void * t563 = (void *)(((uint8_t *)t560) + (uintptr_t)t562 * 216);
                                        gm_l62 = t563;
                                        void * t564 = gm_l62;
                                        gm_b16_8 t565 = GM_LD(gm_b16_8, ((uint8_t *)t564));
                                        gm_l63 = t565;
                                        {
                                            {
                                                {
                                                    void * t566 = gm_l0;
                                                    uint64_t t567 = gm_l61;
                                                    gm_b16_8 t568 = F.l1;
                                                    gm_f_needless_pub_jqsnq13((void *)&gm_l112, (void *)NULL, cx, NULL, t566, t567, t568);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll553;
                                                    }
                                                }
                                                uint8_t t569 = (uint8_t)((((uint8_t *)&gm_l112))[16] != 0);
                                                if (!t569) {
                                                    goto gm_lb87;
                                                }
                                                gm_b16_8 t570 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l112));
                                                gm_l64 = t570;
                                                {
                                                    void * t571 = gm_l0;
                                                    void * t572 = (void *)(((uint8_t *)t571) + 208);
                                                    void * t573 = gm_l62;
                                                    gm_b16_8 t574 = GM_LD(gm_b16_8, ((uint8_t *)t573));
                                                    void * t575 = gm_l62;
                                                    gm_tl874t2atnlh3 t576 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t575) + 16));
                                                    void * t577 = gm_l62;
                                                    gm_t9qkh0rsooc8d t578 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t577) + 40) + 56));
                                                    gm_b16_8 t579 = gm_l64;
                                                    gm_t26d2uc07m5o2 t580;
                                                    GM_ST(uint8_t, (uint8_t *)&t580 + 29, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t580 + 30, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t580 + 0), t574);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t580 + 16), t576);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t580 + 28), t578);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t580 + 32), t579);
                                                    gm_tgitt824hikn0 t581;
                                                    GM_ST(uint8_t, (uint8_t *)&t581 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t581 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t581 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t581 + 56, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t581 + 64, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t581 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_t26d2uc07m5o2, ((uint8_t *)&t581 + 8), t580);
                                                    gm_b0_1 t582 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t572, &t581);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll553;
                                                    }
                                                }
                                                goto gm_lb86;
                                            }
gm_lb87:;
                                        }
gm_lb86:;
                                        void * t583 = gm_l62;
                                        gm_t9qkh0rsooc8d t584 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t583) + 40) + 56));
                                        uint8_t t585 = GM_LD(uint8_t, (((uint8_t *)&t584) + 0));
                                        uint8_t t586 = (uint8_t)((t585 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t587;
                                        GM_ST(uint8_t, ((uint8_t *)&t587 + 0), ((uint8_t)2ULL));
                                        if (t586) {
                                            gm_l118 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t588 = gm_l63;
                                            gm_b16_8 t589;
                                            GM_ST(void *, (uint8_t *)&t589, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t589 + 8, (uintptr_t)(4));
                                            uint8_t t590 = (gm_eq0iqiubfm7e(((uint8_t *)&t588), ((uint8_t *)&t589)));
                                            gm_l118 = t590;
                                        }
                                        uint8_t t591 = gm_l118;
                                        if (t591) {
                                            gm_l117 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t592 = gm_l63;
                                            gm_b16_8 t593;
                                            GM_ST(void *, (uint8_t *)&t593, (void *)(gm_sfdbfrv46lihd));
                                            GM_ST(uintptr_t, (uint8_t *)&t593 + 8, (uintptr_t)(1));
                                            uint8_t t594 = gm_f_starts_with_6vvt01e(t592, t593);
                                            gm_l117 = t594;
                                        }
                                        uint8_t t595 = gm_l117;
                                        if (t595) {
                                            gm_l116 = ((uint8_t)1);
                                        } else {
                                            void * t596 = gm_l2;
                                            void * t597 = GM_LD(void *, ((uint8_t *)t596));
                                            void * t598 = GM_LD(void *, (((uint8_t *)t597) + 200));
                                            uint64_t t599 = GM_LD(uint64_t, ((((uint8_t *)t597) + 200) + 8));
                                            void * t600 = gm_l62;
                                            uint64_t t601 = GM_LD(uint64_t, (((uint8_t *)t600) + 32));
                                            if ((uintptr_t)t601 >= (uintptr_t)(t599)) gm_trap_index((uintptr_t)t601, t599, gm_srco9vbah234t6e, 183, 80);
                                            uint8_t t602 = GM_LD(uint8_t, ((((uint8_t *)t598) + (uintptr_t)t601 * 184) + 112));
                                            gm_l116 = t602;
                                        }
                                    }
                                    {
                                        uint8_t t603 = gm_l116;
                                        if (t603) {
                                            gm_l115 = ((uint8_t)1);
                                        } else {
                                            gm_closure t604 = gm_l3;
                                            void * t605 = gm_l62;
                                            gm_tl874t2atnlh3 t606 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t605) + 16));
                                            gm_closure t607 = t604;
                                            gm_node *ccx608 = t607.cx;
                                            void * t609 = t607.code;
                                            uint8_t t610;
                                            if (GM_PTR_TAGGED(t609)) {
                                                t610 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t609))(GM_CONV(gm_cseahvg8v7p0vs, t606));
                                            } else {
                                                t610 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t609)(t607.env, ccx608, NULL, t606);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll553;
                                            }
                                            uint8_t t611 = (uint8_t)!t610;
                                            gm_l115 = t611;
                                        }
                                        uint8_t t612 = gm_l115;
                                        if (t612) {
                                            gm_l114 = ((uint8_t)1);
                                        } else {
                                            void * t613 = gm_l2;
                                            uint64_t t614 = gm_l61;
                                            uint8_t t615 = gm_f_is_decl_used_oldf2ja(t613, t614);
                                            gm_l114 = t615;
                                        }
                                        uint8_t t616 = gm_l114;
                                        if (t616) {
                                            gm_l113 = ((uint8_t)1);
                                        } else {
                                            void * t617 = gm_l0;
                                            void * t618 = GM_LD(void *, (((uint8_t *)t617) + 72));
                                            uint64_t t619 = GM_LD(uint64_t, ((((uint8_t *)t617) + 72) + 8));
                                            uint64_t t620 = gm_l61;
                                            if ((uintptr_t)t620 >= (uintptr_t)(t619)) gm_trap_index((uintptr_t)t620, t619, gm_srco9vbah234t6e, 183, 165);
                                            uint8_t t621 = GM_LD(uint8_t, (((uint8_t *)t618) + (uintptr_t)t620 * 1));
                                            gm_l113 = t621;
                                        }
                                        uint8_t t622 = gm_l113;
                                        if (t622) {
                                            goto gm_lb83;
                                        }
                                        {
                                            {
                                                {
                                                    void * t623 = gm_l62;
                                                    uint8_t t624 = GM_LD(uint8_t, (((((uint8_t *)t623) + 40) + 64) + 0));
                                                    uint8_t t625 = (uint8_t)(t624 == ((uint8_t)0ULL));
                                                    if (!t625) {
                                                        goto gm_lb89;
                                                    }
                                                    memmove(((uint8_t *)&F.l65), (((((uint8_t *)t623) + 40) + 64) + 8), 64);
                                                }
                                                gm_l66 = ((uint8_t)0);
                                                void * t626 = gm_l62;
                                                gm_b16_8 t627 = GM_LD(gm_b16_8, ((((uint8_t *)t626) + 40) + 40));
                                                gm_l67 = t627;
                                                gm_l68 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t629 = gm_l68;
                                                        uint64_t t630 = GM_LD(uint64_t, (((uint8_t *)&gm_l67) + 8));
                                                        uint8_t t631 = (t629 < t630);
                                                        if (!t631) {
                                                            goto gm_lb90;
                                                        }
                                                        {
                                                            void * t632 = GM_LD(void *, ((uint8_t *)&gm_l67));
                                                            uint64_t t633 = GM_LD(uint64_t, (((uint8_t *)&gm_l67) + 8));
                                                            uint64_t t634 = gm_l68;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l69), (((uint8_t *)t632) + (uintptr_t)t634 * 72), 72);
                                                                    }
                                                                    {
                                                                        gm_b16_8 t635 = GM_LD(gm_b16_8, ((uint8_t *)&F.l69));
                                                                        gm_b16_8 t636;
                                                                        GM_ST(void *, (uint8_t *)&t636, (void *)(gm_spe8t3e79vnal));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t636 + 8, (uintptr_t)(6));
                                                                        gm_b16_8 t637;
                                                                        GM_ST(void *, (uint8_t *)&t637, (void *)(gm_s1ft2nrvnhcbp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t637 + 8, (uintptr_t)(9));
                                                                        gm_t6j6smj7qoctu t638;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t638 + 0), t636);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t638 + 16), t637);
                                                                        uint8_t t639 = 0;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t638) + 0, ((uint8_t *)&t635))) t639 = 1;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t638) + 16, ((uint8_t *)&t635))) t639 = 1;
                                                                        uint8_t t640 = (uint8_t)(t639);
                                                                        if (t640) {
                                                                            gm_l66 = ((uint8_t)1);
                                                                        }
                                                                    }
                                                                    goto gm_lb93;
                                                                }
gm_lb94:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 186, 9);
                                                            }
gm_lb93:;
                                                        }
gm_lb92:;
                                                        uint64_t t641 = gm_l68;
                                                        uint64_t r642; bool o643 = __builtin_add_overflow(t641, ((uint64_t)1ULL), &r642);
                                                        uint64_t t644 = r642;
                                                        gm_l68 = t644;
                                                    }
                                                }
gm_lb90:;
                                                uint8_t t645 = gm_l66;
                                                if (t645) {
                                                    goto gm_lb83;
                                                }
                                                {
                                                    void * t646 = gm_l2;
                                                    uint64_t t647 = gm_l61;
                                                    gm_f_state_a5bnsjb((void *)&F.l70, (void *)NULL, cx, NULL, t646, t647);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll553;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t648 = GM_LD(uint8_t, (((uint8_t *)&F.l70) + 0));
                                                        uint8_t t649 = (uint8_t)(t648 == ((uint8_t)2ULL));
                                                        if (!t649) {
                                                            goto gm_lb96;
                                                        }
                                                        gm_l119 = ((uint8_t)0);
                                                        goto gm_lb95;
                                                    }
gm_lb96:;
                                                    {
                                                        gm_l119 = ((uint8_t)1);
                                                        goto gm_lb95;
                                                    }
gm_lb97:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 191, 12);
                                                }
gm_lb95:;
                                                uint8_t t650 = gm_l119;
                                                if (t650) {
                                                    goto gm_lb83;
                                                }
                                                gm_b16_8 t651;
                                                GM_ST(void *, (uint8_t *)&t651, (void *)(gm_svklio0qebpog));
                                                GM_ST(uintptr_t, (uint8_t *)&t651 + 8, (uintptr_t)(8));
                                                gm_l71 = t651;
                                                void * t652 = GM_LD(void *, (((uint8_t *)&F.l65) + 40));
                                                {
                                                    {
                                                        uint8_t t653 = GM_LD(uint8_t, ((((uint8_t *)t652) + 8) + 0));
                                                        uint8_t t654 = (uint8_t)(t653 == ((uint8_t)37ULL));
                                                        if (!t654) {
                                                            goto gm_lb99;
                                                        }
                                                        gm_b16_8 t655;
                                                        GM_ST(void *, (uint8_t *)&t655, (void *)(gm_sq0dqiq83b924));
                                                        GM_ST(uintptr_t, (uint8_t *)&t655 + 8, (uintptr_t)(8));
                                                        gm_l71 = t655;
                                                        goto gm_lb98;
                                                    }
gm_lb99:;
                                                    {
                                                        uint8_t t656 = GM_LD(uint8_t, ((((uint8_t *)t652) + 8) + 0));
                                                        uint8_t t657 = (uint8_t)(t656 == ((uint8_t)39ULL));
                                                        if (!t657) {
                                                            goto gm_lb100;
                                                        }
                                                        gm_b16_8 t658;
                                                        GM_ST(void *, (uint8_t *)&t658, (void *)(gm_sg3kpa3h16no3));
                                                        GM_ST(uintptr_t, (uint8_t *)&t658 + 8, (uintptr_t)(6));
                                                        gm_l71 = t658;
                                                        goto gm_lb98;
                                                    }
gm_lb100:;
                                                    {
                                                        uint8_t t659 = GM_LD(uint8_t, ((((uint8_t *)t652) + 8) + 0));
                                                        uint8_t t660 = (uint8_t)(t659 == ((uint8_t)40ULL));
                                                        if (!t660) {
                                                            goto gm_lb101;
                                                        }
                                                        gm_b16_8 t661;
                                                        GM_ST(void *, (uint8_t *)&t661, (void *)(gm_sa0amdcmvej1l));
                                                        GM_ST(uintptr_t, (uint8_t *)&t661 + 8, (uintptr_t)(13));
                                                        gm_l71 = t661;
                                                        goto gm_lb98;
                                                    }
gm_lb101:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t662 = GM_LD(uint8_t, ((((uint8_t *)t652) + 8) + 0));
                                                                uint8_t t663 = (uint8_t)(t662 == ((uint8_t)33ULL));
                                                                if (!t663) {
                                                                    goto gm_lb104;
                                                                }
                                                                goto gm_lb103;
                                                            }
gm_lb104:;
                                                            {
                                                                uint8_t t664 = GM_LD(uint8_t, ((((uint8_t *)t652) + 8) + 0));
                                                                uint8_t t665 = (uint8_t)(t664 == ((uint8_t)34ULL));
                                                                if (!t665) {
                                                                    goto gm_lb105;
                                                                }
                                                                goto gm_lb103;
                                                            }
gm_lb105:;
                                                            goto gm_lb102;
                                                        }
gm_lb103:;
                                                        gm_b16_8 t666;
                                                        GM_ST(void *, (uint8_t *)&t666, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t666 + 8, (uintptr_t)(4));
                                                        gm_l71 = t666;
                                                        goto gm_lb98;
                                                    }
gm_lb102:;
                                                    {
                                                        uint8_t t667 = GM_LD(uint8_t, ((((uint8_t *)t652) + 8) + 0));
                                                        uint8_t t668 = (uint8_t)(t667 == ((uint8_t)35ULL));
                                                        if (!t668) {
                                                            goto gm_lb106;
                                                        }
                                                        gm_b16_8 t669;
                                                        GM_ST(void *, (uint8_t *)&t669, (void *)(gm_svqdrhms9i231));
                                                        GM_ST(uintptr_t, (uint8_t *)&t669 + 8, (uintptr_t)(6));
                                                        gm_l71 = t669;
                                                        goto gm_lb98;
                                                    }
gm_lb106:;
                                                    {
                                                        uint8_t t670 = GM_LD(uint8_t, ((((uint8_t *)t652) + 8) + 0));
                                                        uint8_t t671 = (uint8_t)(t670 == ((uint8_t)36ULL));
                                                        if (!t671) {
                                                            goto gm_lb107;
                                                        }
                                                        void * t672 = GM_LD(void *, (((((uint8_t *)t652) + 8) + 8) + 16));
                                                        gm_l72 = t672;
                                                        void * t673 = gm_l72;
                                                        {
                                                            {
                                                                uint8_t t674 = GM_LD(uint8_t, ((((uint8_t *)t673) + 8) + 0));
                                                                uint8_t t675 = (uint8_t)(t674 == ((uint8_t)33ULL));
                                                                if (!t675) {
                                                                    goto gm_lb109;
                                                                }
                                                                gm_l121 = ((uint8_t)1);
                                                                goto gm_lb108;
                                                            }
gm_lb109:;
                                                            {
                                                                gm_l121 = ((uint8_t)0);
                                                                goto gm_lb108;
                                                            }
gm_lb110:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 199, 38);
                                                        }
gm_lb108:;
                                                        uint8_t t676 = gm_l121;
                                                        if (t676) {
                                                            gm_l120 = ((uint8_t)1);
                                                        } else {
                                                            void * t677 = gm_l72;
                                                            {
                                                                {
                                                                    uint8_t t678 = GM_LD(uint8_t, ((((uint8_t *)t677) + 8) + 0));
                                                                    uint8_t t679 = (uint8_t)(t678 == ((uint8_t)34ULL));
                                                                    if (!t679) {
                                                                        goto gm_lb112;
                                                                    }
                                                                    gm_l122 = ((uint8_t)1);
                                                                    goto gm_lb111;
                                                                }
gm_lb112:;
                                                                {
                                                                    gm_l122 = ((uint8_t)0);
                                                                    goto gm_lb111;
                                                                }
gm_lb113:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 199, 66);
                                                            }
gm_lb111:;
                                                            uint8_t t680 = gm_l122;
                                                            gm_l120 = t680;
                                                        }
                                                        uint8_t t681 = gm_l120;
                                                        if (!t681) {
                                                            goto gm_lb107;
                                                        }
                                                        gm_b16_8 t682;
                                                        GM_ST(void *, (uint8_t *)&t682, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t682 + 8, (uintptr_t)(4));
                                                        gm_l71 = t682;
                                                        goto gm_lb98;
                                                    }
gm_lb107:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t683 = GM_LD(uint8_t, (((uint8_t *)&F.l70) + 0));
                                                                uint8_t t684 = (uint8_t)(t683 == ((uint8_t)2ULL));
                                                                if (!t684) {
                                                                    goto gm_lb116;
                                                                }
                                                                memmove(((uint8_t *)&F.l73), (((uint8_t *)&F.l70) + 8), 112);
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t685 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 0));
                                                                                uint8_t t686 = (uint8_t)(t685 == ((uint8_t)0ULL));
                                                                                if (!t686) {
                                                                                    goto gm_lb120;
                                                                                }
                                                                                goto gm_lb119;
                                                                            }
gm_lb120:;
                                                                            {
                                                                                uint8_t t687 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 0));
                                                                                uint8_t t688 = (uint8_t)(t687 == ((uint8_t)1ULL));
                                                                                if (!t688) {
                                                                                    goto gm_lb121;
                                                                                }
                                                                                goto gm_lb119;
                                                                            }
gm_lb121:;
                                                                            goto gm_lb118;
                                                                        }
gm_lb119:;
                                                                        gm_b16_8 t689;
                                                                        GM_ST(void *, (uint8_t *)&t689, (void *)(gm_skr6p9lfc5ftp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t689 + 8, (uintptr_t)(10));
                                                                        gm_l71 = t689;
                                                                        goto gm_lb117;
                                                                    }
gm_lb118:;
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t690 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 0));
                                                                                uint8_t t691 = (uint8_t)(t690 == ((uint8_t)4ULL));
                                                                                if (!t691) {
                                                                                    goto gm_lb124;
                                                                                }
                                                                                goto gm_lb123;
                                                                            }
gm_lb124:;
                                                                            {
                                                                                uint8_t t692 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 0));
                                                                                uint8_t t693 = (uint8_t)(t692 == ((uint8_t)3ULL));
                                                                                if (!t693) {
                                                                                    goto gm_lb125;
                                                                                }
                                                                                goto gm_lb123;
                                                                            }
gm_lb125:;
                                                                            goto gm_lb122;
                                                                        }
gm_lb123:;
                                                                        gm_b16_8 t694;
                                                                        GM_ST(void *, (uint8_t *)&t694, (void *)(gm_svqdrhms9i231));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t694 + 8, (uintptr_t)(6));
                                                                        gm_l71 = t694;
                                                                        goto gm_lb117;
                                                                    }
gm_lb122:;
                                                                    {
                                                                        uint8_t t695 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 0));
                                                                        uint8_t t696 = (uint8_t)(t695 == ((uint8_t)10ULL));
                                                                        if (!t696) {
                                                                            goto gm_lb126;
                                                                        }
                                                                        gm_b16_8 t697;
                                                                        GM_ST(void *, (uint8_t *)&t697, (void *)(gm_sptnm8c6c52dr));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t697 + 8, (uintptr_t)(6));
                                                                        gm_l71 = t697;
                                                                        goto gm_lb117;
                                                                    }
gm_lb126:;
                                                                    {
                                                                        uint8_t t698 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 0));
                                                                        uint8_t t699 = (uint8_t)(t698 == ((uint8_t)9ULL));
                                                                        if (!t699) {
                                                                            goto gm_lb127;
                                                                        }
                                                                        gm_b16_8 t700;
                                                                        GM_ST(void *, (uint8_t *)&t700, (void *)(gm_sg3kpa3h16no3));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t700 + 8, (uintptr_t)(6));
                                                                        gm_l71 = t700;
                                                                        goto gm_lb117;
                                                                    }
gm_lb127:;
                                                                    {
                                                                        goto gm_lb117;
                                                                    }
gm_lb128:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 202, 21);
                                                                }
gm_lb117:;
                                                                goto gm_lb115;
                                                            }
gm_lb116:;
                                                        }
gm_lb115:;
                                                        goto gm_lb98;
                                                    }
gm_lb114:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 193, 9);
                                                }
gm_lb98:;
                                                {
                                                    void * t701 = gm_l0;
                                                    void * t702 = (void *)(((uint8_t *)t701) + 208);
                                                    void * t703 = gm_l62;
                                                    gm_b16_8 t704 = GM_LD(gm_b16_8, ((uint8_t *)t703));
                                                    void * t705 = gm_l62;
                                                    gm_tl874t2atnlh3 t706 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t705) + 16));
                                                    void * t707 = gm_l62;
                                                    gm_tl874t2atnlh3 t708 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t707) + 40) + 4));
                                                    gm_b16_8 t709 = gm_l71;
                                                    gm_tt384v6n8ojib t710;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t710 + 0), t704);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t710 + 16), t706);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t710 + 28), t708);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t710 + 40), t709);
                                                    gm_tgitt824hikn0 t711;
                                                    GM_ST(uint8_t, (uint8_t *)&t711 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t711 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t711 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t711 + 64, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t711 + 0), ((uint8_t)2ULL));
                                                    GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t711 + 8), t710);
                                                    gm_b0_1 t712 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t702, &t711);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll553;
                                                    }
                                                }
                                                goto gm_lb88;
                                            }
gm_lb89:;
                                            goto gm_lb83;
                                        }
gm_lb88:;
                                    }
                                    {
                                        goto gm_lb84;
                                    }
                                }
gm_lb85:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 177, 5);
                            }
                        }
gm_lb84:;
                    }
gm_lb83:;
                }
                {
                    uint64_t t713 = gm_l60;
                    uint64_t r714; bool o715 = __builtin_add_overflow(t713, ((uint64_t)1ULL), &r714);
                    uint64_t t716 = r714;
                    gm_l60 = t716;
                }
            }
        }
        goto gm_ls717;
gm_ll553:;
        if (gm_unw.frame == &F.h && gm_unw.label == 10) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb81; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb83; }
        }
        goto gm_lad;
gm_ls717:;
gm_lb81:;
    }
    {
        void * t718 = gm_l2;
        gm_b16_8 t719 = GM_LD(gm_b16_8, (((uint8_t *)t718) + 2664));
        gm_l74 = t719;
        gm_l75 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t721 = gm_l75;
                uint64_t t722 = GM_LD(uint64_t, (((uint8_t *)&gm_l74) + 8));
                uint8_t t723 = (t721 < t722);
                if (!t723) {
                    goto gm_lb129;
                }
                {
                    void * t724 = GM_LD(void *, ((uint8_t *)&gm_l74));
                    uint64_t t725 = GM_LD(uint64_t, (((uint8_t *)&gm_l74) + 8));
                    uint64_t t726 = gm_l75;
                    {
                        {
                            gm_tl874t2atnlh3 t727 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t724) + (uintptr_t)t726 * 12));
                            gm_l76 = t727;
                            void * t728 = gm_l0;
                            void * t729 = (void *)(((uint8_t *)t728) + 208);
                            gm_tl874t2atnlh3 t730 = gm_l76;
                            gm_tgitt824hikn0 t731;
                            memset(&t731, 0, sizeof t731);
                            GM_ST(uint8_t, ((uint8_t *)&t731 + 0), ((uint8_t)11ULL));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t731 + 8), t730);
                            gm_b0_1 t732 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t729, &t731);
                            if (gm_unw.kind) {
                                goto gm_ll720;
                            }
                            goto gm_lb132;
                        }
gm_lb133:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 214, 5);
                    }
gm_lb132:;
                }
gm_lb131:;
                uint64_t t733 = gm_l75;
                uint64_t r734; bool o735 = __builtin_add_overflow(t733, ((uint64_t)1ULL), &r734);
                uint64_t t736 = r734;
                gm_l75 = t736;
            }
        }
        goto gm_ls737;
gm_ll720:;
        if (gm_unw.frame == &F.h && gm_unw.label == 12) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb129; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb131; }
        }
        goto gm_lad;
gm_ls737:;
gm_lb129:;
        void * t738 = gm_l2;
        gm_b16_8 t739 = GM_LD(gm_b16_8, (((uint8_t *)t738) + 2704));
        gm_l77 = t739;
        gm_l78 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t741 = gm_l78;
                uint64_t t742 = GM_LD(uint64_t, (((uint8_t *)&gm_l77) + 8));
                uint8_t t743 = (t741 < t742);
                if (!t743) {
                    goto gm_lb134;
                }
                {
                    void * t744 = GM_LD(void *, ((uint8_t *)&gm_l77));
                    uint64_t t745 = GM_LD(uint64_t, (((uint8_t *)&gm_l77) + 8));
                    uint64_t t746 = gm_l78;
                    {
                        {
                            gm_tl874t2atnlh3 t747 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t744) + (uintptr_t)t746 * 24));
                            gm_l79 = t747;
                            gm_tl874t2atnlh3 t748 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t744) + (uintptr_t)t746 * 24) + 12));
                            gm_l80 = t748;
                            {
                                void * t749 = gm_l0;
                                void * t750 = (void *)(((uint8_t *)t749) + 208);
                                gm_tl874t2atnlh3 t751 = gm_l79;
                                gm_tl874t2atnlh3 t752 = gm_l80;
                                gm_t2p74ki8sl4an t753;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t753 + 0), t751);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t753 + 12), t752);
                                gm_tgitt824hikn0 t754;
                                memset(&t754, 0, sizeof t754);
                                GM_ST(uint8_t, ((uint8_t *)&t754 + 0), ((uint8_t)12ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t754 + 8), t753);
                                gm_b0_1 t755 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t750, &t754);
                                if (gm_unw.kind) {
                                    goto gm_ll740;
                                }
                            }
                            goto gm_lb137;
                        }
gm_lb138:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 215, 5);
                    }
gm_lb137:;
                }
gm_lb136:;
                uint64_t t756 = gm_l78;
                uint64_t r757; bool o758 = __builtin_add_overflow(t756, ((uint64_t)1ULL), &r757);
                uint64_t t759 = r757;
                gm_l78 = t759;
            }
        }
        goto gm_ls760;
gm_ll740:;
        if (gm_unw.frame == &F.h && gm_unw.label == 13) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb134; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb136; }
        }
        goto gm_lad;
gm_ls760:;
gm_lb134:;
        void * t761 = gm_l2;
        gm_b16_8 t762 = GM_LD(gm_b16_8, (((uint8_t *)t761) + 2744));
        gm_l81 = t762;
        gm_l82 = ((uint64_t)0ULL);
    }
    {
        {
            for (;;) {
                uint64_t t764 = gm_l82;
                uint64_t t765 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                uint8_t t766 = (t764 < t765);
                if (!t766) {
                    goto gm_lb139;
                }
                {
                    void * t767 = GM_LD(void *, ((uint8_t *)&gm_l81));
                    uint64_t t768 = GM_LD(uint64_t, (((uint8_t *)&gm_l81) + 8));
                    uint64_t t769 = gm_l82;
                    {
                        {
                            gm_tl874t2atnlh3 t770 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t767) + (uintptr_t)t769 * 24));
                            gm_l83 = t770;
                            gm_tl874t2atnlh3 t771 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t767) + (uintptr_t)t769 * 24) + 12));
                            gm_l84 = t771;
                            {
                                void * t772 = gm_l0;
                                void * t773 = (void *)(((uint8_t *)t772) + 208);
                                gm_tl874t2atnlh3 t774 = gm_l83;
                                gm_tl874t2atnlh3 t775 = gm_l84;
                                gm_t2p74ki8sl4an t776;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t776 + 0), t774);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t776 + 12), t775);
                                gm_tgitt824hikn0 t777;
                                memset(&t777, 0, sizeof t777);
                                GM_ST(uint8_t, ((uint8_t *)&t777 + 0), ((uint8_t)13ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t777 + 8), t776);
                                gm_b0_1 t778 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t773, &t777);
                                if (gm_unw.kind) {
                                    goto gm_ll763;
                                }
                            }
                            goto gm_lb142;
                        }
gm_lb143:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 216, 5);
                    }
gm_lb142:;
                }
gm_lb141:;
                uint64_t t779 = gm_l82;
                uint64_t r780; bool o781 = __builtin_add_overflow(t779, ((uint64_t)1ULL), &r780);
                uint64_t t782 = r780;
                gm_l82 = t782;
            }
        }
        goto gm_ls783;
gm_ll763:;
        if (gm_unw.frame == &F.h && gm_unw.label == 14) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb139; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb141; }
        }
        goto gm_lad;
gm_ls783:;
gm_lb139:;
        gm_trqfvmjtt4sij t784;
        gm_f_list_1aqn740((void *)&t784, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l85 = t784;
        void * t785 = gm_l0;
        gm_b16_8 t786 = GM_LD(gm_b16_8, (((uint8_t *)t785) + 208));
        gm_l86 = t786;
        gm_l87 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t788 = gm_l87;
                uint64_t t789 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                uint8_t t790 = (t788 < t789);
                if (!t790) {
                    goto gm_lb144;
                }
                {
                    void * t791 = GM_LD(void *, ((uint8_t *)&gm_l86));
                    uint64_t t792 = GM_LD(uint64_t, (((uint8_t *)&gm_l86) + 8));
                    uint64_t t793 = gm_l87;
                    {
                        {
                            memmove(((uint8_t *)&F.l88), (((uint8_t *)t791) + (uintptr_t)t793 * 72), 72);
                            {
                                {
                                    uint8_t t794 = GM_LD(uint8_t, (((uint8_t *)&F.l88) + 0));
                                    uint8_t t795 = (uint8_t)(t794 == ((uint8_t)3ULL));
                                    if (!t795) {
                                        goto gm_lb150;
                                    }
                                    gm_tl874t2atnlh3 t796 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l88) + 8));
                                    gm_l89 = t796;
                                    gm_closure t797 = gm_l3;
                                    gm_tl874t2atnlh3 t798 = gm_l89;
                                    gm_closure t799 = t797;
                                    gm_node *ccx800 = t799.cx;
                                    void * t801 = t799.code;
                                    uint8_t t802;
                                    if (GM_PTR_TAGGED(t801)) {
                                        t802 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t801))(GM_CONV(gm_cseahvg8v7p0vs, t798));
                                    } else {
                                        t802 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t801)(t799.env, ccx800, NULL, t798);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll787;
                                    }
                                    gm_l95 = t802;
                                    goto gm_lb149;
                                }
gm_lb150:;
                                {
                                    uint8_t t803 = GM_LD(uint8_t, (((uint8_t *)&F.l88) + 0));
                                    uint8_t t804 = (uint8_t)(t803 == ((uint8_t)4ULL));
                                    if (!t804) {
                                        goto gm_lb151;
                                    }
                                    gm_tl874t2atnlh3 t805 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l88) + 8));
                                    gm_l90 = t805;
                                    gm_closure t806 = gm_l3;
                                    gm_tl874t2atnlh3 t807 = gm_l90;
                                    gm_closure t808 = t806;
                                    gm_node *ccx809 = t808.cx;
                                    void * t810 = t808.code;
                                    uint8_t t811;
                                    if (GM_PTR_TAGGED(t810)) {
                                        t811 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t810))(GM_CONV(gm_cseahvg8v7p0vs, t807));
                                    } else {
                                        t811 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t810)(t808.env, ccx809, NULL, t807);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll787;
                                    }
                                    gm_l95 = t811;
                                    goto gm_lb149;
                                }
gm_lb151:;
                                {
                                    uint8_t t812 = GM_LD(uint8_t, (((uint8_t *)&F.l88) + 0));
                                    uint8_t t813 = (uint8_t)(t812 == ((uint8_t)5ULL));
                                    if (!t813) {
                                        goto gm_lb152;
                                    }
                                    gm_tl874t2atnlh3 t814 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l88) + 8));
                                    gm_l91 = t814;
                                    gm_closure t815 = gm_l3;
                                    gm_tl874t2atnlh3 t816 = gm_l91;
                                    gm_closure t817 = t815;
                                    gm_node *ccx818 = t817.cx;
                                    void * t819 = t817.code;
                                    uint8_t t820;
                                    if (GM_PTR_TAGGED(t819)) {
                                        t820 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t819))(GM_CONV(gm_cseahvg8v7p0vs, t816));
                                    } else {
                                        t820 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t819)(t817.env, ccx818, NULL, t816);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll787;
                                    }
                                    gm_l95 = t820;
                                    goto gm_lb149;
                                }
gm_lb152:;
                                {
                                    uint8_t t821 = GM_LD(uint8_t, (((uint8_t *)&F.l88) + 0));
                                    uint8_t t822 = (uint8_t)(t821 == ((uint8_t)11ULL));
                                    if (!t822) {
                                        goto gm_lb153;
                                    }
                                    gm_tl874t2atnlh3 t823 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l88) + 8));
                                    gm_l92 = t823;
                                    gm_closure t824 = gm_l3;
                                    gm_tl874t2atnlh3 t825 = gm_l92;
                                    gm_closure t826 = t824;
                                    gm_node *ccx827 = t826.cx;
                                    void * t828 = t826.code;
                                    uint8_t t829;
                                    if (GM_PTR_TAGGED(t828)) {
                                        t829 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t828))(GM_CONV(gm_cseahvg8v7p0vs, t825));
                                    } else {
                                        t829 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t828)(t826.env, ccx827, NULL, t825);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll787;
                                    }
                                    gm_l95 = t829;
                                    goto gm_lb149;
                                }
gm_lb153:;
                                {
                                    uint8_t t830 = GM_LD(uint8_t, (((uint8_t *)&F.l88) + 0));
                                    uint8_t t831 = (uint8_t)(t830 == ((uint8_t)12ULL));
                                    if (!t831) {
                                        goto gm_lb154;
                                    }
                                    gm_tl874t2atnlh3 t832 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l88) + 8));
                                    gm_l93 = t832;
                                    gm_closure t833 = gm_l3;
                                    gm_tl874t2atnlh3 t834 = gm_l93;
                                    gm_closure t835 = t833;
                                    gm_node *ccx836 = t835.cx;
                                    void * t837 = t835.code;
                                    uint8_t t838;
                                    if (GM_PTR_TAGGED(t837)) {
                                        t838 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t837))(GM_CONV(gm_cseahvg8v7p0vs, t834));
                                    } else {
                                        t838 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t837)(t835.env, ccx836, NULL, t834);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll787;
                                    }
                                    gm_l95 = t838;
                                    goto gm_lb149;
                                }
gm_lb154:;
                                {
                                    uint8_t t839 = GM_LD(uint8_t, (((uint8_t *)&F.l88) + 0));
                                    uint8_t t840 = (uint8_t)(t839 == ((uint8_t)13ULL));
                                    if (!t840) {
                                        goto gm_lb155;
                                    }
                                    gm_tl874t2atnlh3 t841 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l88) + 8));
                                    gm_l94 = t841;
                                    gm_closure t842 = gm_l3;
                                    gm_tl874t2atnlh3 t843 = gm_l94;
                                    gm_closure t844 = t842;
                                    gm_node *ccx845 = t844.cx;
                                    void * t846 = t844.code;
                                    uint8_t t847;
                                    if (GM_PTR_TAGGED(t846)) {
                                        t847 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t846))(GM_CONV(gm_cseahvg8v7p0vs, t843));
                                    } else {
                                        t847 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t846)(t844.env, ccx845, NULL, t843);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll787;
                                    }
                                    gm_l95 = t847;
                                    goto gm_lb149;
                                }
gm_lb155:;
                                {
                                    gm_l95 = ((uint8_t)1);
                                    goto gm_lb149;
                                }
gm_lb156:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 219, 17);
                            }
gm_lb149:;
                            uint8_t t848 = gm_l95;
                            if (t848) {
                                void * t849 = (void *)((uint8_t *)&F.l85);
                                gm_b0_1 t850 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t849, &(*(gm_tgitt824hikn0 *)((uint8_t *)&F.l88)));
                                if (gm_unw.kind) {
                                    goto gm_ll787;
                                }
                            }
                            goto gm_lb147;
                        }
gm_lb148:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 218, 5);
                    }
gm_lb147:;
                }
gm_lb146:;
                uint64_t t851 = gm_l87;
                uint64_t r852; bool o853 = __builtin_add_overflow(t851, ((uint64_t)1ULL), &r852);
                uint64_t t854 = r852;
                gm_l87 = t854;
            }
        }
        goto gm_ls855;
gm_ll787:;
        if (gm_unw.frame == &F.h && gm_unw.label == 15) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb144; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb146; }
        }
        goto gm_lad;
gm_ls855:;
gm_lb144:;
    }
    {
        void * t856 = gm_l0;
        memmove((((uint8_t *)t856) + 208), ((uint8_t *)&F.l85), 40);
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
inline __attribute__((aligned(4))) uint8_t gm_f_same_value_7pehjnc(void * a0, void * a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_value_7pehjnc F;
    void * gm_l0; /* c */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* t */
    uint8_t gm_l5; /* plain */
    GM_STACK_CHECK(&F, 225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_l3 = t11;
    void * t12 = gm_l1;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
    gm_l4 = t13;
    void * t14 = gm_l3;
    gm_t88rcucg1b7uk t15 = gm_l4;
    uint8_t t16 = gm_f_is_integer_8d4f9ek(t14, GM_CONV(gm_csguankko4lmhd, t15));
    gm_l5 = t16;
    void * t17 = gm_l3;
    gm_t88rcucg1b7uk t18 = gm_l4;
    gm_f_kind_jcnt4hm((void *)&gm_l6, t17, GM_CONV(gm_csguankko4lmhd, t18));
    {
        {
            {
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)4ULL));
                    if (!t20) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)9ULL));
                    if (!t24) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 410, 5);
    }
gm_lb1:;
    uint8_t t25 = gm_l5;
    if (t25) {
        void * t26 = gm_l1;
        gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
        void * t28 = gm_l2;
        gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 72));
        uint8_t t30 = (!gm_eqff85ac10o3(((uint8_t *)&t27), ((uint8_t *)&t29)));
        gm_l8 = t30;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t31 = gm_l8;
    if (t31) {
        void * t32 = gm_l1;
        void * t33 = gm_l2;
        uint8_t t34 = gm_f_path_eq_l3qbb7v(t32, t33);
        gm_l7 = t34;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t35 = gm_l7;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_use_of_q9agaul(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_use_of_q9agaul F;
    void * gm_l0; /* c */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * gm_l3;
    void * gm_l4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 16);
    gm_tcc1rq4n1avb2 t7 = gm_l1;
    void * t8 = gm_f_get_ptr_1a4voen(t6, t7);
    gm_l3 = t8;
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (t9) {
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
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 290, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l2;
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = (void *)(((uint8_t *)t11) + 16);
        gm_tcc1rq4n1avb2 t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_7s4om10((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t15 + 0), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 40), ((uint8_t)0));
        gm_b0_1 t16 = gm_f_put_he2q4rq((void *)NULL, cx, NULL, t12, t13, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 16);
    gm_tcc1rq4n1avb2 t19 = gm_l1;
    void * t20 = gm_f_get_ptr_1a4voen(t18, t19);
    gm_l4 = t20;
    uint8_t t21 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (!t21) gm_trap("unwrap of null", gm_srco9vbah234t6e, 291, 12);
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3) {
    struct gm_fr_visit_unu9ms6 F;
    void * gm_l2; /* e */
    void * gm_l4; /* tys */
    void * gm_l5; /* p */
    uint8_t gm_l6; /* is_const */
    gm_tao63pk3r18v5 gm_l7; /* sl */
    uint8_t gm_l8; /* is_const */
    uint32_t gm_l10; /* g */
    uint32_t gm_l11; /* g */
    uint32_t gm_l12; /* g */
    void * gm_l13; /* b */
    gm_b16_8 gm_l14; /* arms */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l17; /* a */
    gm_trl2khmuphncd gm_l18; /* x */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_tlr9dp305htm7 gm_l21; /* cp */
    void * gm_l22; /* pat */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_tlr9dp305htm7 gm_l26; /* cp */
    void * gm_l27; /* pat */
    gm_t3dcoc7077t1q gm_l28; /* x */
    uint32_t gm_l29; /* l */
    void * gm_l30; /* lhs */
    void * gm_l31; /* rhs */
    uint8_t gm_l32; /* negated */
    gm_tqs5p4n2tq19v gm_l33; /* lb */
    gm_tqs5p4n2tq19v gm_l34; /* rb */
    uint8_t gm_l35; /* b */
    void * gm_l36; /* other */
    gm_ts6oqppjh0ba3 gm_l37; /* op */
    void * gm_l38; /* lhs */
    void * gm_l39; /* rhs */
    GM_STACK_CHECK(&F, 2036u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_t53at80pfdus3 gm_l41;
    gm_t53at80pfdus3 gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    {
        void * t60 = F.l0;
        void * t61 = GM_LD(void *, ((uint8_t *)t60));
        void * t62 = (void *)(((uint8_t *)t61) + 8);
        gm_l4 = t62;
        void * t63 = gm_l2;
        {
            {
                {
                    uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)23ULL));
                    if (!t65) {
                        goto gm_lb2;
                    }
                    void * t66 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l5 = t66;
                    {
                        {
                            void * t67 = gm_l4;
                            void * t68 = gm_l2;
                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t68));
                            gm_f_kind_jcnt4hm((void *)&gm_l41, t67, GM_CONV(gm_csguankko4lmhd, t69));
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
                            if (!t71) {
                                goto gm_lb4;
                            }
                            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 8));
                            gm_l6 = t72;
                            uint8_t t73 = gm_l6;
                            uint8_t t74 = (uint8_t)!t73;
                            if (t74) {
                                void * t75 = F.l0;
                                uint32_t t76 = F.l1;
                                void * t77 = gm_l5;
                                gm_b0_1 t78 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t75, t76, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)20ULL));
                    if (!t80) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t63) + 8) + 8), 32);
                    {
                        {
                            void * t81 = gm_l4;
                            void * t82 = gm_l2;
                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t82));
                            gm_f_kind_jcnt4hm((void *)&gm_l42, t81, GM_CONV(gm_csguankko4lmhd, t83));
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)10ULL));
                            if (!t85) {
                                goto gm_lb7;
                            }
                            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 8));
                            gm_l8 = t86;
                            uint8_t t87 = gm_l8;
                            uint8_t t88 = (uint8_t)!t87;
                            if (t88) {
                                void * t89 = F.l0;
                                uint32_t t90 = F.l1;
                                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                gm_b0_1 t92 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t89, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t94 = (uint8_t)(t93 == ((uint8_t)33ULL));
                    if (!t94) {
                        goto gm_lb8;
                    }
                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t63) + 8) + 8), 40);
                    {
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)0ULL));
                            if (!t96) {
                                goto gm_lb10;
                            }
                            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 8));
                            gm_l10 = t97;
                            void * t98 = F.l3;
                            uint32_t t99 = gm_l10;
                            gm_b0_1 t100 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t98, t99);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)25ULL));
                            if (!t102) {
                                goto gm_lb13;
                            }
                            uint32_t t103 = GM_LD(uint32_t, ((((uint8_t *)t63) + 8) + 8));
                            gm_l11 = t103;
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)26ULL));
                            if (!t105) {
                                goto gm_lb14;
                            }
                            uint32_t t106 = GM_LD(uint32_t, ((((uint8_t *)t63) + 8) + 8));
                            gm_l11 = t106;
                            goto gm_lb12;
                        }
gm_lb14:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t107 = F.l3;
                    uint32_t t108 = gm_l11;
                    gm_b0_1 t109 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t107, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t110 = F.l0;
                    void * t111 = GM_LD(void *, (((uint8_t *)t110) + 112));
                    uint64_t t112 = GM_LD(uint64_t, ((((uint8_t *)t110) + 112) + 8));
                    void * t113 = F.l0;
                    void * t114 = GM_LD(void *, ((uint8_t *)t113));
                    uint32_t t115 = gm_l11;
                    uint32_t t116 = gm_f_generic_of_1861hm9(t114, t115);
                    if ((uintptr_t)t116 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t116, t112, gm_srco9vbah234t6e, 308, 13);
                    GM_ST(uint8_t, (((uint8_t *)t111) + (uintptr_t)t116 * 1), ((uint8_t)1));
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t117 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t118 = (uint8_t)(t117 == ((uint8_t)45ULL));
                    if (!t118) {
                        goto gm_lb15;
                    }
                    void * t119 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l13 = t119;
                    void * t120 = F.l0;
                    uint32_t t121 = F.l1;
                    void * t122 = gm_l13;
                    gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)t122));
                    gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                    gm_b0_1 t125 = gm_f_block_stmts_c2nnk6m((void *)NULL, cx, NULL, t120, t121, t124);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)43ULL));
                    if (!t127) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t128 = GM_LD(gm_b16_8, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l14 = t128;
                    gm_b16_8 t129 = gm_l14;
                    gm_l15 = t129;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t131 = gm_l16;
                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t133 = (t131 < t132);
                            if (!t133) {
                                goto gm_lb17;
                            }
                            {
                                void * t134 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t136 = gm_l16;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l17), (((uint8_t *)t134) + (uintptr_t)t136 * 24), 24);
                                        void * t137 = F.l0;
                                        uint32_t t138 = F.l1;
                                        void * t139 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                        gm_b0_1 t140 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t137, t138, t139);
                                        if (gm_unw.kind) {
                                            goto gm_ll130;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 312, 13);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t141 = gm_l16;
                            uint64_t r142; bool o143 = __builtin_add_overflow(t141, ((uint64_t)1ULL), &r142);
                            uint64_t t144 = r142;
                            gm_l16 = t144;
                        }
                    }
                    goto gm_ls145;
gm_ll130:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb17; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb19; }
                    }
                    goto gm_lad;
gm_ls145:;
gm_lb17:;
                    uint32_t t146 = F.l1;
                    uint64_t t147 = (uint64_t)t146;
                    void * t148 = F.l0;
                    void * t149 = GM_LD(void *, ((uint8_t *)t148));
                    uint64_t t150 = GM_LD(uint64_t, ((((uint8_t *)t149) + 384) + 8));
                    uint8_t t151 = (t147 < t150);
                    if (t151) {
                        void * t152 = F.l0;
                        void * t153 = GM_LD(void *, ((uint8_t *)t152));
                        void * t154 = GM_LD(void *, (((uint8_t *)t153) + 384));
                        uint64_t t155 = GM_LD(uint64_t, ((((uint8_t *)t153) + 384) + 8));
                        uint32_t t156 = F.l1;
                        if ((uintptr_t)t156 >= (uintptr_t)(t155)) gm_trap_index((uintptr_t)t156, t155, gm_srco9vbah234t6e, 313, 65);
                        void * t157 = (void *)(((uint8_t *)t154) + (uintptr_t)t156 * 64);
                        gm_b16_8 t158 = gm_l14;
                        gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&t158));
                        void * t160 = F.l0;
                        void * t161 = (void *)(((uint8_t *)t160) + 208);
                        gm_b0_1 t162 = gm_f_present_only_bindings_ug2i6dq((void *)NULL, cx, NULL, t157, t159, t161);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t163 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t164 = (uint8_t)(t163 == ((uint8_t)46ULL));
                    if (!t164) {
                        goto gm_lb22;
                    }
                    memmove(((uint8_t *)&gm_l18), ((((uint8_t *)t63) + 8) + 8), 32);
                    gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                    gm_l19 = t165;
                    gm_l20 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t167 = gm_l20;
                            uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint8_t t169 = (t167 < t168);
                            if (!t169) {
                                goto gm_lb23;
                            }
                            {
                                void * t170 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint64_t t172 = gm_l20;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t170) + (uintptr_t)t172 * 24), 24);
                                        {
                                            {
                                                uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                uint8_t t174 = (uint8_t)(t173 == ((uint8_t)1ULL));
                                                if (!t174) {
                                                    goto gm_lb29;
                                                }
                                                void * t175 = GM_LD(void *, (((uint8_t *)&gm_l21) + 8));
                                                gm_l22 = t175;
                                                void * t176 = F.l0;
                                                uint32_t t177 = F.l1;
                                                void * t178 = gm_l22;
                                                gm_b0_1 t179 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t176, t177, t178);
                                                if (gm_unw.kind) {
                                                    goto gm_ll166;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                        }
gm_lb28:;
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 316, 13);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t180 = gm_l20;
                            uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                            uint64_t t183 = r181;
                            gm_l20 = t183;
                        }
                    }
                    goto gm_ls184;
gm_ll166:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb23; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb25; }
                    }
                    goto gm_lad;
gm_ls184:;
gm_lb23:;
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t185 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t186 = (uint8_t)(t185 == ((uint8_t)47ULL));
                    if (!t186) {
                        goto gm_lb30;
                    }
                    memmove(((uint8_t *)&F.l23), ((((uint8_t *)t63) + 8) + 8), 40);
                    gm_b16_8 t187 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 8));
                    gm_l24 = t187;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t189 = gm_l25;
                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t191 = (t189 < t190);
                            if (!t191) {
                                goto gm_lb31;
                            }
                            {
                                void * t192 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t194 = gm_l25;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l26), (((uint8_t *)t192) + (uintptr_t)t194 * 24), 24);
                                        {
                                            {
                                                uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                uint8_t t196 = (uint8_t)(t195 == ((uint8_t)1ULL));
                                                if (!t196) {
                                                    goto gm_lb37;
                                                }
                                                void * t197 = GM_LD(void *, (((uint8_t *)&gm_l26) + 8));
                                                gm_l27 = t197;
                                                void * t198 = F.l0;
                                                uint32_t t199 = F.l1;
                                                void * t200 = gm_l27;
                                                gm_b0_1 t201 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t198, t199, t200);
                                                if (gm_unw.kind) {
                                                    goto gm_ll188;
                                                }
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                        }
gm_lb36:;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 321, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t202 = gm_l25;
                            uint64_t r203; bool o204 = __builtin_add_overflow(t202, ((uint64_t)1ULL), &r203);
                            uint64_t t205 = r203;
                            gm_l25 = t205;
                        }
                    }
                    goto gm_ls206;
gm_ll188:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb31; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb33; }
                    }
                    goto gm_lad;
gm_ls206:;
gm_lb31:;
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t207 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t208 = (uint8_t)(t207 == ((uint8_t)40ULL));
                    if (!t208) {
                        goto gm_lb38;
                    }
                    memmove(((uint8_t *)&gm_l28), ((((uint8_t *)t63) + 8) + 8), 24);
                    {
                        {
                            uint8_t t209 = (uint8_t)(((((uint8_t *)&gm_l28) + 8))[4] != 0);
                            if (!t209) {
                                goto gm_lb40;
                            }
                            uint32_t t210 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            gm_l29 = t210;
                            void * t211 = F.l0;
                            void * t212 = (void *)(((uint8_t *)t211) + 152);
                            uint32_t t213 = F.l1;
                            uint32_t t214 = gm_l29;
                            gm_tcc1rq4n1avb2 t215;
                            GM_ST(uint32_t, ((uint8_t *)&t215 + 0), t213);
                            GM_ST(uint32_t, ((uint8_t *)&t215 + 4), t214);
                            gm_b0_1 t216 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t212, t215, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb39;
                        }
gm_lb40:;
                    }
gm_lb39:;
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t217 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t218 = (uint8_t)(t217 == ((uint8_t)42ULL));
                    if (!t218) {
                        goto gm_lb41;
                    }
                    void * t219 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l30 = t219;
                    void * t220 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l31 = t220;
                    uint8_t t221 = GM_LD(uint8_t, (((((uint8_t *)t63) + 8) + 8) + 16));
                    gm_l32 = t221;
                    void * t222 = gm_l30;
                    gm_tqs5p4n2tq19v t223 = gm_f_bool_lit_q44074e(t222);
                    gm_l33 = t223;
                    void * t224 = gm_l31;
                    gm_tqs5p4n2tq19v t225 = gm_f_bool_lit_q44074e(t224);
                    gm_l34 = t225;
                    {
                        {
                            uint8_t t226 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                            if (t226) {
                                goto gm_lb43;
                            }
                            gm_l43 = ((uint8_t)0);
                            goto gm_lb42;
                        }
gm_lb43:;
                        {
                            gm_l43 = ((uint8_t)1);
                            goto gm_lb42;
                        }
gm_lb44:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 329, 17);
                    }
gm_lb42:;
                    uint8_t t227 = gm_l43;
                    {
                        {
                            uint8_t t228 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (t228) {
                                goto gm_lb46;
                            }
                            gm_l44 = ((uint8_t)0);
                            goto gm_lb45;
                        }
gm_lb46:;
                        {
                            gm_l44 = ((uint8_t)1);
                            goto gm_lb45;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 329, 41);
                    }
gm_lb45:;
                    uint8_t t229 = gm_l44;
                    uint8_t t230 = (!(t227 == t229));
                    if (t230) {
                        uint8_t t231 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                        if (t231) {
                            uint8_t t232 = GM_LD(uint8_t, ((uint8_t *)&gm_l33));
                            gm_l35 = t232;
                        } else {
                            uint8_t t233 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (!t233) gm_trap("unwrap of null", gm_srco9vbah234t6e, 330, 30);
                            uint8_t t234 = GM_LD(uint8_t, ((uint8_t *)&gm_l34));
                            gm_l35 = t234;
                        }
                        {
                            {
                                uint8_t t235 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                                if (t235) {
                                    goto gm_lb49;
                                }
                                gm_l45 = ((uint8_t)0);
                                goto gm_lb48;
                            }
gm_lb49:;
                            {
                                gm_l45 = ((uint8_t)1);
                                goto gm_lb48;
                            }
gm_lb50:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 331, 29);
                        }
gm_lb48:;
                        uint8_t t236 = gm_l45;
                        if (t236) {
                            void * t237 = gm_l31;
                            gm_l36 = t237;
                        } else {
                            void * t238 = gm_l30;
                            gm_l36 = t238;
                        }
                        {
                            {
                                {
                                    void * t239 = gm_l4;
                                    void * t240 = gm_l36;
                                    gm_t88rcucg1b7uk t241 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t240));
                                    gm_t53at80pfdus3 t242;
                                    gm_f_kind_jcnt4hm((void *)&t242, t239, GM_CONV(gm_csguankko4lmhd, t241));
                                    uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&t242) + 0));
                                    uint8_t t244 = (uint8_t)((t243 == ((uint8_t)4ULL)));
                                    if (!t244) {
                                        goto gm_lb52;
                                    }
                                }
                                void * t245 = gm_l2;
                                gm_tl874t2atnlh3 t246 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t245) + 72));
                                gm_tl874t2atnlh3 t247 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                uint8_t t248 = (!gm_eqff85ac10o3(((uint8_t *)&t246), ((uint8_t *)&t247)));
                                if (!t248) {
                                    goto gm_lb52;
                                }
                                {
                                    void * t249 = F.l0;
                                    void * t250 = (void *)(((uint8_t *)t249) + 208);
                                    void * t251 = gm_l2;
                                    gm_tl874t2atnlh3 t252 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t251) + 72));
                                    void * t253 = gm_l36;
                                    gm_tl874t2atnlh3 t254 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t253) + 72));
                                    uint8_t t255 = gm_l35;
                                    uint8_t t256 = gm_l32;
                                    uint8_t t257 = (!(t255 == t256));
                                    gm_tt7dbdq4n1egc t258;
                                    GM_ST(uint8_t, (uint8_t *)&t258 + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t258 + 26, 0);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t258 + 0), t252);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t258 + 12), t254);
                                    GM_ST(uint8_t, ((uint8_t *)&t258 + 24), t257);
                                    gm_tgitt824hikn0 t259;
                                    memset(&t259, 0, sizeof t259);
                                    GM_ST(uint8_t, ((uint8_t *)&t259 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_tt7dbdq4n1egc, ((uint8_t *)&t259 + 8), t258);
                                    gm_b0_1 t260 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t250, &t259);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb51;
                            }
gm_lb52:;
                        }
gm_lb51:;
                    } else {
                        void * t261 = F.l0;
                        void * t262 = gm_l30;
                        void * t263 = gm_l31;
                        uint8_t t264 = gm_f_same_value_7pehjnc(t261, t262, t263);
                        if (t264) {
                            void * t265 = F.l0;
                            void * t266 = (void *)(((uint8_t *)t265) + 208);
                            void * t267 = gm_l2;
                            gm_tl874t2atnlh3 t268 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t267) + 72));
                            uint8_t t269 = gm_l32;
                            uint8_t t270 = (uint8_t)!t269;
                            gm_toceffb697p0u t271;
                            GM_ST(uint8_t, (uint8_t *)&t271 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t271 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t271 + 0), t268);
                            GM_ST(uint8_t, ((uint8_t *)&t271 + 12), t270);
                            gm_tgitt824hikn0 t272;
                            memset(&t272, 0, sizeof t272);
                            GM_ST(uint8_t, ((uint8_t *)&t272 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t272 + 8), t271);
                            gm_b0_1 t273 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t266, &t272);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t274 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t275 = (uint8_t)(t274 == ((uint8_t)29ULL));
                    if (!t275) {
                        goto gm_lb53;
                    }
                    gm_ts6oqppjh0ba3 t276 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t63) + 8) + 8));
                    gm_l37 = t276;
                    void * t277 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l38 = t277;
                    void * t278 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 16));
                    gm_l39 = t278;
                    {
                        {
                            gm_ts6oqppjh0ba3 t279 = gm_l37;
                            gm_ts6oqppjh0ba3 t280;
                            GM_ST(uint8_t, (uint8_t *)&t280 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t280 + 0), ((uint8_t)10ULL));
                            gm_ts6oqppjh0ba3 t281;
                            GM_ST(uint8_t, (uint8_t *)&t281 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t281 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t282;
                            GM_ST(uint8_t, (uint8_t *)&t282 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t282 + 0), ((uint8_t)12ULL));
                            gm_ts6oqppjh0ba3 t283;
                            GM_ST(uint8_t, (uint8_t *)&t283 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t283 + 0), ((uint8_t)13ULL));
                            gm_t6htphat2tk14 t284;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t284 + 0), t280);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t284 + 2), t281);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t284 + 4), t282);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t284 + 6), t283);
                            uint8_t t285 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t284) + 0, ((uint8_t *)&t279))) t285 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t284) + 2, ((uint8_t *)&t279))) t285 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t284) + 4, ((uint8_t *)&t279))) t285 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t284) + 6, ((uint8_t *)&t279))) t285 = 1;
                            uint8_t t286 = (uint8_t)(t285);
                            if (!t286) {
                                goto gm_lb55;
                            }
                            void * t287 = F.l0;
                            void * t288 = gm_l38;
                            void * t289 = gm_l39;
                            uint8_t t290 = gm_f_same_value_7pehjnc(t287, t288, t289);
                            if (!t290) {
                                goto gm_lb55;
                            }
                            void * t291 = F.l0;
                            void * t292 = (void *)(((uint8_t *)t291) + 208);
                            void * t293 = gm_l2;
                            gm_tl874t2atnlh3 t294 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t293) + 72));
                            gm_ts6oqppjh0ba3 t295 = gm_l37;
                            gm_ts6oqppjh0ba3 t296;
                            GM_ST(uint8_t, (uint8_t *)&t296 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t297;
                            GM_ST(uint8_t, (uint8_t *)&t297 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t297 + 0), ((uint8_t)13ULL));
                            gm_t9ldr1q5hn9fq t298;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t298 + 0), t296);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t298 + 2), t297);
                            uint8_t t299 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t298) + 0, ((uint8_t *)&t295))) t299 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t298) + 2, ((uint8_t *)&t295))) t299 = 1;
                            uint8_t t300 = (uint8_t)(t299);
                            gm_toceffb697p0u t301;
                            GM_ST(uint8_t, (uint8_t *)&t301 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t301 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t301 + 0), t294);
                            GM_ST(uint8_t, ((uint8_t *)&t301 + 12), t300);
                            gm_tgitt824hikn0 t302;
                            memset(&t302, 0, sizeof t302);
                            GM_ST(uint8_t, ((uint8_t *)&t302 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t302 + 8), t301);
                            gm_b0_1 t303 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t292, &t302);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                    }
gm_lb54:;
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    goto gm_lb1;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 298, 5);
            }
        }
gm_lb1:;
    }
    {
        {
            {
                void * t304 = gm_l2;
                uint8_t t305 = GM_LD(uint8_t, ((((uint8_t *)t304) + 8) + 0));
                uint8_t t306 = (uint8_t)(t305 == ((uint8_t)47ULL));
                if (!t306) {
                    goto gm_lb58;
                }
                memmove(((uint8_t *)&F.l40), ((((uint8_t *)t304) + 8) + 8), 40);
                void * t307 = F.l0;
                uint32_t t308 = F.l1;
                void * t309 = GM_LD(void *, (((uint8_t *)&F.l40) + 24));
                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)t309));
                gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&t310));
                gm_b0_1 t312 = gm_f_block_stmts_c2nnk6m((void *)NULL, cx, NULL, t307, t308, t311);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb57;
            }
gm_lb58:;
        }
gm_lb57:;
        void * t313 = gm_l2;
        gm_closure t314 = ((gm_closure){(void *)gm_f_fn_89mc34p, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t313, t314);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
