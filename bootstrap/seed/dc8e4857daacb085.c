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
typedef struct { void * f0; void * f1; void * f2; void * f3; } gm_tgqj9p927bnhp;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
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
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `ScopeMark`");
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
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgqj9p927bnhp) == 32 && _Alignof(gm_tgqj9p927bnhp) == 8 && offsetof(gm_tgqj9p927bnhp, f0) == 0 && offsetof(gm_tgqj9p927bnhp, f1) == 8 && offsetof(gm_tgqj9p927bnhp, f2) == 16 && offsetof(gm_tgqj9p927bnhp, f3) == 24, "layout of `Captured`");
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
typedef struct { gm_tgqj9p927bnhp f0; uint8_t f1; uint8_t pe[7]; } gm_tsprp1cqsr44h;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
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
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?ScopeMark`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
typedef struct { gm_th2lqbo77pvsc f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tm7a6rksvs6n5;
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_th2lqbo77pvsc f0; void * f1; } gm_tpouv9r7lrri2;
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
_Static_assert(sizeof(gm_tsprp1cqsr44h) == 40 && _Alignof(gm_tsprp1cqsr44h) == 8 && offsetof(gm_tsprp1cqsr44h, f0) == 0 && offsetof(gm_tsprp1cqsr44h, f1) == 32, "layout of `?Captured`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
typedef struct { uint64_t f0; gm_tm7a6rksvs6n5 f1; } gm_t3gcf8sa6b1tu;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; uint8_t f2; uint8_t pe[7]; } gm_t59juu943t8sl;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
_Static_assert(sizeof(gm_t6o9qfcuqmagd) == 32 && _Alignof(gm_t6o9qfcuqmagd) == 8 && offsetof(gm_t6o9qfcuqmagd, f0) == 0 && offsetof(gm_t6o9qfcuqmagd, f1) == 24, "layout of `?Prechecked`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint64_t f0; gm_tcuumjkg5eni6 f1; } gm_tf9j5enq7gf67;
typedef struct { gm_tbci5ospk5nnn f0; uint8_t f1; uint8_t pe[7]; } gm_thrdpodrs8pgt;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tm7a6rksvs6n5) == 48 && _Alignof(gm_tm7a6rksvs6n5) == 8 && offsetof(gm_tm7a6rksvs6n5, f0) == 0 && offsetof(gm_tm7a6rksvs6n5, f1) == 24 && offsetof(gm_tm7a6rksvs6n5, f2) == 32, "layout of `TuplePart`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tpouv9r7lrri2) == 32 && _Alignof(gm_tpouv9r7lrri2) == 8 && offsetof(gm_tpouv9r7lrri2, f0) == 0 && offsetof(gm_tpouv9r7lrri2, f1) == 24, "layout of `SpreadPart`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_t3gcf8sa6b1tu) == 56 && _Alignof(gm_t3gcf8sa6b1tu) == 8 && offsetof(gm_t3gcf8sa6b1tu, f0) == 0 && offsetof(gm_t3gcf8sa6b1tu, f1) == 8, "layout of `(usize, TuplePart)`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t59juu943t8sl) == 104 && _Alignof(gm_t59juu943t8sl) == 8 && offsetof(gm_t59juu943t8sl, f0) == 0 && offsetof(gm_t59juu943t8sl, f1) == 48 && offsetof(gm_t59juu943t8sl, f2) == 96, "layout of `(lo: Int, hi: Int, inclusive: bool)`");
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; void * v1; gm_t59juu943t8sl v2; void * v3; void * v4; void * v5; gm_ttggq7ng4kp3p v6; gm_b16_8 v7; gm_b16_8 v8; } f1; } gm_tb38v5s9j1r32;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tf9j5enq7gf67) == 80 && _Alignof(gm_tf9j5enq7gf67) == 8 && offsetof(gm_tf9j5enq7gf67, f0) == 0 && offsetof(gm_tf9j5enq7gf67, f1) == 8, "layout of `(usize, IfBranch)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_thrdpodrs8pgt) == 56 && _Alignof(gm_thrdpodrs8pgt) == 8 && offsetof(gm_thrdpodrs8pgt, f0) == 0 && offsetof(gm_thrdpodrs8pgt, f1) == 48, "layout of `?Int`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tkhefsnf04npe v0; gm_ts78ca2amthgu v1; uint8_t v2; } f1; } gm_t8nnd8bi0pgta;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
_Static_assert(sizeof(gm_tb38v5s9j1r32) == 112 && _Alignof(gm_tb38v5s9j1r32) == 8 && offsetof(gm_tb38v5s9j1r32, f0) == 0 && offsetof(gm_tb38v5s9j1r32, f1) == 8, "layout of `PatKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tb38v5s9j1r32 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tc9qv69frb08e;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_tkhefsnf04npe v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_tnqghfp6gtesi;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { gm_ta6d02vm4prht f0; uint32_t f1; uint8_t pe[4]; } gm_t4j6lt2cmq7hq;
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t1s75i08qtptd f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_t73fjcitlc1g0;
_Static_assert(sizeof(gm_t8nnd8bi0pgta) == 112 && _Alignof(gm_t8nnd8bi0pgta) == 8 && offsetof(gm_t8nnd8bi0pgta, f0) == 0 && offsetof(gm_t8nnd8bi0pgta, f1) == 8, "layout of `LocalConstKind`");
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
_Static_assert(sizeof(gm_tc9qv69frb08e) == 136 && _Alignof(gm_tc9qv69frb08e) == 8 && offsetof(gm_tc9qv69frb08e, f0) == 0 && offsetof(gm_tc9qv69frb08e, f1) == 8 && offsetof(gm_tc9qv69frb08e, f2) == 120, "layout of `Pat`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tnqghfp6gtesi) == 112 && _Alignof(gm_tnqghfp6gtesi) == 8 && offsetof(gm_tnqghfp6gtesi, f0) == 0 && offsetof(gm_tnqghfp6gtesi, f1) == 8, "layout of `DeclValue`");
typedef struct { gm_b16_8 f0; gm_t8nnd8bi0pgta f1; } gm_toaan3pr4sgk3;
_Static_assert(sizeof(gm_t4j6lt2cmq7hq) == 120 && _Alignof(gm_t4j6lt2cmq7hq) == 8 && offsetof(gm_t4j6lt2cmq7hq, f0) == 0 && offsetof(gm_t4j6lt2cmq7hq, f1) == 112, "layout of `(binding: LocalBinding, depth: u32)`");
_Static_assert(sizeof(gm_t73fjcitlc1g0) == 144 && _Alignof(gm_t73fjcitlc1g0) == 8 && offsetof(gm_t73fjcitlc1g0, f0) == 0 && offsetof(gm_t73fjcitlc1g0, f1) == 40 && offsetof(gm_t73fjcitlc1g0, f2) == 136, "layout of `TupleElem`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
typedef struct { gm_toaan3pr4sgk3 f0; uint8_t f1; uint8_t pe[7]; } gm_t98r5jebsjs4m;
typedef struct { uint64_t f0; gm_t73fjcitlc1g0 f1; } gm_tc8prftqfklfn;
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_toaan3pr4sgk3) == 128 && _Alignof(gm_toaan3pr4sgk3) == 8 && offsetof(gm_toaan3pr4sgk3, f0) == 0 && offsetof(gm_toaan3pr4sgk3, f1) == 16, "layout of `LocalConst`");
typedef struct { gm_t4j6lt2cmq7hq f0; uint8_t f1; uint8_t pe[7]; } gm_ts06rfofvi8k9;
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
_Static_assert(sizeof(gm_t98r5jebsjs4m) == 136 && _Alignof(gm_t98r5jebsjs4m) == 8 && offsetof(gm_t98r5jebsjs4m, f0) == 0 && offsetof(gm_t98r5jebsjs4m, f1) == 128, "layout of `?LocalConst`");
_Static_assert(sizeof(gm_tc8prftqfklfn) == 152 && _Alignof(gm_tc8prftqfklfn) == 8 && offsetof(gm_tc8prftqfklfn, f0) == 0 && offsetof(gm_tc8prftqfklfn, f1) == 8, "layout of `(usize, TupleElem)`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_ts06rfofvi8k9) == 128 && _Alignof(gm_ts06rfofvi8k9) == 8 && offsetof(gm_ts06rfofvi8k9, f0) == 0 && offsetof(gm_ts06rfofvi8k9, f1) == 120, "layout of `?(binding: LocalBinding, depth: u32)`");
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_array_elem_join_clnoo81 {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_auto_deref_vdb1hdn {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_coerce_element_9ue7d7u {
    gm_frame h;
    void * ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_decl_expr_lv2h8vf {
    gm_frame h;
    gm_tkhefsnf04npe l7; /* v */
    void * ret;
};
struct gm_fr_depth_fr7pn6n {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_deref_expr_resldhc {
    gm_frame h;
    void * ret;
};
struct gm_fr_else_expr_5lgn2qp {
    gm_frame h;
    gm_t1s75i08qtptd l2; /* capture */
    void * ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_3v2gjd4_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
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
struct gm_fr_empty_slice_fa4sjvq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fv6i5s8 {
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
struct gm_fr_empty_slice_l8m0eod {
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
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_allowed_d841u9b {
    gm_frame h;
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
struct gm_fr_expr_kind_text_6rlftr8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_expr_vmp704u {
    gm_frame h;
    gm_tjmgfr376jbv2 l25; /* x */
    gm_t79rbdv4rafe5 l41; /* b */
    gm_tchr52g0ema53 l43; /* b */
    gm_tet9guhev5r4u l54; /* i */
    void * ret;
};
struct gm_fr_fn_ref_aqs2fl4 {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_1p8frtu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_32r56ja {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_34922oh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_54ifjd1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6nmb1bf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6ovegdr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9hpfisf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aovijlt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aqpcar1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c0n18m1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c8qq9n9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ducddq0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dukk0t3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eadlofj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_io9sb4j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r6aoskm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r8e1h45 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t4rjetu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ta7nl7k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vau3iu8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* i */
    gm_tngtuiuskn938 ret;
};
struct gm_fr_has_eq_iba53hs {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* seen */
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
struct gm_fr_hoist_prefix_r1mevpl {
    gm_frame h;
    void * ret;
};
struct gm_fr_if_expr_tiak47t {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* conds */
    gm_trqfvmjtt4sij l7; /* thens */
    gm_tsprp1cqsr44h l8; /* captured */
    gm_tcuumjkg5eni6 l13; /* br */
    gm_tchftectkig9o l16; /* pat */
    gm_trqfvmjtt4sij l27; /* stmts */
    gm_t79rbdv4rafe5 l31; /* b */
    gm_trqfvmjtt4sij l34; /* branches */
    gm_trqfvmjtt4sij l53; /* arms */
    void * ret;
};
struct gm_fr_index_of_part_7kb7erm {
    gm_frame h;
    gm_tm7a6rksvs6n5 l5; /* p */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_index_uh6hfri {
    gm_frame h;
    void * ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_branch_anseitf {
    gm_frame h;
    void * ret;
};
struct gm_fr_join_type_cck70vp {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* live */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_len_value_t6b3fd0 {
    gm_frame h;
    gm_tbci5ospk5nnn l7; /* n */
    void * ret;
};
struct gm_fr_list_58nr42v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5kthfl8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6oos54v {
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
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s1kpkpr {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uahmact {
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
struct gm_fr_many_ptr_l4v11f8 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_mentions_error_37knu7r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_tmun1frmr8p8u l1; /* kind */
    void * ret;
};
struct gm_fr_mk_pat_hr2l6c4 {
    gm_frame h;
    gm_tb38v5s9j1r32 l1; /* kind */
    void * ret;
};
struct gm_fr_name_blqdq2r {
    gm_frame h;
    gm_t4j6lt2cmq7hq l4; /* found */
    gm_tmb01slovb6mb l6; /* local */
    gm_tkhefsnf04npe l9; /* v */
    gm_ts78ca2amthgu l10; /* c */
    gm_toaan3pr4sgk3 l13; /* c */
    gm_tkhefsnf04npe l14; /* v */
    gm_ts78ca2amthgu l15; /* k */
    gm_t4gut2c9fj1kt l17; /* d */
    void * ret;
};
struct gm_fr_named_fn_value_b79g18s {
    gm_frame h;
    void * ret;
};
struct gm_fr_never_ty_b949mgo {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_null_value_ruu6332 {
    gm_frame h;
    void * ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_optional_rh6okj3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_param_kind_a0aikmb {
    gm_frame h;
    gm_tnnjeerolos0a ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_pop_dt2bd2s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_pop_scope_g5j7o4e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_suovrtr {
    gm_frame h;
    gm_td8hfgklo8dil ret;
};
struct gm_fr_prefix_on_call_f7od3q2 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_1voul2a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_9a0n4ld {
    gm_frame h;
    gm_tm7a6rksvs6n5 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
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
struct gm_fr_push_jis5lhu {
    gm_frame h;
    gm_tghiimnea794m l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_pf02nv6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_recursive_without_ret_48l31rm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_021udu6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_08uc6h5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_52486fh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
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
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reject_second_class_c561fm5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_resolve_ty_uk6c1lp {
    gm_frame h;
    gm_tet9guhev5r4u l2; /* i */
    gm_t5si4verbkncp l4; /* x */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_restore_scope_edqq1v8 {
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
struct gm_fr_spread_tuple_6180uqs {
    gm_frame h;
    gm_trqfvmjtt4sij l10; /* stmts */
    gm_trqfvmjtt4sij l11; /* parts */
    gm_trqfvmjtt4sij l12; /* spread */
    gm_t73fjcitlc1g0 l15; /* el */
    gm_tm7a6rksvs6n5 l34; /* p */
    gm_tm7a6rksvs6n5 l39; /* p */
    gm_trqfvmjtt4sij l40; /* values */
    gm_trqfvmjtt4sij l41; /* ts */
    gm_trqfvmjtt4sij l42; /* names */
    gm_tm7a6rksvs6n5 l46; /* p */
    void * ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_struct_literal_t1i9e66 {
    gm_frame h;
    gm_t73fjcitlc1g0 l4; /* el */
    uint8_t ret;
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
struct gm_fr_truncate_ua7l21h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tuple_field_dmnnit2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_tuple_qkn0cor {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* args */
    gm_t73fjcitlc1g0 l14; /* el */
    gm_t7gks08e82ne4 l16; /* kind */
    gm_t73fjcitlc1g0 l23; /* el */
    gm_trqfvmjtt4sij l24; /* vals */
    gm_t73fjcitlc1g0 l28; /* el */
    gm_trqfvmjtt4sij l32; /* names */
    gm_t73fjcitlc1g0 l36; /* el */
    gm_trqfvmjtt4sij l38; /* ts */
    gm_th7vjdre624ls l41; /* v */
    void * ret;
};
struct gm_fr_type_is_683ln2e {
    gm_frame h;
    void * ret;
};
struct gm_fr_type_operand_ta2mhln {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ohk62mc {
    gm_frame h;
    void * ret;
};
struct gm_fr_unsupported_r3r7qdh {
    gm_frame h;
    void * ret;
};
struct gm_fr_unsupported_t7lgvp9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_untyped_float_m6lbr0g {
    gm_frame h;
    gm_tngtuiuskn938 l0; /* r */
    gm_tmun1frmr8p8u ret;
};
struct gm_fr_untyped_literal_pfu1ft4 {
    gm_frame h;
    gm_tbci5ospk5nnn l4; /* i */
    gm_tngtuiuskn938 l5; /* r */
    void * ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_value_param_ty_qrv22u4 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_zero_9r6o7sj {
    gm_frame h;
    gm_tngtuiuskn938 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_and_expr_4slhu5g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_array_elem_join_clnoo81(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_array_type_construction_vgjg706(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_auto_deref_vdb1hdn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_binary_op_7ocdl4v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_binding_cond_v86td9t(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_break_expr_l653dlv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_call_l10ebge(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_deprecated_j3dq26t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_coerce_element_9ue7d7u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_cond_99ajlhk(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_construct_optional_cffo1ol(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_construction_call_ktqtrpo(void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_construction_elem_type_qm1ncub(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_continue_expr_53f04kf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_conversion_2qjq323(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_decl_expr_lv2h8vf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint8_t gm_f_denotes_type_jgfet92(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_depth_fr7pn6n(void * a0);
__attribute__((aligned(4))) void * gm_f_deref_expr_resldhc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_elements_tuple_gdm5n6q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_else_after_error_349u6it(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_else_checked_gc4bp0b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3, void * a4, gm_tkn42u7na3t81 a5, gm_tl874t2atnlh3 a6);
inline __attribute__((aligned(4))) void * gm_f_else_expr_5lgn2qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_b8btuen(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_l8m0eod(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_expr_kind_text_6rlftr8(void * a0);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_field_jlden9b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_fn_literal_fiu78lb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_fn_ref_aqs2fl4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_fn_ty_qaih7ts(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1p8frtu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32r56ja(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_34922oh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_54ifjd1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb1bf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ovegdr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aovijlt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aqpcar1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0n18m1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c8qq9n9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ducddq0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dukk0t3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eadlofj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_io9sb4j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r6aoskm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r8e1h45(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4rjetu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ta7nl7k(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vau3iu8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void * gm_f_generic_fn_from_expected_ok2k7go(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_handler_literal_avosuha(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) uint8_t gm_f_has_eq_iba53hs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_has_eq_in_5a59avv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_has_spread_bndtpd6(gm_b16_8 a0);
inline __attribute__((aligned(4))) void * gm_f_hoist_prefix_r1mevpl(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_hoists_13k2a2s(void * a0);
__attribute__((aligned(4))) void * gm_f_if_expr_tiak47t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_o9r57ha(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_part_7kb7erm(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_index_uh6hfri(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_index_value_ufcur8j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_intrinsic_usmsf3f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_builtin_type_name_v5ttoka(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_positional_array_6sufsk8(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_join_branch_anseitf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_type_cck70vp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_key_int_pqscuvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_len_value_t6b3fd0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kthfl8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6oos54v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uahmact(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_local_at_p388mm4(void *gm_out, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_local_const_idpokjh(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_local_fn_aji8qnd(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lookup_local_at_ntm4scs(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_many_ptr_l4v11f8(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_match_expr_npcoo60(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_name_blqdq2r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_named_fn_value_b79g18s(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_never_ty_b949mgo(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_u1gvj7k(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_new_var_up2m1nq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_note_capture_0p0af7r(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_char_u3pd81h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_local_use_h4lf1jh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_null_value_ruu6332(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_tnnjeerolos0a gm_f_param_kind_a0aikmb(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_prefix_on_call_f7od3q2(void * a0);
__attribute__((aligned(4))) void * gm_f_prefix_operand_3n5jchh(void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1voul2a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9a0n4ld(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_push_down_hge098p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void * gm_f_range_value_b02g2v9(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_effects_0eel5vu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_recursive_without_ret_48l31rm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_021udu6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_52486fh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint8_t gm_f_reject_second_class_c561fm5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_type_jjodbei(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_resume_expr_l33thg3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_return_expr_0qs023i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_shallow_8ur803a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_slice_expr_iamf9el(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_spread_parts_e62q2l2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_spread_tuple_6180uqs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_strip_wrappers_e5thpib(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_struct_literal_t1i9e66(gm_b16_8 a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_suffix_type_icfvn23(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_sys_set_pqe8mto(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_ua7l21h(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) void * gm_f_tuple_field_dmnnit2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_tuple_qkn0cor(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_type_is_683ln2e(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_type_operand_ta2mhln(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_param_3av4r8i(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_unary_asf0eot(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unknown_name_dmegum5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void * gm_f_untyped_literal_pfu1ft4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_unwrap_ovlpn3r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_value_param_tof1h6t(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_value_param_ty_qrv22u4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_vector_construction_fhm2mm5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_with_expr_vi78dtj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void gm_f_zero_9r6o7sj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern uint8_t gm_c3t36dlh4g5[16] __attribute__((aligned(8)));
extern uint8_t gm_k16cm0fk4h4[40] __attribute__((aligned(8)));
extern uint8_t gm_kn1k0rc59ml[40] __attribute__((aligned(8)));
extern uint8_t gm_ko6tptoincd[40] __attribute__((aligned(8)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s01kpv06m7g4n[66];
extern const uint8_t gm_s1h3hvq26g2dl[47];
extern const uint8_t gm_s1h9rpfuhvh29[60];
extern const uint8_t gm_s2esennel4fsa[38];
extern const uint8_t gm_s2r7keqsravo0[6];
extern const uint8_t gm_s3231a310mran[10];
extern const uint8_t gm_s4srjt2tusqhn[30];
extern const uint8_t gm_s58usb8pf0g96[41];
extern const uint8_t gm_s68lv7o2uide3[61];
extern const uint8_t gm_s6hgf366ivqrg[34];
extern const uint8_t gm_s6j4ug98j8dce[39];
extern const uint8_t gm_s6tc15kuvnm0c[26];
extern const uint8_t gm_s759q7smc97t0[75];
extern const uint8_t gm_s7qbqthgde8lk[29];
extern const uint8_t gm_s8952afsouaih[21];
extern const uint8_t gm_s9ur7sj9r0g63[7];
extern const uint8_t gm_safll42cn0mu7[31];
extern const uint8_t gm_safvj03783ie0[65];
extern const uint8_t gm_sakto9q5516h3[50];
extern const uint8_t gm_scviua4g9o7rp[62];
extern const uint8_t gm_sdf1o8jga4hc6[38];
extern const uint8_t gm_sdnh9sm5pppq1[40];
extern const uint8_t gm_seplhq3i7l38b[195];
extern const uint8_t gm_serasf77ce9g3[52];
extern const uint8_t gm_sf9jhv1caf29e[73];
extern const uint8_t gm_sfpopfqbubj89[35];
extern const uint8_t gm_sg4pgef1hupjq[45];
extern const uint8_t gm_sgfmudgd82uhr[24];
extern const uint8_t gm_sguqrpr7akp41[28];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_sinmpfqtbo9in[5];
extern const uint8_t gm_sj4o6222mnbmq[16];
extern const uint8_t gm_sj90kfpommb4k[44];
extern const uint8_t gm_sk531tvbsm11t[44];
extern const uint8_t gm_skmg81d57fq1r[31];
extern const uint8_t gm_slbgk65sat4bm[8];
extern const uint8_t gm_sll03ulrg0frn[81];
extern const uint8_t gm_sncbtqrmp1734[14];
extern const uint8_t gm_so4gnucc3fl4v[7];
extern const uint8_t gm_sp20j6iut3lpp[94];
extern const uint8_t gm_sra3ncr12fqek[56];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src276s8986o4r3[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srch2l5nl06vsci[];
extern const char gm_srckg5f2c0p31ur[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ss4rn3b9npsij[14];
extern const uint8_t gm_ss7dlauv50bt8[81];
extern const uint8_t gm_ssfg7m66qbmvk[65];
extern const gm_tmpl gm_tpl005eoei82778;
extern const gm_tmpl gm_tpl48l20a2sm5r0;
extern const gm_tmpl gm_tpl4j60geuv9mvj;
extern const gm_tmpl gm_tpl5cnv021ebod7;
extern const gm_tmpl gm_tplcq107msa8ktd;
extern const gm_tmpl gm_tple23ed5kepfqi;
extern const gm_tmpl gm_tplgqohfqetaph7;
extern const gm_tmpl gm_tplk13976gpibvh;
extern const gm_tmpl gm_tplk5o80h990o81;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tpllovel7a2ips1;
extern const gm_tmpl gm_tplm2m182mt5ljj;
extern const gm_tmpl gm_tplolnkad3lslng;
extern const gm_tmpl gm_tplq22c8v3q90vp;
extern const gm_tmpl gm_tplrsj391bsgr1p;
extern const gm_tmpl gm_tplsrr43aau9tgs;
extern const gm_tmpl gm_tplt2babpet96ij;
extern const gm_tmpl gm_tplt8hcvvk31bg7;
extern const gm_tmpl gm_tplts1d4nefj5gf;
extern const gm_tmpl gm_tplu65cpe6nhlbb;
extern const gm_tmpl gm_tplv3jh8gpmh6o5;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b) {
    if (a[16] != b[16]) return false;
    return !a[16] || gm_eq0iqiubfm7e(a, b);
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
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
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 840) + 8));
    if (!((uint64_t)(t3) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src276s8986o4r3, 554, 40);
    uint32_t t4 = (uint32_t)t3;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_else_expr_5lgn2qp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tkn42u7na3t81 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_else_expr_5lgn2qp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* lhs */
    void * gm_l3; /* rhs */
    gm_tkn42u7na3t81 gm_l4; /* expect */
    gm_tl874t2atnlh3 gm_l5; /* span */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = gm_l1;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l1;
    void * t8 = gm_l3;
    gm_tkn42u7na3t81 t9 = gm_l4;
    gm_tl874t2atnlh3 t10 = gm_l5;
    void * t11 = gm_f_else_checked_gc4bp0b((void *)NULL, cx, NULL, t2, t6, t7, &(*(gm_t1s75i08qtptd *)((uint8_t *)a2)), t8, t9, t10);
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
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fa4sjvq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 152)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fv6i5s8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_l8m0eod(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_l8m0eod F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1p8frtu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1p8frtu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdnh9sm5pppq1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tple23ed5kepfqi), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32r56ja(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_32r56ja F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s68lv7o2uide3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl005eoei82778), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_34922oh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_34922oh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s58usb8pf0g96));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq22c8v3q90vp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_54ifjd1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_54ifjd1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_seplhq3i7l38b));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(194));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllovel7a2ips1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb1bf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6nmb1bf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6hgf366ivqrg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5cnv021ebod7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ovegdr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6ovegdr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf9jhv1caf29e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(72));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrsj391bsgr1p), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9hpfisf(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9hpfisf F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scviua4g9o7rp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt8hcvvk31bg7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aovijlt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_aovijlt F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg4pgef1hupjq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu65cpe6nhlbb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aqpcar1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_aqpcar1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1h9rpfuhvh29));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcq107msa8ktd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c0n18m1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c0n18m1 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sguqrpr7akp41));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_dq6oc41((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplts1d4nefj5gf), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c8qq9n9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_c8qq9n9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss7dlauv50bt8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm2m182mt5ljj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ducddq0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ducddq0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sakto9q5516h3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt2babpet96ij), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dukk0t3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dukk0t3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdf1o8jga4hc6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4j60geuv9mvj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eadlofj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eadlofj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1h3hvq26g2dl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplv3jh8gpmh6o5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_io9sb4j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_io9sb4j F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sll03ulrg0frn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplolnkad3lslng), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r6aoskm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r6aoskm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj90kfpommb4k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsrr43aau9tgs), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r8e1h45(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r8e1h45 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2esennel4fsa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk5o80h990o81), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4rjetu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_t4rjetu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp20j6iut3lpp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(93));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl48l20a2sm5r0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ta7nl7k(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ta7nl7k F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skmg81d57fq1r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk13976gpibvh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vau3iu8(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vau3iu8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7qbqthgde8lk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgqohfqetaph7), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_eq_iba53hs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_has_eq_iba53hs F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_nof7vfj((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    void * t5 = (void *)((uint8_t *)&F.l2);
    uint8_t t6 = gm_f_has_eq_in_5a59avv((void *)NULL, cx, NULL, t3, t4, t5);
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
inline __attribute__((aligned(4))) void * gm_f_hoist_prefix_r1mevpl(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_hoist_prefix_r1mevpl F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = gm_f_hoists_13k2a2s(t2);
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t5 = gm_l0;
    void * t6 = gm_l0;
    void * t7 = gm_f_prefix_operand_3n5jchh(t6);
    void * t8 = gm_f_push_down_hge098p((void *)NULL, cx, NULL, t5, t7);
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
inline __attribute__((aligned(4))) void * gm_f_index_uh6hfri(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_index_uh6hfri F;
    void * gm_l0; /* cx */
    void * gm_l1; /* base */
    void * gm_l2; /* i */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* b */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_tkn42u7na3t81 t4;
    memset(&t4, 0, sizeof t4);
    void * t5 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t5;
    void * t6 = gm_l0;
    void * t7 = gm_l4;
    void * t8 = gm_l2;
    gm_tl874t2atnlh3 t9 = gm_l3;
    void * t10 = gm_f_index_value_ufcur8j((void *)NULL, cx, NULL, t6, t7, t8, t9);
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
inline __attribute__((aligned(4))) void * gm_f_join_branch_anseitf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_join_branch_anseitf F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 214u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_l2;
        gm_t53at80pfdus3 t6;
        gm_f_kind_jcnt4hm((void *)&t6, t4, GM_CONV(gm_csguankko4lmhd, t5));
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t8 = (uint8_t)((t7 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t9;
        memset(&t9, 0, sizeof t9);
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)5ULL));
        if (t8) {
            void * t10 = gm_l1;
            F.ret = t10;
            goto gm_fret;
        }
    }
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_t88rcucg1b7uk t13 = gm_l2;
    void * t14 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t11, t12, t13);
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
inline __attribute__((aligned(4))) void gm_f_list_6oos54v(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6oos54v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fa4sjvq();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
inline __attribute__((aligned(4))) void gm_f_list_uahmact(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uahmact F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_l8m0eod();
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_many_ptr_l4v11f8(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_many_ptr_l4v11f8 F;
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
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)9ULL));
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
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_mk_pat_hr2l6c4 F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_tb38v5s9j1r32 t4 = GM_LD(gm_tb38v5s9j1r32, ((uint8_t *)&F.l1));
    gm_tc9qv69frb08e t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 132, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tb38v5s9j1r32, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 120), t3);
    void * t6 = gm_f_new_1b2khgi((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k16cm0fk4h4)));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_optional_rh6okj3 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* inner */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t53at80pfdus3 t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)13ULL));
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t4 + 8), t3);
    gm_t88rcucg1b7uk t5 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t4);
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 1168));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1168) + 8));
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
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
    uint64_t t13 = r11;
    if ((uintptr_t)t13 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t13, t9, gm_srcrgc9bkquf6nr, 152, 10);
    uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t13 * 4));
    gm_l2 = t14;
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_sub_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 153, 26);
    uint64_t t22 = r20;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t18) gm_trap_slice(t23, t24, t18, gm_srcrgc9bkquf6nr, 153, 15);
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 152, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 40), 40);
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
    void * t5 = (void *)(((uint8_t *)t4) + 400);
    gm_tqetrgo0q24b5 t6;
    gm_f_pop_dt2bd2s((void *)&t6, t5);
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 880);
    gm_t9805qtonbsag t9 = gm_f_pop_570g79n(t8);
    {
        {
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 920);
                gm_f_pop_suovrtr((void *)&gm_l2, t11);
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
                void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_suovrtr F;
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
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 152, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 152, 10);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t12 * 32), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1voul2a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_1voul2a F;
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
        gm_b16_8 t9 = gm_f_empty_slice_l8m0eod();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_021udu6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_jis5lhu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fa4sjvq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_08uc6h5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 152), ((uint8_t *)&F.l1), 152);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 152)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_pf02nv6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5719f1b((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_recursive_without_ret_48l31rm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_recursive_without_ret_48l31rm F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_b16_8 t4 = gm_l1;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_c8qq9n9((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_b0_1 t8 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t2, t3, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_021udu6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_021udu6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_08uc6h5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)152ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5719f1b F;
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
    void * t3 = (void *)(((uint8_t *)t2) + 1648);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1688);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1768);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1728);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
inline __attribute__((aligned(4))) void gm_f_truncate_ua7l21h(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_ua7l21h F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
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
inline __attribute__((aligned(4))) uint8_t gm_f_type_operand_ta2mhln(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_type_operand_ta2mhln F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_b16_8 gm_l2; /* elems */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)10ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((((uint8_t *)t4) + 8) + 8));
            gm_l2 = t7;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
            if (!t9) {
                goto gm_lb2;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t10 = gm_l0;
    void * t11 = gm_l1;
    uint8_t t12 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t10, t11);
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_unsupported_t7lgvp9((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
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
inline __attribute__((aligned(4))) void gm_f_untyped_float_m6lbr0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_untyped_float_m6lbr0g F;
    GM_STACK_CHECK(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_u1gvj7k((void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ko6tptoincd)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_tmun1frmr8p8u *)gm_out), 0, sizeof (*(gm_tmun1frmr8p8u *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmun1frmr8p8u *)gm_out) + 0), ((uint8_t)2ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_tmun1frmr8p8u *)gm_out) + 8), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_9r6o7sj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_9r6o7sj F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_zero_s25l990((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_from_int_ofjuoqh((void *)&(*(gm_tngtuiuskn938 *)gm_out), (void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_array_elem_join_clnoo81(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_array_elem_join_clnoo81 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* types */
    void * gm_l2; /* tys */
    gm_tkn42u7na3t81 gm_l3; /* elem */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l6; /* t0 */
    gm_t88rcucg1b7uk gm_l7; /* t */
    gm_t88rcucg1b7uk gm_l8; /* e */
    gm_t88rcucg1b7uk gm_l9; /* p */
    GM_STACK_CHECK(&F, 406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t53at80pfdus3 gm_l10;
    uint8_t gm_l11;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    gm_l2 = t13;
    gm_tkn42u7na3t81 t14;
    memset(&t14, 0, sizeof t14);
    gm_l3 = t14;
    gm_b16_8 t15 = gm_l1;
    gm_l4 = t15;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l5;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t21 = gm_l5;
                {
                    {
                        gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t19) + (uintptr_t)t21 * 4));
                        gm_l6 = t22;
                        void * t23 = gm_l0;
                        void * t24 = (void *)(((uint8_t *)t23) + 440);
                        void * t25 = gm_l0;
                        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
                        gm_t88rcucg1b7uk t27 = gm_l6;
                        gm_t88rcucg1b7uk t28 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t27);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l7 = t28;
                        {
                            {
                                void * t29 = gm_l2;
                                gm_t88rcucg1b7uk t30 = gm_l7;
                                gm_f_kind_jcnt4hm((void *)&gm_l10, t29, GM_CONV(gm_csguankko4lmhd, t30));
                                uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                                uint8_t t32 = (uint8_t)(t31 == ((uint8_t)11ULL));
                                if (!t32) {
                                    goto gm_lb7;
                                }
                                gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l10) + 8) + 8));
                                gm_l8 = t33;
                                void * t34 = gm_l2;
                                gm_t88rcucg1b7uk t35 = gm_l7;
                                uint8_t t36 = gm_f_has_infer_3o82a0b(t34, GM_CONV(gm_csguankko4lmhd, t35));
                                if (t36) {
                                    gm_l11 = ((uint8_t)1);
                                } else {
                                    void * t37 = gm_l2;
                                    gm_t88rcucg1b7uk t38 = gm_l7;
                                    uint8_t t39 = gm_f_is_positional_array_6sufsk8(t37, GM_CONV(gm_csguankko4lmhd, t38));
                                    uint8_t t40 = (uint8_t)!t39;
                                    gm_l11 = t40;
                                }
                                uint8_t t41 = gm_l11;
                                if (t41) {
                                    gm_tkn42u7na3t81 t42;
                                    memset(&t42, 0, sizeof t42);
                                    F.ret = t42;
                                    goto gm_fret;
                                }
                                {
                                    {
                                        uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                                        if (!t43) {
                                            goto gm_lb9;
                                        }
                                        gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
                                        gm_l9 = t44;
                                        gm_t88rcucg1b7uk t45 = gm_l9;
                                        gm_t88rcucg1b7uk t46 = gm_l8;
                                        uint8_t t47 = (!gm_eq9m6mvtmgde(((uint8_t *)&t45), ((uint8_t *)&t46)));
                                        if (!t47) {
                                            goto gm_lb9;
                                        }
                                        gm_tkn42u7na3t81 t48;
                                        memset(&t48, 0, sizeof t48);
                                        F.ret = t48;
                                        goto gm_fret;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                gm_t88rcucg1b7uk t49 = gm_l8;
                                gm_tkn42u7na3t81 t50;
                                GM_ST(uint8_t, (uint8_t *)&t50 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t50 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t50), t49);
                                ((uint8_t *)&t50)[4] = 1;
                                gm_l3 = t50;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_tkn42u7na3t81 t51;
                            memset(&t51, 0, sizeof t51);
                            F.ret = t51;
                            goto gm_fret;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 737, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t52 = gm_l5;
            uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)1ULL), &r53);
            uint64_t t55 = r53;
            gm_l5 = t55;
        }
    }
gm_lb1:;
    gm_tkn42u7na3t81 t56 = gm_l3;
    F.ret = t56;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_auto_deref_vdb1hdn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_auto_deref_vdb1hdn F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    GM_STACK_CHECK(&F, 290u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t53at80pfdus3 gm_l3;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                void * t7 = gm_l0;
                void * t8 = (void *)(((uint8_t *)t7) + 440);
                void * t9 = gm_l0;
                void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
                void * t11 = (void *)(((uint8_t *)t10) + 8);
                void * t12 = gm_l1;
                gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
                gm_t88rcucg1b7uk t14 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t8, t11, t13);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_kind_jcnt4hm((void *)&gm_l3, t6, GM_CONV(gm_csguankko4lmhd, t14));
            }
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)8ULL));
            if (!t16) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l3) + 8) + 4));
            gm_l2 = t17;
            {
                gm_t88rcucg1b7uk t18 = gm_l2;
                void * t19 = gm_l1;
                void * t20 = gm_l1;
                gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
                gm_tmun1frmr8p8u t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)17ULL));
                GM_ST(void *, ((uint8_t *)&t22 + 8), t19);
                void * t23 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t18, &t22, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t23;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t24 = gm_l1;
    F.ret = t24;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_coerce_element_9ue7d7u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2) {
    struct gm_fr_coerce_element_9ue7d7u F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_tkn42u7na3t81 gm_l2; /* exp */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* x */
    gm_t88rcucg1b7uk gm_l5; /* et */
    gm_t88rcucg1b7uk gm_l6; /* vt */
    GM_STACK_CHECK(&F, 384u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_t53at80pfdus3 gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 384));
    void * t12 = (void *)(((uint8_t *)t11) + 8);
    gm_l3 = t12;
    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
    if (t13) {
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
        gm_l4 = t14;
    } else {
        void * t15 = gm_l1;
        F.ret = t15;
        goto gm_fret;
    }
    void * t16 = gm_l0;
    void * t17 = (void *)(((uint8_t *)t16) + 440);
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
    gm_t88rcucg1b7uk t20 = gm_l4;
    gm_t88rcucg1b7uk t21 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t17, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t21;
    void * t22 = gm_l3;
    gm_t88rcucg1b7uk t23 = gm_l5;
    uint8_t t24 = gm_f_has_infer_3o82a0b(t22, GM_CONV(gm_csguankko4lmhd, t23));
    if (t24) {
        void * t25 = gm_l1;
        F.ret = t25;
        goto gm_fret;
    }
    void * t26 = gm_l0;
    void * t27 = (void *)(((uint8_t *)t26) + 440);
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 384));
    void * t30 = gm_l1;
    gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t30));
    gm_t88rcucg1b7uk t32 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t27, t29, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t32;
    {
        {
            gm_t88rcucg1b7uk t33 = gm_l6;
            gm_t88rcucg1b7uk t34 = gm_l5;
            uint8_t t35 = (!gm_eq9m6mvtmgde(((uint8_t *)&t33), ((uint8_t *)&t34)));
            if (!t35) {
                goto gm_lb2;
            }
            void * t36 = gm_l3;
            gm_t88rcucg1b7uk t37 = gm_l6;
            gm_f_kind_jcnt4hm((void *)&gm_l9, t36, GM_CONV(gm_csguankko4lmhd, t37));
            {
                {
                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)23ULL));
                    if (!t39) {
                        goto gm_lb4;
                    }
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 482, 26);
            }
gm_lb3:;
            uint8_t t40 = gm_l8;
            if (t40) {
                gm_l7 = ((uint8_t)1);
            } else {
                void * t41 = gm_l3;
                gm_t88rcucg1b7uk t42 = gm_l6;
                uint8_t t43 = gm_f_has_infer_3o82a0b(t41, GM_CONV(gm_csguankko4lmhd, t42));
                uint8_t t44 = (uint8_t)!t43;
                if (t44) {
                    void * t45 = gm_l0;
                    gm_t88rcucg1b7uk t46 = gm_l6;
                    gm_t88rcucg1b7uk t47 = gm_l5;
                    gm_f_coercion_steps_ibqvhta((void *)&gm_l12, (void *)NULL, cx, NULL, t45, t46, t47);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
                            if (t48) {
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
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 482, 82);
                    }
gm_lb6:;
                    uint8_t t49 = gm_l11;
                    gm_l10 = t49;
                } else {
                    gm_l10 = ((uint8_t)0);
                }
                uint8_t t50 = gm_l10;
                gm_l7 = t50;
            }
            uint8_t t51 = gm_l7;
            if (!t51) {
                goto gm_lb2;
            }
            void * t52 = gm_l0;
            void * t53 = gm_l1;
            gm_t88rcucg1b7uk t54 = gm_l5;
            void * t55 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t52, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t55;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t56 = gm_l1;
    F.ret = t56;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_decl_expr_lv2h8vf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_decl_expr_lv2h8vf F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* d */
    gm_b16_8 gm_l2; /* name */
    gm_tkn42u7na3t81 gm_l3; /* expect */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint32_t gm_l5; /* f */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    gm_t88rcucg1b7uk gm_l8; /* ty */
    gm_tnpifv20irnph gm_l9; /* sys */
    GM_STACK_CHECK(&F, 1294u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tnqghfp6gtesi gm_l10;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
    uint64_t t22 = gm_l1;
    gm_tl874t2atnlh3 t23 = gm_l4;
    gm_b0_1 t24 = gm_f_check_deprecated_j3dq26t((void *)NULL, cx, NULL, t21, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    uint64_t t27 = gm_l1;
    gm_f_resolve_decl_pus042v((void *)&gm_l10, (void *)NULL, cx, NULL, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)6ULL));
            if (!t29) {
                goto gm_lb2;
            }
            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
            gm_l5 = t30;
            void * t31 = gm_l0;
            uint32_t t32 = gm_l5;
            gm_b16_8 t33 = gm_l2;
            gm_tkn42u7na3t81 t34 = gm_l3;
            gm_tl874t2atnlh3 t35 = gm_l4;
            void * t36 = gm_f_named_fn_value_b79g18s((void *)NULL, cx, NULL, t31, t32, t33, t34, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t36;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)8ULL));
            if (!t38) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 8));
            gm_l6 = t39;
            {
                gm_t88rcucg1b7uk t40 = gm_l6;
                gm_b16_8 t41 = gm_l2;
                void * t42 = gm_l0;
                void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
                void * t44 = GM_LD(void *, ((uint8_t *)t43));
                void * t45 = GM_LD(void *, (((uint8_t *)t44) + 240));
                uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t44) + 240) + 8));
                uint64_t t47 = gm_l1;
                if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srch2l5nl06vsci, 365, 54);
                gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t45) + (uintptr_t)t47 * 216) + 16));
                gm_t08olq97rscn3 t49;
                GM_ST(uint32_t, (uint8_t *)&t49 + 28, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t41);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t49 + 16), t48);
                gm_tl874t2atnlh3 t50 = gm_l4;
                gm_tmun1frmr8p8u t51;
                GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t51 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t51 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t51 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)13ULL));
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t51 + 8), t49);
                void * t52 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t40, &t51, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t52;
                goto gm_fret;
            }
        }
gm_lb3:;
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)9ULL));
            if (!t54) {
                goto gm_lb4;
            }
            memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l10) + 8), 104);
            void * t55 = gm_l0;
            void * t56 = (void *)((uint8_t *)&F.l7);
            gm_tl874t2atnlh3 t57 = gm_l4;
            void * t58 = gm_f_untyped_literal_pfu1ft4((void *)NULL, cx, NULL, t55, t56, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t58;
            goto gm_fret;
        }
gm_lb4:;
        {
            {
                {
                    uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t60 = (uint8_t)(t59 == ((uint8_t)0ULL));
                    if (!t60) {
                        goto gm_lb7;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)1ULL));
                    if (!t62) {
                        goto gm_lb8;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)2ULL));
                    if (!t64) {
                        goto gm_lb9;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                goto gm_lb5;
            }
gm_lb6:;
            void * t65 = gm_l0;
            gm_tl874t2atnlh3 t66 = gm_l4;
            gm_b16_8 t67 = gm_l2;
            gm_tnpifv20irnph t68;
            GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t67);
            gm_b16_8 t69 = gm_f_format_r8e1h45((void *)NULL, cx, NULL, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
            gm_b0_1 t71 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t65, t66, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)3ULL));
                    if (!t73) {
                        goto gm_lb12;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t75 = (uint8_t)(t74 == ((uint8_t)4ULL));
                    if (!t75) {
                        goto gm_lb13;
                    }
                    goto gm_lb11;
                }
gm_lb13:;
                goto gm_lb10;
            }
gm_lb11:;
            void * t76 = gm_l0;
            gm_tl874t2atnlh3 t77 = gm_l4;
            gm_b16_8 t78 = gm_l2;
            gm_tnpifv20irnph t79;
            GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t78);
            gm_b16_8 t80 = gm_f_format_1p8frtu((void *)NULL, cx, NULL, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
            gm_b0_1 t82 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t76, t77, t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t84 = (uint8_t)(t83 == ((uint8_t)5ULL));
            if (!t84) {
                goto gm_lb14;
            }
            void * t85 = gm_l0;
            gm_tl874t2atnlh3 t86 = gm_l4;
            gm_b16_8 t87 = gm_l2;
            gm_tnpifv20irnph t88;
            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
            gm_b16_8 t89 = gm_f_format_r6aoskm((void *)NULL, cx, NULL, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
            gm_b0_1 t91 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t85, t86, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)7ULL));
            if (!t93) {
                goto gm_lb15;
            }
            void * t94 = gm_l0;
            gm_tl874t2atnlh3 t95 = gm_l4;
            gm_b16_8 t96 = gm_l2;
            gm_tnpifv20irnph t97;
            GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t96);
            gm_b16_8 t98 = gm_f_format_dukk0t3((void *)NULL, cx, NULL, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
            gm_b0_1 t100 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t94, t95, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)10ULL));
            if (!t102) {
                goto gm_lb16;
            }
            void * t103 = gm_l0;
            gm_tl874t2atnlh3 t104 = gm_l4;
            gm_b16_8 t105 = gm_l2;
            gm_tnpifv20irnph t106;
            GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t105);
            gm_b16_8 t107 = gm_f_format_eadlofj((void *)NULL, cx, NULL, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
            gm_b0_1 t109 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t103, t104, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)11ULL));
            if (!t111) {
                goto gm_lb17;
            }
            gm_t88rcucg1b7uk t112 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 8));
            gm_l8 = t112;
            void * t113 = gm_l0;
            void * t114 = GM_LD(void *, (((uint8_t *)t113) + 384));
            gm_tnpifv20irnph t115 = gm_f_sys_set_pqe8mto((void *)NULL, cx, NULL, t114);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t115;
            void * t116 = gm_l0;
            void * t117 = (void *)((uint8_t *)&gm_l9);
            gm_tl874t2atnlh3 t118 = gm_l4;
            gm_b0_1 t119 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t116, t117, t118);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_t88rcucg1b7uk t120 = gm_l8;
                void * t121 = gm_l0;
                void * t122 = GM_LD(void *, (((uint8_t *)t121) + 384));
                void * t123 = GM_LD(void *, ((uint8_t *)t122));
                void * t124 = GM_LD(void *, (((uint8_t *)t123) + 240));
                uint64_t t125 = GM_LD(uint64_t, ((((uint8_t *)t123) + 240) + 8));
                uint64_t t126 = gm_l1;
                if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_srch2l5nl06vsci, 376, 45);
                gm_b16_8 t127 = GM_LD(gm_b16_8, (((uint8_t *)t124) + (uintptr_t)t126 * 216));
                uint64_t t128 = gm_l1;
                gm_t3877pk7lv748 t129;
                GM_ST(gm_b16_8, ((uint8_t *)&t129 + 0), t127);
                GM_ST(uint64_t, ((uint8_t *)&t129 + 16), t128);
                gm_tl874t2atnlh3 t130 = gm_l4;
                gm_tmun1frmr8p8u t131;
                memset(&t131, 0, sizeof t131);
                GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)16ULL));
                GM_ST(gm_t3877pk7lv748, ((uint8_t *)&t131 + 8), t129);
                void * t132 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t120, &t131, t130);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t132;
                goto gm_fret;
            }
        }
gm_lb17:;
        {
            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)12ULL));
            if (!t134) {
                goto gm_lb18;
            }
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 363, 5);
    }
gm_lb1:;
    void * t135 = gm_l0;
    void * t136 = GM_LD(void *, (((uint8_t *)t135) + 384));
    gm_tl874t2atnlh3 t137 = gm_l4;
    void * t138 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t136, t137);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t138;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_deref_expr_resldhc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_deref_expr_resldhc F;
    void * gm_l0; /* cx */
    void * gm_l1; /* p */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* v */
    gm_t88rcucg1b7uk gm_l4; /* pointee */
    gm_t88rcucg1b7uk gm_l5; /* t */
    GM_STACK_CHECK(&F, 564u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l6;
    gm_t53at80pfdus3 gm_l7;
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    gm_tkn42u7na3t81 t8;
    memset(&t8, 0, sizeof t8);
    void * t9 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t9;
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 384));
    void * t12 = (void *)(((uint8_t *)t11) + 8);
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 440);
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    void * t18 = gm_l3;
    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
    gm_t88rcucg1b7uk t20 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t14, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_kind_jcnt4hm((void *)&gm_l7, t12, GM_CONV(gm_csguankko4lmhd, t20));
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
            if (!t22) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l7) + 8) + 4));
            gm_l4 = t23;
            gm_t88rcucg1b7uk t24 = gm_l4;
            void * t25 = gm_l3;
            gm_tl874t2atnlh3 t26 = gm_l2;
            gm_tmun1frmr8p8u t27;
            memset(&t27, 0, sizeof t27);
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)17ULL));
            GM_ST(void *, ((uint8_t *)&t27 + 8), t25);
            void * t28 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t24, &t27, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t28;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)26ULL));
            if (!t30) {
                goto gm_lb3;
            }
            void * t31 = gm_l0;
            void * t32 = GM_LD(void *, (((uint8_t *)t31) + 384));
            gm_tl874t2atnlh3 t33 = gm_l2;
            void * t34 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t34;
            goto gm_fret;
        }
gm_lb3:;
        {
            void * t35 = gm_l0;
            void * t36 = (void *)(((uint8_t *)t35) + 440);
            void * t37 = gm_l0;
            void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
            void * t39 = gm_l3;
            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
            gm_t88rcucg1b7uk t41 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t36, t38, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t41;
            void * t42 = gm_l0;
            gm_tl874t2atnlh3 t43 = gm_l2;
            void * t44 = gm_l0;
            gm_t88rcucg1b7uk t45 = gm_l5;
            gm_b16_8 t46 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t47;
            GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t46);
            gm_b16_8 t48 = gm_f_format_ducddq0((void *)NULL, cx, NULL, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
            gm_b0_1 t50 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t42, t43, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t51 = gm_l0;
            void * t52 = GM_LD(void *, (((uint8_t *)t51) + 384));
            gm_tl874t2atnlh3 t53 = gm_l2;
            void * t54 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t52, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t54;
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 207, 5);
    }
gm_lb1:;
    void * t55 = gm_l6;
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
inline __attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_eq_allowed_d841u9b F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 125u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint8_t t5 = gm_f_has_eq_iba53hs((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t5) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 200));
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 200) + 8));
        void * t11 = gm_l0;
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 392));
        if ((uintptr_t)t12 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t12, t10, gm_srch2l5nl06vsci, 754, 78);
        uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t12 * 184) + 112));
        if (t13) {
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
            void * t16 = (void *)(((uint8_t *)t15) + 8);
            gm_t88rcucg1b7uk t17 = gm_l1;
            uint8_t t18 = gm_f_has_param_u9t0efs(t16, GM_CONV(gm_csguankko4lmhd, t17));
            gm_l3 = t18;
        } else {
            gm_l3 = ((uint8_t)0);
        }
        uint8_t t19 = gm_l3;
        gm_l2 = t19;
    }
    uint8_t t20 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_expr_kind_text_6rlftr8(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_expr_kind_text_6rlftr8 F;
    void * gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    void * t8 = gm_l0;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)t8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)16ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sncbtqrmp1734));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(13));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)34ULL));
            if (!t13) {
                goto gm_lb3;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s6tc15kuvnm0c));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(25));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)37ULL));
            if (!t16) {
                goto gm_lb4;
            }
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_ss4rn3b9npsij));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(13));
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)38ULL));
            if (!t19) {
                goto gm_lb5;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s8952afsouaih));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(20));
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb5:;
        {
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sgfmudgd82uhr));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(23));
            gm_l1 = t21;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 148, 59);
    }
gm_lb1:;
    gm_b16_8 t22 = gm_l1;
    F.ret = t22;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2) {
    struct gm_fr_expr_vmp704u F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t6f9getr6gcpr gm_l4; /* pc */
    void * gm_l5; /* tys */
    void * gm_l6; /* lit */
    gm_tj2m9dbh1ekv6 gm_l7; /* suffix */
    gm_t88rcucg1b7uk gm_l8; /* ty */
    void * gm_l9; /* lit */
    gm_t88rcucg1b7uk gm_l10; /* ty */
    gm_t9qkh0rsooc8d gm_l11; /* suffix */
    gm_tibupt4dmcqai gm_l12; /* lit */
    uint8_t gm_l13; /* b */
    gm_t08olq97rscn3 gm_l14; /* id */
    void * gm_l15; /* inner */
    gm_b16_8 gm_l16; /* elems */
    gm_t9qkh0rsooc8d gm_l17; /* op */
    void * gm_l18; /* operand */
    gm_ts6oqppjh0ba3 gm_l19; /* op */
    void * gm_l20; /* lhs */
    void * gm_l21; /* rhs */
    void * gm_l22; /* l */
    void * gm_l23; /* p */
    void * gm_l24; /* inner */
    void * gm_l26; /* l */
    void * gm_l27; /* base */
    void * gm_l28; /* i */
    gm_tao63pk3r18v5 gm_l29; /* sl */
    gm_t3mf58gv9kf3n gm_l30; /* a */
    void * gm_l31; /* r */
    void * gm_l32; /* base */
    gm_t08olq97rscn3 gm_l33; /* name */
    void * gm_l34; /* base */
    uint32_t gm_l35; /* index */
    void * gm_l36; /* callee */
    gm_b16_8 gm_l37; /* args */
    void * gm_l38; /* i */
    void * gm_l39; /* m */
    void * gm_l40; /* f */
    void * gm_l42; /* v */
    gm_t08olq97rscn3 gm_l44; /* label */
    gm_t08olq97rscn3 gm_l45; /* name */
    gm_t88rcucg1b7uk gm_l46; /* t */
    void * gm_l47; /* r */
    void * gm_l48; /* inner */
    void * gm_l49; /* call */
    gm_b16_8 gm_l50; /* args */
    gm_t88rcucg1b7uk gm_l51; /* t */
    gm_b16_8 gm_l52; /* attrs */
    void * gm_l53; /* inner */
    void * gm_l55; /* lit */
    void * gm_l56; /* lit */
    void * gm_l57; /* w */
    gm_t3mf58gv9kf3n gm_l58; /* r */
    void * gm_l59; /* inner */
    void * gm_l60; /* v */
    GM_STACK_CHECK(&F, 5697u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l61;
    uint16_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    gm_t53at80pfdus3 gm_l65;
    uint8_t gm_l66;
    gm_t53at80pfdus3 gm_l67;
    void * gm_l68;
    uint8_t gm_l69;
    void * gm_l70;
    uint8_t gm_l71;
    void * gm_l72;
    void * gm_l73;
    void * gm_l74;
    void * gm_l75;
    gm_tkn42u7na3t81 gm_l76;
    uint8_t gm_l77;
    uint8_t gm_l78;
    uint8_t gm_l79;
    void * gm_l80;
    void * gm_l81;
    void * gm_l82;
    {
        void * t96 = gm_l1;
        gm_tl874t2atnlh3 t97 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t96) + 80));
        gm_l3 = t97;
        {
            {
                {
                    void * t98 = gm_l0;
                    uint8_t t99 = (uint8_t)(((((uint8_t *)t98) + 728))[24] != 0);
                    if (!t99) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&gm_l4), (((uint8_t *)t98) + 728), 24);
                }
                uint32_t t100 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                void * t101 = gm_l1;
                uint32_t t102 = GM_LD(uint32_t, ((uint8_t *)t101));
                uint8_t t103 = ((t100 == t102));
                if (!t103) {
                    goto gm_lb2;
                }
                gm_tl874t2atnlh3 t104 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l4) + 4));
                gm_tl874t2atnlh3 t105 = gm_l3;
                uint8_t t106 = (gm_eqff85ac10o3(((uint8_t *)&t104), ((uint8_t *)&t105)));
                if (!t106) {
                    goto gm_lb2;
                }
                {
                    void * t107 = gm_l0;
                    gm_t6o9qfcuqmagd t108;
                    memset(&t108, 0, sizeof t108);
                    GM_ST(gm_t6o9qfcuqmagd, (((uint8_t *)t107) + 728), t108);
                }
                void * t109 = GM_LD(void *, (((uint8_t *)&gm_l4) + 16));
                F.ret = t109;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t110 = gm_l0;
        void * t111 = GM_LD(void *, (((uint8_t *)t110) + 384));
        void * t112 = (void *)(((uint8_t *)t111) + 8);
        gm_l5 = t112;
        void * t113 = gm_l1;
        {
            {
                {
                    uint8_t t114 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t115 = (uint8_t)(t114 == ((uint8_t)0ULL));
                    if (!t115) {
                        goto gm_lb4;
                    }
                    void * t116 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l6 = t116;
                    void * t117 = gm_l0;
                    void * t118 = gm_l6;
                    gm_tl874t2atnlh3 t119 = gm_l3;
                    gm_b0_1 t120 = gm_f_note_char_u3pd81h((void *)NULL, cx, NULL, t117, t118, t119);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t121 = gm_l6;
                            uint8_t t122 = (uint8_t)(((((uint8_t *)t121) + 48))[8] != 0);
                            if (!t122) {
                                goto gm_lb6;
                            }
                            gm_tj2m9dbh1ekv6 t123 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)t121) + 48));
                            gm_l7 = t123;
                            void * t124 = gm_l0;
                            void * t125 = GM_LD(void *, (((uint8_t *)t124) + 384));
                            gm_tj2m9dbh1ekv6 t126 = gm_l7;
                            gm_t88rcucg1b7uk t127 = gm_f_suffix_type_icfvn23((void *)NULL, cx, NULL, t125, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t127;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t128 = gm_l0;
                        void * t129 = (void *)(((uint8_t *)t128) + 440);
                        void * t130 = gm_l5;
                        gm_t9qkh0rsooc8d t131;
                        GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)0ULL));
                        gm_t88rcucg1b7uk t132 = gm_f_new_var_up2m1nq((void *)NULL, cx, NULL, t129, t130, t131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t132;
                    }
gm_lb5:;
                    {
                        gm_t88rcucg1b7uk t133 = gm_l8;
                        void * t134 = gm_l6;
                        gm_tbci5ospk5nnn t135 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)t134));
                        gm_tl874t2atnlh3 t136 = gm_l3;
                        gm_tmun1frmr8p8u t137;
                        GM_ST(uint8_t, (uint8_t *)&t137 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t137 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t137 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t137 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t137 + 8), t135);
                        void * t138 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t133, &t137, t136);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t138;
                        goto gm_fret;
                    }
                }
gm_lb4:;
                {
                    uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t140 = (uint8_t)(t139 == ((uint8_t)1ULL));
                    if (!t140) {
                        goto gm_lb7;
                    }
                    void * t141 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l9 = t141;
                    void * t142 = gm_l0;
                    void * t143 = (void *)(((uint8_t *)t142) + 440);
                    void * t144 = gm_l5;
                    gm_t9qkh0rsooc8d t145;
                    GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)1ULL));
                    gm_t88rcucg1b7uk t146 = gm_f_new_var_up2m1nq((void *)NULL, cx, NULL, t143, t144, t145);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t146;
                    {
                        {
                            void * t147 = gm_l9;
                            uint8_t t148 = (uint8_t)(((((uint8_t *)t147) + 96))[1] != 0);
                            if (!t148) {
                                goto gm_lb9;
                            }
                            gm_t9qkh0rsooc8d t149 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t147) + 96));
                            gm_l11 = t149;
                            void * t150 = gm_l5;
                            {
                                {
                                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)0ULL));
                                    if (!t152) {
                                        goto gm_lb11;
                                    }
                                    gm_l62 = ((uint16_t)16ULL);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                    uint8_t t154 = (uint8_t)(t153 == ((uint8_t)1ULL));
                                    if (!t154) {
                                        goto gm_lb12;
                                    }
                                    gm_l62 = ((uint16_t)32ULL);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                {
                                    uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                    uint8_t t156 = (uint8_t)(t155 == ((uint8_t)2ULL));
                                    if (!t156) {
                                        goto gm_lb13;
                                    }
                                    gm_l62 = ((uint16_t)64ULL);
                                    goto gm_lb10;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 22, 40);
                            }
gm_lb10:;
                            uint16_t t157 = gm_l62;
                            gm_t53at80pfdus3 t158;
                            memset(&t158, 0, sizeof t158);
                            GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)3ULL));
                            GM_ST(uint16_t, ((uint8_t *)&t158 + 8), t157);
                            gm_t88rcucg1b7uk t159 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t150, &t158);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l10 = t159;
                            goto gm_lb8;
                        }
gm_lb9:;
                    }
gm_lb8:;
                    {
                        gm_t88rcucg1b7uk t160 = gm_l10;
                        void * t161 = gm_l9;
                        gm_tmun1frmr8p8u t162;
                        gm_f_untyped_float_m6lbr0g((void *)&t162, (void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)t161)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t163 = gm_l3;
                        void * t164 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t160, &t162, t163);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t164;
                        goto gm_fret;
                    }
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t165 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t166 = (uint8_t)(t165 == ((uint8_t)2ULL));
                    if (!t166) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t113) + 8) + 8), 24);
                    }
                    gm_t9qkh0rsooc8d t167 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l12) + 16));
                    uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&t167) + 0));
                    uint8_t t169 = (uint8_t)((t168 == ((uint8_t)2ULL)));
                    gm_t9qkh0rsooc8d t170;
                    GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)2ULL));
                    if (t169) {
                        void * t171 = gm_l5;
                        void * t172 = gm_l5;
                        gm_t88rcucg1b7uk t173 = gm_f_u8_ty_afkvj25((void *)NULL, cx, NULL, t172);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t174 = gm_f_many_ptr_l4v11f8((void *)NULL, cx, NULL, t171, ((uint8_t)1), t173);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                        gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                        gm_tl874t2atnlh3 t177 = gm_l3;
                        gm_tmun1frmr8p8u t178;
                        memset(&t178, 0, sizeof t178);
                        GM_ST(uint8_t, ((uint8_t *)&t178 + 0), ((uint8_t)5ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t178 + 8), t176);
                        void * t179 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t174, &t178, t177);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t179;
                        goto gm_fret;
                    }
                    {
                        void * t180 = gm_l5;
                        gm_t88rcucg1b7uk t181 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t180);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
                        gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                        gm_tl874t2atnlh3 t184 = gm_l3;
                        gm_tmun1frmr8p8u t185;
                        memset(&t185, 0, sizeof t185);
                        GM_ST(uint8_t, ((uint8_t *)&t185 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t185 + 8), t183);
                        void * t186 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t181, &t185, t184);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t186;
                        goto gm_fret;
                    }
                }
gm_lb14:;
                {
                    uint8_t t187 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t188 = (uint8_t)(t187 == ((uint8_t)3ULL));
                    if (!t188) {
                        goto gm_lb15;
                    }
                    uint8_t t189 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 8));
                    gm_l13 = t189;
                    void * t190 = gm_l5;
                    gm_t88rcucg1b7uk t191 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t190);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t192 = gm_l13;
                    gm_tl874t2atnlh3 t193 = gm_l3;
                    gm_tmun1frmr8p8u t194;
                    memset(&t194, 0, sizeof t194);
                    GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)3ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t194 + 8), t192);
                    void * t195 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t191, &t194, t193);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t195;
                    goto gm_fret;
                }
gm_lb15:;
                {
                    uint8_t t196 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)4ULL));
                    if (!t197) {
                        goto gm_lb16;
                    }
                    void * t198 = gm_l0;
                    gm_tkn42u7na3t81 t199 = gm_l2;
                    gm_tl874t2atnlh3 t200 = gm_l3;
                    void * t201 = gm_f_null_value_ruu6332((void *)NULL, cx, NULL, t198, t199, t200);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t201;
                    goto gm_fret;
                }
gm_lb16:;
                {
                    uint8_t t202 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t203 = (uint8_t)(t202 == ((uint8_t)5ULL));
                    if (!t203) {
                        goto gm_lb17;
                    }
                    void * t204 = gm_l0;
                    gm_tl874t2atnlh3 t205 = gm_l3;
                    gm_b16_8 t206;
                    GM_ST(void *, (uint8_t *)&t206, (void *)(gm_sra3ncr12fqek));
                    GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(55));
                    gm_b0_1 t207 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t204, t205, t206);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t208 = gm_l0;
                    void * t209 = GM_LD(void *, (((uint8_t *)t208) + 384));
                    gm_tl874t2atnlh3 t210 = gm_l3;
                    void * t211 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t209, t210);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t211;
                    goto gm_fret;
                }
gm_lb17:;
                {
                    uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)7ULL));
                    if (!t213) {
                        goto gm_lb18;
                    }
                    void * t214 = gm_l0;
                    gm_tl874t2atnlh3 t215 = gm_l3;
                    gm_b16_8 t216;
                    GM_ST(void *, (uint8_t *)&t216, (void *)(gm_s4srjt2tusqhn));
                    GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(29));
                    gm_b0_1 t217 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t214, t215, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t218 = gm_l0;
                    void * t219 = GM_LD(void *, (((uint8_t *)t218) + 384));
                    gm_tl874t2atnlh3 t220 = gm_l3;
                    void * t221 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t219, t220);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t221;
                    goto gm_fret;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t222 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t223 = (uint8_t)(t222 == ((uint8_t)6ULL));
                    if (!t223) {
                        goto gm_lb19;
                    }
                    memmove(((uint8_t *)&gm_l14), ((((uint8_t *)t113) + 8) + 8), 32);
                    void * t224 = gm_l0;
                    gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                    gm_tkn42u7na3t81 t226 = gm_l2;
                    gm_tl874t2atnlh3 t227 = gm_l3;
                    void * t228 = gm_f_name_blqdq2r((void *)NULL, cx, NULL, t224, t225, t226, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t228;
                    goto gm_fret;
                }
gm_lb19:;
                {
                    uint8_t t229 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)9ULL));
                    if (!t230) {
                        goto gm_lb20;
                    }
                    void * t231 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l15 = t231;
                    void * t232 = gm_l0;
                    void * t233 = gm_l15;
                    gm_tkn42u7na3t81 t234 = gm_l2;
                    void * t235 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t232, t233, t234);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t235;
                    goto gm_fret;
                }
gm_lb20:;
                {
                    uint8_t t236 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t237 = (uint8_t)(t236 == ((uint8_t)10ULL));
                    if (!t237) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((((uint8_t *)t113) + 8) + 8));
                    gm_l16 = t238;
                    void * t239 = gm_l0;
                    gm_b16_8 t240 = gm_l16;
                    gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&t240));
                    gm_tkn42u7na3t81 t242 = gm_l2;
                    gm_tl874t2atnlh3 t243 = gm_l3;
                    void * t244 = gm_f_tuple_qkn0cor((void *)NULL, cx, NULL, t239, t241, t242, t243);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t244;
                    goto gm_fret;
                }
gm_lb21:;
                {
                    uint8_t t245 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)12ULL));
                    if (!t246) {
                        goto gm_lb22;
                    }
                    gm_t9qkh0rsooc8d t247 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t113) + 8) + 8));
                    gm_l17 = t247;
                    void * t248 = GM_LD(void *, (((((uint8_t *)t113) + 8) + 8) + 8));
                    gm_l18 = t248;
                    void * t249 = gm_l0;
                    gm_t9qkh0rsooc8d t250 = gm_l17;
                    void * t251 = gm_l18;
                    gm_tkn42u7na3t81 t252 = gm_l2;
                    gm_tl874t2atnlh3 t253 = gm_l3;
                    void * t254 = gm_f_unary_asf0eot((void *)NULL, cx, NULL, t249, t250, t251, t252, t253);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t254;
                    goto gm_fret;
                }
gm_lb22:;
                {
                    uint8_t t255 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t256 = (uint8_t)(t255 == ((uint8_t)13ULL));
                    if (!t256) {
                        goto gm_lb23;
                    }
                    gm_ts6oqppjh0ba3 t257 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t113) + 8) + 8));
                    gm_l19 = t257;
                    void * t258 = GM_LD(void *, (((((uint8_t *)t113) + 8) + 8) + 8));
                    gm_l20 = t258;
                    void * t259 = GM_LD(void *, (((((uint8_t *)t113) + 8) + 8) + 16));
                    gm_l21 = t259;
                    gm_ts6oqppjh0ba3 t260 = gm_l19;
                    gm_ts6oqppjh0ba3 t261;
                    GM_ST(uint8_t, (uint8_t *)&t261 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t261 + 0), ((uint8_t)10ULL));
                    gm_ts6oqppjh0ba3 t262;
                    GM_ST(uint8_t, (uint8_t *)&t262 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t262 + 0), ((uint8_t)11ULL));
                    gm_t9ldr1q5hn9fq t263;
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t263 + 0), t261);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t263 + 2), t262);
                    uint8_t t264 = 0;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t263) + 0, ((uint8_t *)&t260))) t264 = 1;
                    if (gm_eqbqb4gb1d92(((uint8_t *)&t263) + 2, ((uint8_t *)&t260))) t264 = 1;
                    uint8_t t265 = (uint8_t)(t264);
                    if (t265) {
                        void * t266 = gm_l0;
                        gm_ts6oqppjh0ba3 t267 = gm_l19;
                        uint8_t t268 = GM_LD(uint8_t, (((uint8_t *)&t267) + 0));
                        uint8_t t269 = (uint8_t)((t268 == ((uint8_t)11ULL)));
                        void * t270 = gm_l20;
                        void * t271 = gm_l21;
                        gm_tkn42u7na3t81 t272 = gm_l2;
                        gm_tl874t2atnlh3 t273 = gm_l3;
                        gm_ts6oqppjh0ba3 t274;
                        GM_ST(uint8_t, (uint8_t *)&t274 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t274 + 0), ((uint8_t)11ULL));
                        void * t275 = gm_f_range_value_b02g2v9((void *)NULL, cx, NULL, t266, t269, t270, t271, t272, t273);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t275;
                        goto gm_fret;
                    }
                    {
                        {
                            gm_ts6oqppjh0ba3 t276 = gm_l19;
                            gm_ts6oqppjh0ba3 t277;
                            GM_ST(uint8_t, (uint8_t *)&t277 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t277 + 0), ((uint8_t)12ULL));
                            gm_ts6oqppjh0ba3 t278;
                            GM_ST(uint8_t, (uint8_t *)&t278 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t278 + 0), ((uint8_t)13ULL));
                            gm_t9ldr1q5hn9fq t279;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t279 + 0), t277);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t279 + 2), t278);
                            uint8_t t280 = 0;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t279) + 0, ((uint8_t *)&t276))) t280 = 1;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t279) + 2, ((uint8_t *)&t276))) t280 = 1;
                            uint8_t t281 = (uint8_t)(t280);
                            if (!t281) {
                                goto gm_lb25;
                            }
                            void * t282 = gm_l0;
                            void * t283 = gm_l20;
                            uint8_t t284 = gm_f_type_operand_ta2mhln((void *)NULL, cx, NULL, t282, t283);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (t284) {
                                gm_l63 = ((uint8_t)1);
                            } else {
                                void * t285 = gm_l0;
                                void * t286 = gm_l21;
                                uint8_t t287 = gm_f_type_operand_ta2mhln((void *)NULL, cx, NULL, t285, t286);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l63 = t287;
                            }
                            uint8_t t288 = gm_l63;
                            if (!t288) {
                                goto gm_lb25;
                            }
                            void * t289 = gm_l0;
                            gm_ts6oqppjh0ba3 t290 = gm_l19;
                            uint8_t t291 = GM_LD(uint8_t, (((uint8_t *)&t290) + 0));
                            uint8_t t292 = (uint8_t)((t291 == ((uint8_t)13ULL)));
                            void * t293 = gm_l20;
                            void * t294 = gm_l21;
                            gm_tl874t2atnlh3 t295 = gm_l3;
                            gm_ts6oqppjh0ba3 t296;
                            GM_ST(uint8_t, (uint8_t *)&t296 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t296 + 0), ((uint8_t)13ULL));
                            void * t297 = gm_f_type_is_683ln2e((void *)NULL, cx, NULL, t289, t292, t293, t294, t295);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t297;
                            goto gm_fret;
                        }
gm_lb25:;
                    }
gm_lb24:;
                    void * t298 = gm_l0;
                    void * t299 = gm_l20;
                    gm_tkn42u7na3t81 t300;
                    memset(&t300, 0, sizeof t300);
                    void * t301 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t298, t299, t300);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t301;
                    {
                        {
                            gm_ts6oqppjh0ba3 t302 = gm_l19;
                            gm_ts6oqppjh0ba3 t303;
                            GM_ST(uint8_t, (uint8_t *)&t303 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t303 + 0), ((uint8_t)20ULL));
                            gm_ts6oqppjh0ba3 t304;
                            GM_ST(uint8_t, (uint8_t *)&t304 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)21ULL));
                            gm_t9ldr1q5hn9fq t305;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t305 + 0), t303);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t305 + 2), t304);
                            uint8_t t306 = 0;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t305) + 0, ((uint8_t *)&t302))) t306 = 1;
                            if (gm_eqbqb4gb1d92(((uint8_t *)&t305) + 2, ((uint8_t *)&t302))) t306 = 1;
                            uint8_t t307 = (uint8_t)(t306);
                            if (!t307) {
                                goto gm_lb27;
                            }
                            {
                                void * t308 = gm_l0;
                                void * t309 = GM_LD(void *, (((uint8_t *)t308) + 384));
                                void * t310 = (void *)(((uint8_t *)t309) + 8);
                                void * t311 = gm_l0;
                                void * t312 = (void *)(((uint8_t *)t311) + 440);
                                void * t313 = gm_l0;
                                void * t314 = GM_LD(void *, (((uint8_t *)t313) + 384));
                                void * t315 = gm_l22;
                                gm_t88rcucg1b7uk t316 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t315));
                                gm_t88rcucg1b7uk t317 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t312, t314, t316);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_kind_jcnt4hm((void *)&gm_l65, t310, GM_CONV(gm_csguankko4lmhd, t317));
                            }
                            {
                                {
                                    uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)13ULL));
                                    if (!t319) {
                                        goto gm_lb29;
                                    }
                                    gm_l64 = ((uint8_t)1);
                                    goto gm_lb28;
                                }
gm_lb29:;
                                {
                                    uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                                    uint8_t t321 = (uint8_t)(t320 == ((uint8_t)14ULL));
                                    if (!t321) {
                                        goto gm_lb30;
                                    }
                                    gm_l64 = ((uint8_t)1);
                                    goto gm_lb28;
                                }
gm_lb30:;
                                {
                                    uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                                    uint8_t t323 = (uint8_t)(t322 == ((uint8_t)26ULL));
                                    if (!t323) {
                                        goto gm_lb31;
                                    }
                                    gm_l64 = ((uint8_t)1);
                                    goto gm_lb28;
                                }
gm_lb31:;
                                {
                                    gm_l64 = ((uint8_t)0);
                                    goto gm_lb28;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 56, 38);
                            }
gm_lb28:;
                            uint8_t t324 = gm_l64;
                            if (!t324) {
                                goto gm_lb27;
                            }
                            gm_ts6oqppjh0ba3 t325 = gm_l19;
                            uint8_t t326 = GM_LD(uint8_t, (((uint8_t *)&t325) + 0));
                            uint8_t t327 = (uint8_t)((t326 == ((uint8_t)21ULL)));
                            gm_ts6oqppjh0ba3 t328;
                            GM_ST(uint8_t, (uint8_t *)&t328 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)21ULL));
                            if (t327) {
                                void * t329 = gm_l0;
                                void * t330 = gm_l22;
                                void * t331 = gm_l20;
                                gm_t1s75i08qtptd t332;
                                memset(&t332, 0, sizeof t332);
                                void * t333 = gm_l21;
                                gm_tkn42u7na3t81 t334 = gm_l2;
                                gm_tl874t2atnlh3 t335 = gm_l3;
                                void * t336 = gm_f_else_checked_gc4bp0b((void *)NULL, cx, NULL, t329, t330, t331, &t332, t333, t334, t335);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t336;
                                goto gm_fret;
                            }
                            {
                                void * t337 = gm_l0;
                                void * t338 = gm_l22;
                                gm_t1s75i08qtptd t339;
                                memset(&t339, 0, sizeof t339);
                                void * t340 = gm_l21;
                                gm_tl874t2atnlh3 t341 = gm_l3;
                                void * t342 = gm_f_and_expr_4slhu5g((void *)NULL, cx, NULL, t337, t338, &t339, t340, t341);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t342;
                                goto gm_fret;
                            }
                        }
gm_lb27:;
                    }
gm_lb26:;
                    void * t343 = gm_l0;
                    gm_ts6oqppjh0ba3 t344 = gm_l19;
                    void * t345 = gm_l22;
                    void * t346 = gm_l21;
                    gm_tl874t2atnlh3 t347 = gm_l3;
                    void * t348 = gm_f_binary_op_7ocdl4v((void *)NULL, cx, NULL, t343, t344, t345, t346, t347);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t348;
                    goto gm_fret;
                }
gm_lb23:;
            }
            {
                {
                    uint8_t t349 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t350 = (uint8_t)(t349 == ((uint8_t)17ULL));
                    if (!t350) {
                        goto gm_lb33;
                    }
                    void * t351 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l23 = t351;
                    void * t352 = gm_l0;
                    void * t353 = gm_l23;
                    gm_tl874t2atnlh3 t354 = gm_l3;
                    void * t355 = gm_f_deref_expr_resldhc((void *)NULL, cx, NULL, t352, t353, t354);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t355;
                    goto gm_fret;
                }
gm_lb33:;
                {
                    uint8_t t356 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t357 = (uint8_t)(t356 == ((uint8_t)15ULL));
                    if (!t357) {
                        goto gm_lb34;
                    }
                    void * t358 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l24 = t358;
                    void * t359 = gm_l0;
                    void * t360 = gm_l24;
                    gm_tl874t2atnlh3 t361 = gm_l3;
                    void * t362 = gm_f_unwrap_ovlpn3r((void *)NULL, cx, NULL, t359, t360, t361);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t362;
                    goto gm_fret;
                }
gm_lb34:;
                {
                    uint8_t t363 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t364 = (uint8_t)(t363 == ((uint8_t)14ULL));
                    if (!t364) {
                        goto gm_lb35;
                    }
                    {
                        memmove(((uint8_t *)&F.l25), ((((uint8_t *)t113) + 8) + 8), 64);
                    }
                    uint8_t t365 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 56));
                    if (t365) {
                        void * t366 = gm_l0;
                        void * t367 = GM_LD(void *, ((uint8_t *)&F.l25));
                        gm_tkn42u7na3t81 t368;
                        memset(&t368, 0, sizeof t368);
                        void * t369 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t366, t367, t368);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t369;
                        {
                            void * t370 = gm_l0;
                            void * t371 = GM_LD(void *, (((uint8_t *)t370) + 384));
                            void * t372 = (void *)(((uint8_t *)t371) + 8);
                            void * t373 = gm_l0;
                            void * t374 = (void *)(((uint8_t *)t373) + 440);
                            void * t375 = gm_l0;
                            void * t376 = GM_LD(void *, (((uint8_t *)t375) + 384));
                            void * t377 = gm_l26;
                            gm_t88rcucg1b7uk t378 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t377));
                            gm_t88rcucg1b7uk t379 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t374, t376, t378);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_f_kind_jcnt4hm((void *)&gm_l67, t372, GM_CONV(gm_csguankko4lmhd, t379));
                        }
                        {
                            {
                                uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l67) + 0));
                                uint8_t t381 = (uint8_t)(t380 == ((uint8_t)13ULL));
                                if (!t381) {
                                    goto gm_lb37;
                                }
                                gm_l66 = ((uint8_t)0);
                                goto gm_lb36;
                            }
gm_lb37:;
                            {
                                uint8_t t382 = GM_LD(uint8_t, (((uint8_t *)&gm_l67) + 0));
                                uint8_t t383 = (uint8_t)(t382 == ((uint8_t)14ULL));
                                if (!t383) {
                                    goto gm_lb38;
                                }
                                gm_l66 = ((uint8_t)0);
                                goto gm_lb36;
                            }
gm_lb38:;
                            {
                                gm_l66 = ((uint8_t)1);
                                goto gm_lb36;
                            }
gm_lb39:;
                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 67, 20);
                        }
gm_lb36:;
                        uint8_t t384 = gm_l66;
                        if (t384) {
                            void * t385 = gm_l0;
                            void * t386 = GM_LD(void *, (((uint8_t *)t385) + 384));
                            void * t387 = (void *)(((uint8_t *)t386) + 8);
                            void * t388 = gm_l26;
                            gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t388));
                            uint8_t t390 = gm_f_mentions_error_37knu7r(t387, GM_CONV(gm_csguankko4lmhd, t389));
                            uint8_t t391 = (uint8_t)!t390;
                            if (t391) {
                                void * t392 = gm_l0;
                                void * t393 = GM_LD(void *, ((uint8_t *)&F.l25));
                                gm_tl874t2atnlh3 t394 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t393) + 80));
                                void * t395 = gm_l0;
                                void * t396 = gm_l26;
                                gm_t88rcucg1b7uk t397 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t396));
                                gm_b16_8 t398 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t395, t397);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t399;
                                GM_ST(gm_b16_8, ((uint8_t *)&t399 + 0), t398);
                                gm_b16_8 t400 = gm_f_format_6ovegdr((void *)NULL, cx, NULL, t399);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t401 = GM_LD(gm_b16_8, ((uint8_t *)&t400));
                                gm_b0_1 t402 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t392, t394, t401);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t403 = gm_l0;
                            void * t404 = GM_LD(void *, (((uint8_t *)&F.l25) + 48));
                            gm_b0_1 t405 = gm_f_else_after_error_349u6it((void *)NULL, cx, NULL, t403, &(*(gm_t1s75i08qtptd *)(((uint8_t *)&F.l25) + 8)), t404);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t406 = gm_l0;
                            void * t407 = GM_LD(void *, (((uint8_t *)t406) + 384));
                            gm_tl874t2atnlh3 t408 = gm_l3;
                            void * t409 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t407, t408);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t409;
                            goto gm_fret;
                        }
                        {
                            void * t410 = gm_l0;
                            void * t411 = gm_l26;
                            void * t412 = GM_LD(void *, (((uint8_t *)&F.l25) + 48));
                            gm_tl874t2atnlh3 t413 = gm_l3;
                            void * t414 = gm_f_and_expr_4slhu5g((void *)NULL, cx, NULL, t410, t411, &(*(gm_t1s75i08qtptd *)(((uint8_t *)&F.l25) + 8)), t412, t413);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t414;
                            goto gm_fret;
                        }
                    }
                    {
                        void * t415 = gm_l0;
                        void * t416 = GM_LD(void *, ((uint8_t *)&F.l25));
                        void * t417 = GM_LD(void *, (((uint8_t *)&F.l25) + 48));
                        gm_tkn42u7na3t81 t418 = gm_l2;
                        gm_tl874t2atnlh3 t419 = gm_l3;
                        void * t420 = gm_f_else_expr_5lgn2qp((void *)NULL, cx, NULL, t415, t416, &(*(gm_t1s75i08qtptd *)(((uint8_t *)&F.l25) + 8)), t417, t418, t419);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t420;
                        goto gm_fret;
                    }
                }
gm_lb35:;
            }
            {
                {
                    uint8_t t421 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t422 = (uint8_t)(t421 == ((uint8_t)19ULL));
                    if (!t422) {
                        goto gm_lb40;
                    }
                    void * t423 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l27 = t423;
                    void * t424 = GM_LD(void *, (((((uint8_t *)t113) + 8) + 8) + 8));
                    gm_l28 = t424;
                    void * t425 = gm_l0;
                    void * t426 = gm_l27;
                    void * t427 = gm_l28;
                    gm_tl874t2atnlh3 t428 = gm_l3;
                    void * t429 = gm_f_index_uh6hfri((void *)NULL, cx, NULL, t425, t426, t427, t428);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t429;
                    goto gm_fret;
                }
gm_lb40:;
                {
                    uint8_t t430 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t431 = (uint8_t)(t430 == ((uint8_t)20ULL));
                    if (!t431) {
                        goto gm_lb41;
                    }
                    memmove(((uint8_t *)&gm_l29), ((((uint8_t *)t113) + 8) + 8), 32);
                    void * t432 = gm_l0;
                    void * t433 = GM_LD(void *, ((uint8_t *)&gm_l29));
                    void * t434 = GM_LD(void *, (((uint8_t *)&gm_l29) + 8));
                    void * t435 = GM_LD(void *, (((uint8_t *)&gm_l29) + 16));
                    uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 24));
                    gm_tl874t2atnlh3 t437 = gm_l3;
                    void * t438 = gm_f_slice_expr_iamf9el((void *)NULL, cx, NULL, t432, t433, t434, t435, t436, t437);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t438;
                    goto gm_fret;
                }
gm_lb41:;
                {
                    uint8_t t439 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t440 = (uint8_t)(t439 == ((uint8_t)27ULL));
                    if (!t440) {
                        goto gm_lb42;
                    }
                    gm_t3mf58gv9kf3n t441 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t113) + 8) + 8));
                    gm_l30 = t441;
                    {
                        {
                            void * t442 = gm_l1;
                            void * t443 = gm_f_hoist_prefix_r1mevpl((void *)NULL, cx, NULL, t442);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l68 = t443;
                            uint8_t t444 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l68)) != 0);
                            if (!t444) {
                                goto gm_lb44;
                            }
                            void * t445 = GM_LD(void *, ((uint8_t *)&gm_l68));
                            gm_l31 = t445;
                            void * t446 = gm_l0;
                            void * t447 = gm_l31;
                            gm_tkn42u7na3t81 t448 = gm_l2;
                            void * t449 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t446, t447, t448);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t449;
                            goto gm_fret;
                        }
gm_lb44:;
                    }
gm_lb43:;
                    void * t450 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                    void * t451 = gm_f_construction_call_ktqtrpo(t450);
                    gm_l70 = t451;
                    {
                        {
                            uint8_t t452 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l70)) != 0);
                            if (t452) {
                                goto gm_lb46;
                            }
                            gm_l69 = ((uint8_t)1);
                            goto gm_lb45;
                        }
gm_lb46:;
                        {
                            gm_l69 = ((uint8_t)0);
                            goto gm_lb45;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 82, 16);
                    }
gm_lb45:;
                    uint8_t t453 = gm_l69;
                    if (t453) {
                        void * t454 = gm_l0;
                        gm_tl874t2atnlh3 t455 = gm_l3;
                        gm_b16_8 t456;
                        GM_ST(void *, (uint8_t *)&t456, (void *)(gm_safll42cn0mu7));
                        GM_ST(uintptr_t, (uint8_t *)&t456 + 8, (uintptr_t)(30));
                        gm_b0_1 t457 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t454, t455, t456);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t458 = gm_l0;
                        void * t459 = GM_LD(void *, (((uint8_t *)t458) + 384));
                        gm_tl874t2atnlh3 t460 = gm_l3;
                        void * t461 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t459, t460);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t461;
                        goto gm_fret;
                    }
                    void * t462 = gm_l0;
                    void * t463 = gm_l1;
                    void * t464 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    void * t465 = GM_LD(void *, (((uint8_t *)&gm_l30) + 8));
                    gm_tl874t2atnlh3 t466 = gm_l3;
                    void * t467 = gm_f_array_type_construction_vgjg706((void *)NULL, cx, NULL, t462, t463, t464, t465, t466);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t467;
                    goto gm_fret;
                }
gm_lb42:;
            }
            {
                {
                    uint8_t t468 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t469 = (uint8_t)(t468 == ((uint8_t)21ULL));
                    if (!t469) {
                        goto gm_lb48;
                    }
                    void * t470 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l32 = t470;
                    {
                        memmove(((uint8_t *)&gm_l33), (((((uint8_t *)t113) + 8) + 8) + 8), 32);
                    }
                    {
                        void * t471 = gm_l0;
                        void * t472 = gm_l32;
                        gm_tl874t2atnlh3 t473 = gm_l3;
                        void * t474 = gm_f_field_jlden9b((void *)NULL, cx, NULL, t471, t472, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l33)), t473);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t474;
                        goto gm_fret;
                    }
                }
gm_lb48:;
                {
                    uint8_t t475 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t476 = (uint8_t)(t475 == ((uint8_t)22ULL));
                    if (!t476) {
                        goto gm_lb49;
                    }
                    void * t477 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l34 = t477;
                    uint32_t t478 = GM_LD(uint32_t, (((((uint8_t *)t113) + 8) + 8) + 8));
                    gm_l35 = t478;
                    void * t479 = gm_l0;
                    void * t480 = gm_l34;
                    uint32_t t481 = gm_l35;
                    gm_tl874t2atnlh3 t482 = gm_l3;
                    void * t483 = gm_f_tuple_field_dmnnit2((void *)NULL, cx, NULL, t479, t480, t481, t482);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t483;
                    goto gm_fret;
                }
gm_lb49:;
                {
                    uint8_t t484 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)18ULL));
                    if (!t485) {
                        goto gm_lb50;
                    }
                    void * t486 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l36 = t486;
                    gm_b16_8 t487 = GM_LD(gm_b16_8, (((((uint8_t *)t113) + 8) + 8) + 8));
                    gm_l37 = t487;
                    void * t488 = gm_l0;
                    void * t489 = gm_l36;
                    gm_b16_8 t490 = gm_l37;
                    gm_b16_8 t491 = GM_LD(gm_b16_8, ((uint8_t *)&t490));
                    gm_tkn42u7na3t81 t492 = gm_l2;
                    gm_tl874t2atnlh3 t493 = gm_l3;
                    void * t494 = gm_f_call_l10ebge((void *)NULL, cx, NULL, t488, t489, t491, t492, t493);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t494;
                    goto gm_fret;
                }
gm_lb50:;
                {
                    uint8_t t495 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t496 = (uint8_t)(t495 == ((uint8_t)39ULL));
                    if (!t496) {
                        goto gm_lb51;
                    }
                    void * t497 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l38 = t497;
                    void * t498 = gm_l0;
                    void * t499 = gm_l38;
                    gm_tkn42u7na3t81 t500 = gm_l2;
                    void * t501 = gm_f_if_expr_tiak47t((void *)NULL, cx, NULL, t498, t499, ((uint8_t)1), t500);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t501;
                    goto gm_fret;
                }
gm_lb51:;
                {
                    uint8_t t502 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t503 = (uint8_t)(t502 == ((uint8_t)40ULL));
                    if (!t503) {
                        goto gm_lb52;
                    }
                    void * t504 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l39 = t504;
                    void * t505 = gm_l0;
                    void * t506 = gm_l39;
                    gm_tkn42u7na3t81 t507 = gm_l2;
                    void * t508 = gm_f_match_expr_npcoo60((void *)NULL, cx, NULL, t505, t506, ((uint8_t)1), t507);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t508;
                    goto gm_fret;
                }
gm_lb52:;
            }
            {
                {
                    uint8_t t509 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t510 = (uint8_t)(t509 == ((uint8_t)42ULL));
                    if (!t510) {
                        goto gm_lb53;
                    }
                    void * t511 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l40 = t511;
                    void * t512 = gm_l0;
                    void * t513 = gm_l40;
                    void * t514 = gm_f_for_loop_b6hjsbq((void *)NULL, cx, NULL, t512, t513);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t514;
                    goto gm_fret;
                }
gm_lb53:;
                {
                    uint8_t t515 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t516 = (uint8_t)(t515 == ((uint8_t)43ULL));
                    if (!t516) {
                        goto gm_lb54;
                    }
                    memmove(((uint8_t *)&F.l41), ((((uint8_t *)t113) + 8) + 8), 40);
                    void * t517 = gm_l0;
                    void * t518 = (void *)((uint8_t *)&F.l41);
                    gm_tkn42u7na3t81 t519 = gm_l2;
                    void * t520 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t517, t518, ((uint8_t)1), t519);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t520;
                    goto gm_fret;
                }
gm_lb54:;
                {
                    uint8_t t521 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t522 = (uint8_t)(t521 == ((uint8_t)44ULL));
                    if (!t522) {
                        goto gm_lb55;
                    }
                    uint8_t t523 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t113) + 8) + 8)) != 0);
                    if (!t523) {
                        goto gm_lb55;
                    }
                    void * t524 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l42 = t524;
                    void * t525 = gm_l0;
                    void * t526 = gm_l42;
                    gm_tl874t2atnlh3 t527 = gm_l3;
                    void * t528 = gm_f_return_expr_0qs023i((void *)NULL, cx, NULL, t525, t526, t527);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t528;
                    goto gm_fret;
                }
gm_lb55:;
                {
                    uint8_t t529 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t530 = (uint8_t)(t529 == ((uint8_t)44ULL));
                    if (!t530) {
                        goto gm_lb56;
                    }
                    uint8_t t531 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t113) + 8) + 8)) != 0);
                    if (t531) {
                        goto gm_lb56;
                    }
                    void * t532 = gm_l0;
                    gm_tl874t2atnlh3 t533 = gm_l3;
                    void * t534 = gm_f_return_expr_0qs023i((void *)NULL, cx, NULL, t532, ((void *)0), t533);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t534;
                    goto gm_fret;
                }
gm_lb56:;
                {
                    uint8_t t535 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t536 = (uint8_t)(t535 == ((uint8_t)45ULL));
                    if (!t536) {
                        goto gm_lb57;
                    }
                    {
                        memmove(((uint8_t *)&F.l43), ((((uint8_t *)t113) + 8) + 8), 48);
                    }
                    {
                        void * t537 = gm_l0;
                        void * t538 = GM_LD(void *, (((uint8_t *)&F.l43) + 40));
                        gm_tl874t2atnlh3 t539 = gm_l3;
                        void * t540 = gm_f_break_expr_l653dlv((void *)NULL, cx, NULL, t537, &(*(gm_t1s75i08qtptd *)((uint8_t *)&F.l43)), t538, t539);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t540;
                        goto gm_fret;
                    }
                }
gm_lb57:;
                {
                    uint8_t t541 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t542 = (uint8_t)(t541 == ((uint8_t)46ULL));
                    if (!t542) {
                        goto gm_lb58;
                    }
                    uint8_t t543 = (uint8_t)((((((uint8_t *)t113) + 8) + 8))[32] != 0);
                    if (!t543) {
                        goto gm_lb58;
                    }
                    {
                        memmove(((uint8_t *)&gm_l44), ((((uint8_t *)t113) + 8) + 8), 32);
                    }
                    {
                        void * t544 = gm_l0;
                        gm_t08olq97rscn3 t545 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l44));
                        gm_t1s75i08qtptd t546;
                        GM_ST(uint8_t, (uint8_t *)&t546 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t546 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t546 + 36, 0);
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t546), t545);
                        ((uint8_t *)&t546)[32] = 1;
                        gm_tl874t2atnlh3 t547 = gm_l3;
                        void * t548 = gm_f_continue_expr_53f04kf((void *)NULL, cx, NULL, t544, &t546, t547);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t548;
                        goto gm_fret;
                    }
                }
gm_lb58:;
            }
            {
                {
                    uint8_t t549 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t550 = (uint8_t)(t549 == ((uint8_t)46ULL));
                    if (!t550) {
                        goto gm_lb59;
                    }
                    uint8_t t551 = (uint8_t)((((((uint8_t *)t113) + 8) + 8))[32] != 0);
                    if (t551) {
                        goto gm_lb59;
                    }
                    void * t552 = gm_l0;
                    gm_t1s75i08qtptd t553;
                    memset(&t553, 0, sizeof t553);
                    gm_tl874t2atnlh3 t554 = gm_l3;
                    void * t555 = gm_f_continue_expr_53f04kf((void *)NULL, cx, NULL, t552, &t553, t554);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t555;
                    goto gm_fret;
                }
gm_lb59:;
                {
                    uint8_t t556 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t557 = (uint8_t)(t556 == ((uint8_t)8ULL));
                    if (!t557) {
                        goto gm_lb60;
                    }
                    {
                        memmove(((uint8_t *)&gm_l45), ((((uint8_t *)t113) + 8) + 8), 32);
                    }
                    uint8_t t558 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
                    if (t558) {
                        gm_t88rcucg1b7uk t559 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
                        gm_l46 = t559;
                    } else {
                        void * t560 = gm_l0;
                        gm_tl874t2atnlh3 t561 = gm_l3;
                        gm_b16_8 t562 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l45));
                        gm_tnpifv20irnph t563;
                        GM_ST(gm_b16_8, ((uint8_t *)&t563 + 0), t562);
                        gm_b16_8 t564 = gm_f_format_34922oh((void *)NULL, cx, NULL, t563);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t565 = GM_LD(gm_b16_8, ((uint8_t *)&t564));
                        gm_b0_1 t566 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t560, t561, t565);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t567 = gm_l0;
                        void * t568 = GM_LD(void *, (((uint8_t *)t567) + 384));
                        gm_tl874t2atnlh3 t569 = gm_l3;
                        void * t570 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t568, t569);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t570;
                        goto gm_fret;
                    }
                    {
                        void * t571 = gm_l0;
                        void * t572 = gm_l0;
                        void * t573 = gm_l0;
                        void * t574 = (void *)(((uint8_t *)t573) + 440);
                        void * t575 = gm_l0;
                        void * t576 = GM_LD(void *, (((uint8_t *)t575) + 384));
                        gm_t88rcucg1b7uk t577 = gm_l46;
                        gm_t88rcucg1b7uk t578 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t574, t576, t577);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t579 = GM_CONV(gm_t88rcucg1b7uk, gm_f_strip_wrappers_e5thpib(t572, GM_CONV(gm_csguankko4lmhd, t578)));
                        gm_th2lqbo77pvsc t580;
                        memset(&t580, 0, sizeof t580);
                        gm_tl874t2atnlh3 t581 = gm_l3;
                        void * t582 = gm_f_construct_variant_o6is81c((void *)NULL, cx, NULL, t571, t579, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l45)), &t580, t581);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t582;
                        goto gm_fret;
                    }
                }
gm_lb60:;
                {
                    uint8_t t583 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t584 = (uint8_t)(t583 == ((uint8_t)23ULL));
                    if (!t584) {
                        goto gm_lb61;
                    }
                    void * t585 = gm_l1;
                    void * t586 = gm_f_hoist_prefix_r1mevpl((void *)NULL, cx, NULL, t585);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l72 = t586;
                    {
                        {
                            uint8_t t587 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l72)) != 0);
                            if (t587) {
                                goto gm_lb63;
                            }
                            gm_l71 = ((uint8_t)0);
                            goto gm_lb62;
                        }
gm_lb63:;
                        {
                            gm_l71 = ((uint8_t)1);
                            goto gm_lb62;
                        }
gm_lb64:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 107, 32);
                    }
gm_lb62:;
                    uint8_t t588 = gm_l71;
                    if (!t588) {
                        goto gm_lb61;
                    }
                    void * t589 = gm_l1;
                    void * t590 = gm_f_hoist_prefix_r1mevpl((void *)NULL, cx, NULL, t589);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l73 = t590;
                    uint8_t t591 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l73)) != 0);
                    if (t591) {
                        void * t592 = GM_LD(void *, ((uint8_t *)&gm_l73));
                        gm_l47 = t592;
                    } else {
                        void * t593 = gm_l0;
                        void * t594 = GM_LD(void *, (((uint8_t *)t593) + 384));
                        gm_tl874t2atnlh3 t595 = gm_l3;
                        void * t596 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t594, t595);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t596;
                        goto gm_fret;
                    }
                    void * t597 = gm_l0;
                    void * t598 = gm_l47;
                    gm_tkn42u7na3t81 t599 = gm_l2;
                    void * t600 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t597, t598, t599);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t600;
                    goto gm_fret;
                }
gm_lb61:;
            }
            {
                {
                    uint8_t t601 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t602 = (uint8_t)(t601 == ((uint8_t)23ULL));
                    if (!t602) {
                        goto gm_lb65;
                    }
                    void * t603 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l48 = t603;
                    void * t604 = gm_l48;
                    uint8_t t605 = gm_f_prefix_on_call_f7od3q2(t604);
                    if (!t605) {
                        goto gm_lb65;
                    }
                    void * t606 = gm_l48;
                    void * t607 = gm_f_construction_call_ktqtrpo(t606);
                    gm_l74 = t607;
                    uint8_t t608 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l74)) != 0);
                    if (t608) {
                        void * t609 = GM_LD(void *, ((uint8_t *)&gm_l74));
                        gm_l49 = t609;
                    } else {
                        void * t610 = gm_l0;
                        gm_tl874t2atnlh3 t611 = gm_l3;
                        gm_b16_8 t612;
                        GM_ST(void *, (uint8_t *)&t612, (void *)(gm_s6j4ug98j8dce));
                        GM_ST(uintptr_t, (uint8_t *)&t612 + 8, (uintptr_t)(38));
                        void * t613 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t610, t611, t612);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t613;
                        goto gm_fret;
                    }
                    {
                        {
                            void * t614 = gm_l49;
                            uint8_t t615 = GM_LD(uint8_t, ((((uint8_t *)t614) + 8) + 0));
                            uint8_t t616 = (uint8_t)(t615 == ((uint8_t)18ULL));
                            if (!t616) {
                                goto gm_lb67;
                            }
                            gm_b16_8 t617 = GM_LD(gm_b16_8, (((((uint8_t *)t614) + 8) + 8) + 8));
                            gm_l50 = t617;
                            void * t618 = gm_l0;
                            void * t619 = gm_l48;
                            gm_tkn42u7na3t81 t620 = gm_f_construction_elem_type_qm1ncub((void *)NULL, cx, NULL, t618, t619);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l76 = t620;
                            uint8_t t621 = (uint8_t)((((uint8_t *)&gm_l76))[4] != 0);
                            if (t621) {
                                gm_t88rcucg1b7uk t622 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l76));
                                gm_l51 = t622;
                            } else {
                                void * t623 = gm_l0;
                                void * t624 = GM_LD(void *, (((uint8_t *)t623) + 384));
                                gm_tl874t2atnlh3 t625 = gm_l3;
                                void * t626 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t624, t625);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t626;
                                goto gm_fret;
                            }
                            void * t627 = gm_l0;
                            void * t628 = gm_l0;
                            void * t629 = GM_LD(void *, (((uint8_t *)t628) + 384));
                            void * t630 = (void *)(((uint8_t *)t629) + 8);
                            gm_t88rcucg1b7uk t631 = gm_l51;
                            gm_t88rcucg1b7uk t632 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t630, t631);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t633 = gm_l51;
                            gm_b16_8 t634 = gm_l50;
                            gm_b16_8 t635 = GM_LD(gm_b16_8, ((uint8_t *)&t634));
                            gm_tl874t2atnlh3 t636 = gm_l3;
                            void * t637 = gm_f_construct_optional_cffo1ol((void *)NULL, cx, NULL, t627, t632, t633, t635, t636);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t637;
                            goto gm_fret;
                            gm_l75 = ((void *)0);
                            goto gm_lb66;
                        }
gm_lb67:;
                        void * t638 = gm_l0;
                        void * t639 = GM_LD(void *, (((uint8_t *)t638) + 384));
                        gm_tl874t2atnlh3 t640 = gm_l3;
                        void * t641 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t639, t640);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t641;
                        goto gm_fret;
                        gm_l75 = ((void *)0);
                    }
gm_lb66:;
                    void * t642 = gm_l75;
                    gm_l61 = t642;
                    goto gm_lb3;
                }
gm_lb65:;
            }
            {
                {
                    uint8_t t643 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t644 = (uint8_t)(t643 == ((uint8_t)34ULL));
                    if (!t644) {
                        goto gm_lb68;
                    }
                    gm_b16_8 t645 = GM_LD(gm_b16_8, ((((uint8_t *)t113) + 8) + 8));
                    gm_l52 = t645;
                    void * t646 = GM_LD(void *, (((((uint8_t *)t113) + 8) + 8) + 16));
                    gm_l53 = t646;
                    void * t647 = gm_l53;
                    {
                        {
                            uint8_t t648 = GM_LD(uint8_t, ((((uint8_t *)t647) + 8) + 0));
                            uint8_t t649 = (uint8_t)(t648 == ((uint8_t)27ULL));
                            if (!t649) {
                                goto gm_lb70;
                            }
                            gm_l78 = ((uint8_t)1);
                            goto gm_lb69;
                        }
gm_lb70:;
                        {
                            gm_l78 = ((uint8_t)0);
                            goto gm_lb69;
                        }
gm_lb71:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 118, 41);
                    }
gm_lb69:;
                    uint8_t t650 = gm_l78;
                    if (t650) {
                        void * t651 = gm_l53;
                        void * t652 = gm_f_construction_call_ktqtrpo(t651);
                        gm_l80 = t652;
                        {
                            {
                                uint8_t t653 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l80)) != 0);
                                if (t653) {
                                    goto gm_lb73;
                                }
                                gm_l79 = ((uint8_t)0);
                                goto gm_lb72;
                            }
gm_lb73:;
                            {
                                gm_l79 = ((uint8_t)1);
                                goto gm_lb72;
                            }
gm_lb74:;
                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 118, 73);
                        }
gm_lb72:;
                        uint8_t t654 = gm_l79;
                        gm_l77 = t654;
                    } else {
                        gm_l77 = ((uint8_t)0);
                    }
                    uint8_t t655 = gm_l77;
                    if (!t655) {
                        goto gm_lb68;
                    }
                    void * t656 = gm_l0;
                    gm_b16_8 t657 = gm_l52;
                    gm_b16_8 t658 = GM_LD(gm_b16_8, ((uint8_t *)&t657));
                    void * t659 = gm_l53;
                    gm_tl874t2atnlh3 t660 = gm_l3;
                    void * t661 = gm_f_vector_construction_fhm2mm5((void *)NULL, cx, NULL, t656, t658, t659, t660);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t661;
                    goto gm_fret;
                }
gm_lb68:;
                {
                    {
                        {
                            uint8_t t662 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t663 = (uint8_t)(t662 == ((uint8_t)23ULL));
                            if (!t663) {
                                goto gm_lb77;
                            }
                            goto gm_lb76;
                        }
gm_lb77:;
                        {
                            uint8_t t664 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t665 = (uint8_t)(t664 == ((uint8_t)24ULL));
                            if (!t665) {
                                goto gm_lb78;
                            }
                            goto gm_lb76;
                        }
gm_lb78:;
                        {
                            uint8_t t666 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t667 = (uint8_t)(t666 == ((uint8_t)25ULL));
                            if (!t667) {
                                goto gm_lb79;
                            }
                            goto gm_lb76;
                        }
gm_lb79:;
                        {
                            uint8_t t668 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t669 = (uint8_t)(t668 == ((uint8_t)26ULL));
                            if (!t669) {
                                goto gm_lb80;
                            }
                            goto gm_lb76;
                        }
gm_lb80:;
                        {
                            uint8_t t670 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t671 = (uint8_t)(t670 == ((uint8_t)28ULL));
                            if (!t671) {
                                goto gm_lb81;
                            }
                            goto gm_lb76;
                        }
gm_lb81:;
                        {
                            uint8_t t672 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t673 = (uint8_t)(t672 == ((uint8_t)29ULL));
                            if (!t673) {
                                goto gm_lb82;
                            }
                            goto gm_lb76;
                        }
gm_lb82:;
                        {
                            uint8_t t674 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t675 = (uint8_t)(t674 == ((uint8_t)30ULL));
                            if (!t675) {
                                goto gm_lb83;
                            }
                            goto gm_lb76;
                        }
gm_lb83:;
                        {
                            uint8_t t676 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t677 = (uint8_t)(t676 == ((uint8_t)31ULL));
                            if (!t677) {
                                goto gm_lb84;
                            }
                            goto gm_lb76;
                        }
gm_lb84:;
                        {
                            uint8_t t678 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t679 = (uint8_t)(t678 == ((uint8_t)32ULL));
                            if (!t679) {
                                goto gm_lb85;
                            }
                            goto gm_lb76;
                        }
gm_lb85:;
                        {
                            uint8_t t680 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                            uint8_t t681 = (uint8_t)(t680 == ((uint8_t)33ULL));
                            if (!t681) {
                                goto gm_lb86;
                            }
                            goto gm_lb76;
                        }
gm_lb86:;
                        goto gm_lb75;
                    }
gm_lb76:;
                    void * t682 = gm_l0;
                    gm_tl874t2atnlh3 t683 = gm_l3;
                    gm_b16_8 t684;
                    GM_ST(void *, (uint8_t *)&t684, (void *)(gm_safll42cn0mu7));
                    GM_ST(uintptr_t, (uint8_t *)&t684 + 8, (uintptr_t)(30));
                    gm_b0_1 t685 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t682, t683, t684);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t686 = gm_l0;
                    void * t687 = GM_LD(void *, (((uint8_t *)t686) + 384));
                    gm_tl874t2atnlh3 t688 = gm_l3;
                    void * t689 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t687, t688);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t689;
                    goto gm_fret;
                }
gm_lb75:;
            }
            {
                {
                    uint8_t t690 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t691 = (uint8_t)(t690 == ((uint8_t)49ULL));
                    if (!t691) {
                        goto gm_lb87;
                    }
                    void * t692 = gm_l0;
                    void * t693 = GM_LD(void *, (((uint8_t *)t692) + 384));
                    gm_tl874t2atnlh3 t694 = gm_l3;
                    void * t695 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t693, t694);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t695;
                    goto gm_fret;
                }
gm_lb87:;
                {
                    uint8_t t696 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t697 = (uint8_t)(t696 == ((uint8_t)48ULL));
                    if (!t697) {
                        goto gm_lb88;
                    }
                    {
                        memmove(((uint8_t *)&F.l54), ((((uint8_t *)t113) + 8) + 8), 56);
                    }
                    {
                        void * t698 = gm_l0;
                        gm_tl874t2atnlh3 t699 = gm_l3;
                        void * t700 = gm_f_intrinsic_usmsf3f((void *)NULL, cx, NULL, t698, &(*(gm_tet9guhev5r4u *)((uint8_t *)&F.l54)), t699);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t700;
                        goto gm_fret;
                    }
                }
gm_lb88:;
                {
                    uint8_t t701 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t702 = (uint8_t)(t701 == ((uint8_t)35ULL));
                    if (!t702) {
                        goto gm_lb89;
                    }
                    void * t703 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l55 = t703;
                    void * t704 = gm_l0;
                    void * t705 = gm_l55;
                    gm_tkn42u7na3t81 t706 = gm_l2;
                    gm_t1s75i08qtptd t707;
                    memset(&t707, 0, sizeof t707);
                    gm_tl874t2atnlh3 t708 = gm_l3;
                    void * t709 = gm_f_fn_literal_fiu78lb((void *)NULL, cx, NULL, t704, t705, t706, &t707, t708);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t709;
                    goto gm_fret;
                }
gm_lb89:;
                {
                    uint8_t t710 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t711 = (uint8_t)(t710 == ((uint8_t)36ULL));
                    if (!t711) {
                        goto gm_lb90;
                    }
                    void * t712 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l56 = t712;
                    void * t713 = gm_l0;
                    void * t714 = gm_l56;
                    gm_tkn42u7na3t81 t715;
                    memset(&t715, 0, sizeof t715);
                    gm_tl874t2atnlh3 t716 = gm_l3;
                    void * t717 = gm_f_handler_literal_avosuha((void *)NULL, cx, NULL, t713, t714, t715, t716);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t717;
                    goto gm_fret;
                }
gm_lb90:;
                {
                    uint8_t t718 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t719 = (uint8_t)(t718 == ((uint8_t)41ULL));
                    if (!t719) {
                        goto gm_lb91;
                    }
                    void * t720 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l57 = t720;
                    void * t721 = gm_l0;
                    void * t722 = gm_l57;
                    gm_tkn42u7na3t81 t723 = gm_l2;
                    void * t724 = gm_f_with_expr_vi78dtj((void *)NULL, cx, NULL, t721, t722, ((uint8_t)1), t723);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t724;
                    goto gm_fret;
                }
gm_lb91:;
                {
                    uint8_t t725 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t726 = (uint8_t)(t725 == ((uint8_t)47ULL));
                    if (!t726) {
                        goto gm_lb92;
                    }
                    gm_t3mf58gv9kf3n t727 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t113) + 8) + 8));
                    gm_l58 = t727;
                    void * t728 = gm_l0;
                    void * t729 = GM_LD(void *, ((uint8_t *)&gm_l58));
                    void * t730 = GM_LD(void *, (((uint8_t *)&gm_l58) + 8));
                    gm_tl874t2atnlh3 t731 = gm_l3;
                    void * t732 = gm_f_resume_expr_l33thg3((void *)NULL, cx, NULL, t728, t729, t730, t731);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t732;
                    goto gm_fret;
                }
gm_lb92:;
            }
            {
                {
                    uint8_t t733 = GM_LD(uint8_t, ((((uint8_t *)t113) + 8) + 0));
                    uint8_t t734 = (uint8_t)(t733 == ((uint8_t)11ULL));
                    if (!t734) {
                        goto gm_lb93;
                    }
                    void * t735 = GM_LD(void *, ((((uint8_t *)t113) + 8) + 8));
                    gm_l59 = t735;
                    void * t736 = gm_l0;
                    void * t737 = gm_l59;
                    gm_tkn42u7na3t81 t738;
                    memset(&t738, 0, sizeof t738);
                    void * t739 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t736, t737, t738);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l60 = t739;
                    void * t740 = gm_l0;
                    void * t741 = gm_l60;
                    void * t742 = gm_l59;
                    gm_tl874t2atnlh3 t743 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t742) + 80));
                    void * t744 = gm_f_elements_tuple_gdm5n6q((void *)NULL, cx, NULL, t740, t741, t743);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l82 = t744;
                    uint8_t t745 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l82)) != 0);
                    if (t745) {
                        void * t746 = GM_LD(void *, ((uint8_t *)&gm_l82));
                        gm_l81 = t746;
                    } else {
                        void * t747 = gm_l0;
                        void * t748 = GM_LD(void *, (((uint8_t *)t747) + 384));
                        gm_tl874t2atnlh3 t749 = gm_l3;
                        void * t750 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t748, t749);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l81 = t750;
                    }
                    void * t751 = gm_l81;
                    F.ret = t751;
                    goto gm_fret;
                }
gm_lb93:;
                {
                    void * t752 = gm_l0;
                    gm_tl874t2atnlh3 t753 = gm_l3;
                    void * t754 = gm_l1;
                    void * t755 = (void *)(((uint8_t *)t754) + 8);
                    gm_b16_8 t756 = gm_f_expr_kind_text_6rlftr8(t755);
                    void * t757 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t752, t753, t756);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t757;
                    goto gm_fret;
                }
gm_lb94:;
                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 13, 5);
            }
        }
gm_lb3:;
    }
    {
        void * t758 = gm_l61;
        F.ret = t758;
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
inline __attribute__((aligned(4))) void * gm_f_fn_ref_aqs2fl4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_fn_ref_aqs2fl4 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    GM_STACK_CHECK(&F, 328u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, (((uint8_t *)t5) + 384));
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 344));
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 344) + 8));
        uint32_t t11 = gm_l1;
        if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srch2l5nl06vsci, 385, 46);
        void * t12 = (void *)(((uint8_t *)t9) + (uintptr_t)t11 * 200);
        gm_tddtjfggdat0d t13;
        gm_f_fn_ty_qaih7ts((void *)&t13, (void *)NULL, cx, NULL, t6, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t53at80pfdus3 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)16ULL));
        GM_ST(gm_tddtjfggdat0d, ((uint8_t *)&t14 + 8), t13);
        gm_t88rcucg1b7uk t15 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t4, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t15;
    }
    {
        gm_t88rcucg1b7uk t16 = gm_l3;
        uint32_t t17 = gm_l1;
        gm_tl874t2atnlh3 t18 = gm_l2;
        gm_tmun1frmr8p8u t19;
        memset(&t19, 0, sizeof t19);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)25ULL));
        GM_ST(uint32_t, ((uint8_t *)&t19 + 8), t17);
        void * t20 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t16, &t19, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t20;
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
__attribute__((aligned(4))) void * gm_f_if_expr_tiak47t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3) {
    struct gm_fr_if_expr_tiak47t F;
    void * gm_l0; /* cx */
    void * gm_l1; /* i */
    uint8_t gm_l2; /* value_ */
    gm_tkn42u7na3t81 gm_l3; /* expect */
    uint8_t gm_l4; /* value */
    void * gm_l5; /* tys */
    void * gm_l9; /* else_ */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    gm_t08olq97rscn3 gm_l14; /* name */
    void * gm_l15; /* body */
    void * gm_l17; /* x */
    void * gm_l18; /* p */
    void * gm_l19; /* v */
    void * gm_l20; /* then */
    gm_t88rcucg1b7uk gm_l21; /* vt */
    gm_t88rcucg1b7uk gm_l22; /* err */
    uint8_t gm_l23; /* ok */
    void * gm_l24; /* q */
    uint32_t gm_l25; /* id */
    void * gm_l26; /* d */
    void * gm_l28; /* err_pat */
    gm_b16_8 gm_l29; /* c */
    void * gm_l30; /* b */
    gm_t88rcucg1b7uk gm_l32; /* ty */
    gm_t88rcucg1b7uk gm_l33; /* x */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    void * gm_l37; /* t */
    gm_tgqj9p927bnhp gm_l38; /* c */
    void * gm_l39; /* e */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* k */
    void * gm_l43; /* e */
    uint8_t gm_l44; /* all_never */
    void * gm_l45; /* e */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    void * gm_l48; /* t */
    gm_tgqj9p927bnhp gm_l49; /* c */
    gm_tgqj9p927bnhp gm_l50; /* c */
    void * gm_l51; /* then */
    void * gm_l52; /* d */
    uint64_t gm_l54; /* k */
    void * gm_l55; /* then */
    void * gm_l56; /* r */
    GM_STACK_CHECK(&F, 4237u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l57;
    uint8_t gm_l58;
    gm_tf9j5enq7gf67 gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    gm_tlr9dp305htm7 gm_l62;
    gm_t53at80pfdus3 gm_l63;
    gm_tkn42u7na3t81 gm_l64;
    {
        uint8_t t59 = gm_l2;
        if (t59) {
            void * t60 = gm_l1;
            {
                {
                    uint8_t t61 = (uint8_t)(((((uint8_t *)t60) + 16))[48] != 0);
                    if (t61) {
                        goto gm_lb2;
                    }
                    gm_l58 = ((uint8_t)0);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    gm_l58 = ((uint8_t)1);
                    goto gm_lb1;
                }
gm_lb3:;
                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 604, 25);
            }
gm_lb1:;
            uint8_t t62 = gm_l58;
            gm_l57 = t62;
        } else {
            gm_l57 = ((uint8_t)0);
        }
        uint8_t t63 = gm_l57;
        gm_l4 = t63;
        void * t64 = gm_l0;
        void * t65 = GM_LD(void *, (((uint8_t *)t64) + 384));
        void * t66 = (void *)(((uint8_t *)t65) + 8);
        gm_l5 = t66;
        gm_trqfvmjtt4sij t67;
        gm_f_list_uahmact((void *)&t67, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t67;
        gm_trqfvmjtt4sij t68;
        gm_f_list_s1kpkpr((void *)&t68, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t68;
        memset(&F.l8, 0, sizeof F.l8);
        gm_l9 = ((void *)0);
        void * t69 = gm_l1;
        gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)t69));
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
        gm_l10 = t71;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t72 = gm_l11;
                    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t74 = (t72 < t73);
                    if (!t74) {
                        goto gm_lb4;
                    }
                    {
                        {
                            uint64_t t75 = gm_l11;
                            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l10));
                            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint64_t t78 = gm_l11;
                            gm_tcuumjkg5eni6 t79 = GM_LD(gm_tcuumjkg5eni6, (((uint8_t *)t76) + (uintptr_t)t78 * 72));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l59 + 0), t75);
                            GM_ST(gm_tcuumjkg5eni6, ((uint8_t *)&gm_l59 + 8), t79);
                            {
                                {
                                    {
                                        {
                                            uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&gm_l59));
                                            gm_l12 = t80;
                                            memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l59) + 8), 72);
                                            void * t81 = gm_l0;
                                            gm_b0_1 t82 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t81);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                {
                                                    void * t83 = gm_l1;
                                                    uint8_t t84 = (uint8_t)(((((uint8_t *)t83) + 16))[48] != 0);
                                                    if (!t84) {
                                                        goto gm_lb10;
                                                    }
                                                    uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t83) + 16) + 0));
                                                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)1ULL));
                                                    if (!t86) {
                                                        goto gm_lb10;
                                                    }
                                                    memmove(((uint8_t *)&gm_l14), ((((uint8_t *)t83) + 16) + 8), 32);
                                                    void * t87 = GM_LD(void *, (((((uint8_t *)t83) + 16) + 8) + 32));
                                                    gm_l15 = t87;
                                                    uint64_t t88 = gm_l12;
                                                    uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                                                    if (o90) gm_trap("integer overflow in `+`", gm_srch2l5nl06vsci, 613, 48);
                                                    uint64_t t91 = r89;
                                                    void * t92 = gm_l1;
                                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)t92) + 8));
                                                    uint8_t t94 = ((t91 == t93));
                                                    if (!t94) {
                                                        goto gm_lb10;
                                                    }
                                                    uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                    uint8_t t96 = (!(t95 == ((uint64_t)1ULL)));
                                                    if (t96) {
                                                        gm_l60 = ((uint8_t)1);
                                                    } else {
                                                        void * t97 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t98, gm_srch2l5nl06vsci, 614, 46);
                                                        {
                                                            {
                                                                uint8_t t99 = GM_LD(uint8_t, ((((uint8_t *)t97) + (uintptr_t)((uint64_t)0ULL) * 80) + 0));
                                                                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                                                                if (!t100) {
                                                                    goto gm_lb12;
                                                                }
                                                                gm_l61 = ((uint8_t)0);
                                                                goto gm_lb11;
                                                            }
gm_lb12:;
                                                            {
                                                                gm_l61 = ((uint8_t)1);
                                                                goto gm_lb11;
                                                            }
gm_lb13:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 614, 46);
                                                        }
gm_lb11:;
                                                        uint8_t t101 = gm_l61;
                                                        gm_l60 = t101;
                                                    }
                                                    uint8_t t102 = gm_l60;
                                                    if (t102) {
                                                        void * t103 = gm_l0;
                                                        gm_tl874t2atnlh3 t104 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l13) + 16));
                                                        gm_b16_8 t105;
                                                        GM_ST(void *, (uint8_t *)&t105, (void *)(gm_s759q7smc97t0));
                                                        GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(74));
                                                        gm_b0_1 t106 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t103, t104, t105);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        void * t107 = gm_l0;
                                                        gm_f_pop_scope_g5j7o4e(t107);
                                                        void * t108 = gm_l0;
                                                        void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                                                        void * t110 = gm_l1;
                                                        gm_tl874t2atnlh3 t111 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t110) + 72));
                                                        void * t112 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t109, t111);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        F.ret = t112;
                                                        goto gm_fret;
                                                    }
                                                    {
                                                        {
                                                            void * t113 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                            uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t114)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t114, gm_srch2l5nl06vsci, 619, 30);
                                                            uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)t113) + (uintptr_t)((uint64_t)0ULL) * 80) + 0));
                                                            uint8_t t116 = (uint8_t)(t115 == ((uint8_t)0ULL));
                                                            if (!t116) {
                                                                goto gm_lb15;
                                                            }
                                                            memmove(((uint8_t *)&F.l16), ((((uint8_t *)t113) + (uintptr_t)((uint64_t)0ULL) * 80) + 8), 64);
                                                            void * t117 = GM_LD(void *, (((((uint8_t *)t113) + (uintptr_t)((uint64_t)0ULL) * 80) + 8) + 64));
                                                            gm_l17 = t117;
                                                            {
                                                                {
                                                                    void * t118 = gm_l0;
                                                                    void * t119 = (void *)((uint8_t *)&F.l16);
                                                                    void * t120 = gm_l17;
                                                                    gm_f_binding_cond_v86td9t((void *)&gm_l62, (void *)NULL, cx, NULL, t118, t119, t120);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                                                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)1ULL));
                                                                    if (!t122) {
                                                                        goto gm_lb17;
                                                                    }
                                                                    void * t123 = GM_LD(void *, (((uint8_t *)&gm_l62) + 8));
                                                                    gm_l18 = t123;
                                                                    void * t124 = GM_LD(void *, ((((uint8_t *)&gm_l62) + 8) + 8));
                                                                    gm_l19 = t124;
                                                                    void * t125 = gm_l0;
                                                                    void * t126 = (void *)(((uint8_t *)&F.l13) + 32);
                                                                    uint8_t t127 = gm_l4;
                                                                    gm_tkn42u7na3t81 t128 = gm_l3;
                                                                    void * t129 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t125, t126, t127, t128);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l20 = t129;
                                                                    void * t130 = gm_l0;
                                                                    gm_f_pop_scope_g5j7o4e(t130);
                                                                    void * t131 = gm_l0;
                                                                    void * t132 = (void *)(((uint8_t *)t131) + 440);
                                                                    void * t133 = gm_l0;
                                                                    void * t134 = GM_LD(void *, (((uint8_t *)t133) + 384));
                                                                    void * t135 = gm_l19;
                                                                    gm_t88rcucg1b7uk t136 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t135));
                                                                    gm_t88rcucg1b7uk t137 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t132, t134, t136);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_l21 = t137;
                                                                    {
                                                                        {
                                                                            {
                                                                                void * t138 = gm_l5;
                                                                                gm_t88rcucg1b7uk t139 = gm_l21;
                                                                                gm_f_kind_jcnt4hm((void *)&gm_l63, t138, GM_CONV(gm_csguankko4lmhd, t139));
                                                                            }
                                                                            uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l63) + 0));
                                                                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)14ULL));
                                                                            if (!t141) {
                                                                                goto gm_lb19;
                                                                            }
                                                                            gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l63) + 8));
                                                                            gm_l22 = t142;
                                                                            gm_l23 = ((uint8_t)0);
                                                                            {
                                                                                {
                                                                                    void * t143 = gm_l18;
                                                                                    uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)t143) + 8) + 0));
                                                                                    uint8_t t145 = (uint8_t)(t144 == ((uint8_t)6ULL));
                                                                                    if (!t145) {
                                                                                        goto gm_lb21;
                                                                                    }
                                                                                    void * t146 = GM_LD(void *, ((((uint8_t *)t143) + 8) + 8));
                                                                                    gm_l24 = t146;
                                                                                    void * t147 = gm_l0;
                                                                                    void * t148 = GM_LD(void *, (((uint8_t *)t147) + 384));
                                                                                    void * t149 = gm_l24;
                                                                                    uint8_t t150 = gm_f_irrefutable_lpkmeii((void *)NULL, cx, NULL, t148, t149);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_l23 = t150;
                                                                                    goto gm_lb20;
                                                                                }
gm_lb21:;
                                                                            }
gm_lb20:;
                                                                            uint8_t t151 = gm_l23;
                                                                            uint8_t t152 = (uint8_t)!t151;
                                                                            if (t152) {
                                                                                void * t153 = gm_l0;
                                                                                gm_tl874t2atnlh3 t154 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l16) + 48));
                                                                                gm_b16_8 t155;
                                                                                GM_ST(void *, (uint8_t *)&t155, (void *)(gm_s01kpv06m7g4n));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(65));
                                                                                gm_b0_1 t156 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t153, t154, t155);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                            }
                                                                            void * t157 = gm_l0;
                                                                            gm_b0_1 t158 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t157);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t159 = gm_l0;
                                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                                                                            gm_t88rcucg1b7uk t161 = gm_l22;
                                                                            gm_tl874t2atnlh3 t162 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l14) + 16));
                                                                            uint32_t t163 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t159, t160, t161, ((uint8_t)0), t162);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_l25 = t163;
                                                                            void * t164 = gm_l0;
                                                                            void * t165 = GM_LD(void *, ((uint8_t *)t164));
                                                                            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t164) + 8));
                                                                            uint32_t t167 = gm_l25;
                                                                            if ((uintptr_t)t167 >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)t167, t166, gm_srch2l5nl06vsci, 633, 13);
                                                                            gm_t9qkh0rsooc8d t168;
                                                                            GM_ST(uint8_t, ((uint8_t *)&t168 + 0), ((uint8_t)2ULL));
                                                                            GM_ST(gm_t9qkh0rsooc8d, ((((uint8_t *)t165) + (uintptr_t)t167 * 40) + 36), t168);
                                                                            {
                                                                                void * t169 = gm_l0;
                                                                                gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                                                                                uint32_t t171 = gm_l25;
                                                                                gm_tl874t2atnlh3 t172 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l14) + 16));
                                                                                gm_ta6d02vm4prht t173;
                                                                                memset(&t173, 0, sizeof t173);
                                                                                GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)0ULL));
                                                                                GM_ST(uint32_t, ((uint8_t *)&t173 + 8), t171);
                                                                                gm_b0_1 t174 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t169, t170, &t173, t172);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                            }
                                                                            void * t175 = gm_l0;
                                                                            void * t176 = gm_l15;
                                                                            uint8_t t177 = gm_l4;
                                                                            if (t177) {
                                                                                gm_tkn42u7na3t81 t178 = gm_l3;
                                                                                gm_l64 = t178;
                                                                            } else {
                                                                                gm_tkn42u7na3t81 t179;
                                                                                memset(&t179, 0, sizeof t179);
                                                                                gm_l64 = t179;
                                                                            }
                                                                            gm_tkn42u7na3t81 t180 = gm_l64;
                                                                            void * t181 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t175, t176, t180);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_l26 = t181;
                                                                            void * t182 = gm_l0;
                                                                            gm_f_pop_scope_g5j7o4e(t182);
                                                                            {
                                                                                {
                                                                                    uint8_t t183 = gm_l4;
                                                                                    uint8_t t184 = (uint8_t)!t183;
                                                                                    if (!t184) {
                                                                                        goto gm_lb23;
                                                                                    }
                                                                                    {
                                                                                        void * t185 = gm_l5;
                                                                                        void * t186 = gm_l26;
                                                                                        gm_t88rcucg1b7uk t187 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t186));
                                                                                        gm_t53at80pfdus3 t188;
                                                                                        gm_f_kind_jcnt4hm((void *)&t188, t185, GM_CONV(gm_csguankko4lmhd, t187));
                                                                                        uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&t188) + 0));
                                                                                        uint8_t t190 = (uint8_t)(!(t189 == ((uint8_t)5ULL)));
                                                                                        if (!t190) {
                                                                                            goto gm_lb23;
                                                                                        }
                                                                                    }
                                                                                    {
                                                                                        gm_trqfvmjtt4sij t191;
                                                                                        gm_f_list_ir0h3tc_2((void *)&t191, (void *)NULL, cx, NULL);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                        F.l27 = t191;
                                                                                    }
                                                                                    {
                                                                                        void * t192 = (void *)((uint8_t *)&F.l27);
                                                                                        void * t193 = gm_l26;
                                                                                        gm_trcmmd12cefb1 t194;
                                                                                        GM_ST(uint8_t, (uint8_t *)&t194 + 1, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&t194 + 2, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&t194 + 4, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&t194 + 16, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&t194 + 24, 0);
                                                                                        GM_ST(uint8_t, ((uint8_t *)&t194 + 0), ((uint8_t)4ULL));
                                                                                        GM_ST(void *, ((uint8_t *)&t194 + 8), t193);
                                                                                        gm_b0_1 t195 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t192, &t194);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                    }
                                                                                    void * t196 = gm_l0;
                                                                                    void * t197 = GM_LD(void *, (((uint8_t *)t196) + 384));
                                                                                    gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                                                                    void * t199 = gm_l26;
                                                                                    gm_tl874t2atnlh3 t200 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t199) + 72));
                                                                                    void * t201 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t197, t198, t200);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    gm_l26 = t201;
                                                                                    goto gm_lb22;
                                                                                }
gm_lb23:;
                                                                            }
gm_lb22:;
                                                                            {
                                                                                gm_t88rcucg1b7uk t202 = gm_l21;
                                                                                gm_t88rcucg1b7uk t203 = gm_l22;
                                                                                uint32_t t204 = gm_l25;
                                                                                gm_tl874t2atnlh3 t205 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l14) + 16));
                                                                                gm_tb38v5s9j1r32 t206;
                                                                                memset(&t206, 0, sizeof t206);
                                                                                GM_ST(uint8_t, ((uint8_t *)&t206 + 0), ((uint8_t)1ULL));
                                                                                GM_ST(uint32_t, ((uint8_t *)&t206 + 8), t204);
                                                                                void * t207 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t203, &t206, t205);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_tl874t2atnlh3 t208 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l14) + 16));
                                                                                gm_tb38v5s9j1r32 t209;
                                                                                memset(&t209, 0, sizeof t209);
                                                                                GM_ST(uint8_t, ((uint8_t *)&t209 + 0), ((uint8_t)7ULL));
                                                                                GM_ST(void *, ((uint8_t *)&t209 + 8), t207);
                                                                                void * t210 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t202, &t209, t208);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_l28 = t210;
                                                                            }
                                                                            {
                                                                                void * t211 = gm_l19;
                                                                                void * t212 = gm_l18;
                                                                                void * t213 = gm_l20;
                                                                                void * t214 = gm_l28;
                                                                                gm_tgqj9p927bnhp t215;
                                                                                GM_ST(void *, ((uint8_t *)&t215 + 0), t211);
                                                                                GM_ST(void *, ((uint8_t *)&t215 + 8), t212);
                                                                                GM_ST(void *, ((uint8_t *)&t215 + 16), t213);
                                                                                GM_ST(void *, ((uint8_t *)&t215 + 24), t214);
                                                                                GM_ST(uint8_t, (uint8_t *)&F.l8 + 33, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&F.l8 + 34, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&F.l8 + 36, 0);
                                                                                GM_ST(gm_tgqj9p927bnhp, ((uint8_t *)&F.l8), t215);
                                                                                ((uint8_t *)&F.l8)[32] = 1;
                                                                            }
                                                                            void * t216 = gm_l26;
                                                                            gm_l9 = t216;
                                                                            goto gm_lb6;
                                                                        }
gm_lb19:;
                                                                        void * t217 = gm_l5;
                                                                        gm_t88rcucg1b7uk t218 = gm_l21;
                                                                        uint8_t t219 = gm_f_is_error_8k27gd1(t217, GM_CONV(gm_csguankko4lmhd, t218));
                                                                        uint8_t t220 = (uint8_t)!t219;
                                                                        if (t220) {
                                                                            void * t221 = gm_l0;
                                                                            void * t222 = gm_l17;
                                                                            gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t222) + 80));
                                                                            void * t224 = gm_l0;
                                                                            gm_t88rcucg1b7uk t225 = gm_l21;
                                                                            gm_b16_8 t226 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t224, t225);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_tnpifv20irnph t227;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t227 + 0), t226);
                                                                            gm_b16_8 t228 = gm_f_format_32r56ja((void *)NULL, cx, NULL, t227);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&t228));
                                                                            gm_b0_1 t230 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t221, t223, t229);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        void * t231 = gm_l0;
                                                                        void * t232 = GM_LD(void *, (((uint8_t *)t231) + 384));
                                                                        void * t233 = gm_l1;
                                                                        gm_tl874t2atnlh3 t234 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t233) + 72));
                                                                        void * t235 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t232, t234);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        F.ret = t235;
                                                                        goto gm_fret;
                                                                    }
gm_lb18:;
                                                                }
gm_lb17:;
                                                                void * t236 = gm_l0;
                                                                void * t237 = GM_LD(void *, (((uint8_t *)t236) + 384));
                                                                void * t238 = gm_l1;
                                                                gm_tl874t2atnlh3 t239 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t238) + 72));
                                                                void * t240 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t237, t239);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                F.ret = t240;
                                                                goto gm_fret;
                                                            }
gm_lb16:;
                                                        }
gm_lb15:;
                                                        void * t241 = gm_l0;
                                                        void * t242 = GM_LD(void *, (((uint8_t *)t241) + 384));
                                                        void * t243 = gm_l1;
                                                        gm_tl874t2atnlh3 t244 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t243) + 72));
                                                        void * t245 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t242, t244);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        F.ret = t245;
                                                        goto gm_fret;
                                                    }
gm_lb14:;
                                                }
gm_lb10:;
                                            }
gm_lb9:;
                                        }
                                        {
                                            void * t246 = gm_l0;
                                            void * t247 = (void *)((uint8_t *)&F.l13);
                                            gm_b16_8 t248 = gm_f_cond_99ajlhk((void *)NULL, cx, NULL, t246, t247);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l29 = t248;
                                            void * t249 = gm_l0;
                                            void * t250 = (void *)(((uint8_t *)&F.l13) + 32);
                                            uint8_t t251 = gm_l4;
                                            gm_tkn42u7na3t81 t252 = gm_l3;
                                            void * t253 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t249, t250, t251, t252);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l30 = t253;
                                            void * t254 = gm_l0;
                                            gm_f_pop_scope_g5j7o4e(t254);
                                            void * t255 = (void *)((uint8_t *)&F.l6);
                                            gm_b16_8 t256 = gm_l29;
                                            gm_b0_1 t257 = gm_f_push_1voul2a((void *)NULL, cx, NULL, t255, t256);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t258 = (void *)((uint8_t *)&F.l7);
                                            void * t259 = gm_l30;
                                            gm_b0_1 t260 = gm_f_push_pf02nv6((void *)NULL, cx, NULL, t258, t259);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb7;
                                        }
                                    }
gm_lb8:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 611, 5);
                                }
                            }
gm_lb7:;
                        }
                    }
gm_lb6:;
                }
                {
                    uint64_t t261 = gm_l11;
                    uint64_t r262; bool o263 = __builtin_add_overflow(t261, ((uint64_t)1ULL), &r262);
                    uint64_t t264 = r262;
                    gm_l11 = t264;
                }
            }
        }
gm_lb4:;
    }
    {
        {
            {
                void * t265 = gm_l1;
                uint8_t t266 = (uint8_t)(((((uint8_t *)t265) + 16))[48] != 0);
                if (!t266) {
                    goto gm_lb25;
                }
                uint8_t t267 = GM_LD(uint8_t, ((((uint8_t *)t265) + 16) + 0));
                uint8_t t268 = (uint8_t)(t267 == ((uint8_t)0ULL));
                if (!t268) {
                    goto gm_lb25;
                }
                memmove(((uint8_t *)&F.l31), ((((uint8_t *)t265) + 16) + 8), 40);
                void * t269 = gm_l0;
                void * t270 = (void *)((uint8_t *)&F.l31);
                uint8_t t271 = gm_l4;
                gm_tkn42u7na3t81 t272 = gm_l3;
                void * t273 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t269, t270, t271, t272);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t273;
                goto gm_lb24;
            }
gm_lb25:;
        }
gm_lb24:;
        void * t274 = gm_l5;
        gm_t88rcucg1b7uk t275 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t274);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l32 = t275;
        uint8_t t276 = gm_l4;
        if (t276) {
            {
                {
                    uint8_t t277 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                    if (!t277) {
                        goto gm_lb27;
                    }
                    gm_t88rcucg1b7uk t278 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
                    gm_l33 = t278;
                    gm_t88rcucg1b7uk t279 = gm_l33;
                    gm_l32 = t279;
                    goto gm_lb26;
                }
gm_lb27:;
                gm_trqfvmjtt4sij t280;
                gm_f_list_nof7vfj((void *)&t280, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l34 = t280;
                gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_l35 = t281;
                gm_l36 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t282 = gm_l36;
                        uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                        uint8_t t284 = (t282 < t283);
                        if (!t284) {
                            goto gm_lb28;
                        }
                        {
                            void * t285 = GM_LD(void *, ((uint8_t *)&gm_l35));
                            uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                            uint64_t t287 = gm_l36;
                            {
                                {
                                    void * t288 = GM_LD(void *, (((uint8_t *)t285) + (uintptr_t)t287 * 8));
                                    gm_l37 = t288;
                                    void * t289 = (void *)((uint8_t *)&F.l34);
                                    void * t290 = gm_l37;
                                    gm_t88rcucg1b7uk t291 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t290));
                                    gm_b0_1 t292 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t289, t291);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb31;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 662, 13);
                            }
gm_lb31:;
                        }
gm_lb30:;
                        uint64_t t293 = gm_l36;
                        uint64_t r294; bool o295 = __builtin_add_overflow(t293, ((uint64_t)1ULL), &r294);
                        uint64_t t296 = r294;
                        gm_l36 = t296;
                    }
                }
gm_lb28:;
                {
                    {
                        uint8_t t297 = (uint8_t)((((uint8_t *)&F.l8))[32] != 0);
                        if (!t297) {
                            goto gm_lb34;
                        }
                        memmove(((uint8_t *)&gm_l38), ((uint8_t *)&F.l8), 32);
                        void * t298 = (void *)((uint8_t *)&F.l34);
                        void * t299 = GM_LD(void *, (((uint8_t *)&gm_l38) + 16));
                        gm_t88rcucg1b7uk t300 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t299));
                        gm_b0_1 t301 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t298, t300);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb33;
                    }
gm_lb34:;
                }
gm_lb33:;
                {
                    {
                        uint8_t t302 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                        if (!t302) {
                            goto gm_lb36;
                        }
                        void * t303 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        gm_l39 = t303;
                        void * t304 = (void *)((uint8_t *)&F.l34);
                        void * t305 = gm_l39;
                        gm_t88rcucg1b7uk t306 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t305));
                        gm_b0_1 t307 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t304, t306);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb35;
                    }
gm_lb36:;
                }
gm_lb35:;
                void * t308 = gm_l0;
                gm_b16_8 t309 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
                gm_t88rcucg1b7uk t311 = gm_f_join_type_cck70vp((void *)NULL, cx, NULL, t308, t310);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l32 = t311;
            }
gm_lb26:;
            gm_l41 = ((uint64_t)0ULL);
            uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
            gm_l40 = t312;
            {
                for (;;) {
                    uint64_t t313 = gm_l41;
                    uint64_t t314 = gm_l40;
                    uint8_t t315 = (t313 < t314);
                    if (!t315) {
                        goto gm_lb37;
                    }
                    {
                        {
                            {
                                uint64_t t316 = gm_l41;
                                gm_l42 = t316;
                                void * t317 = GM_LD(void *, ((uint8_t *)&F.l7));
                                uint64_t t318 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                uint64_t t319 = gm_l42;
                                if ((uintptr_t)t319 >= (uintptr_t)(t318)) gm_trap_index((uintptr_t)t319, t318, gm_srch2l5nl06vsci, 667, 33);
                                void * t320 = gm_l0;
                                void * t321 = GM_LD(void *, ((uint8_t *)&F.l7));
                                uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                uint64_t t323 = gm_l42;
                                if ((uintptr_t)t323 >= (uintptr_t)(t322)) gm_trap_index((uintptr_t)t323, t322, gm_srch2l5nl06vsci, 667, 59);
                                void * t324 = GM_LD(void *, (((uint8_t *)t321) + (uintptr_t)t323 * 8));
                                gm_t88rcucg1b7uk t325 = gm_l32;
                                void * t326 = gm_f_join_branch_anseitf((void *)NULL, cx, NULL, t320, t324, t325);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(void *, (((uint8_t *)t317) + (uintptr_t)t319 * 8), t326);
                                goto gm_lb40;
                            }
gm_lb41:;
                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 667, 9);
                        }
gm_lb40:;
                    }
gm_lb39:;
                    uint64_t t327 = gm_l41;
                    uint64_t r328; bool o329 = __builtin_add_overflow(t327, ((uint64_t)1ULL), &r328);
                    uint64_t t330 = r328;
                    gm_l41 = t330;
                }
            }
gm_lb37:;
            {
                {
                    uint8_t t331 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                    if (!t331) {
                        goto gm_lb43;
                    }
                    void * t332 = GM_LD(void *, ((uint8_t *)&gm_l9));
                    gm_l43 = t332;
                    void * t333 = gm_l0;
                    void * t334 = gm_l43;
                    gm_t88rcucg1b7uk t335 = gm_l32;
                    void * t336 = gm_f_join_branch_anseitf((void *)NULL, cx, NULL, t333, t334, t335);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t336;
                    goto gm_lb42;
                }
gm_lb43:;
            }
gm_lb42:;
        } else {
            gm_l44 = ((uint8_t)0);
            {
                {
                    uint8_t t337 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                    if (!t337) {
                        goto gm_lb45;
                    }
                    void * t338 = GM_LD(void *, ((uint8_t *)&gm_l9));
                    gm_l45 = t338;
                    {
                        void * t339 = gm_l5;
                        void * t340 = gm_l45;
                        gm_t88rcucg1b7uk t341 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t340));
                        gm_t53at80pfdus3 t342;
                        gm_f_kind_jcnt4hm((void *)&t342, t339, GM_CONV(gm_csguankko4lmhd, t341));
                        uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&t342) + 0));
                        uint8_t t344 = (uint8_t)((t343 == ((uint8_t)5ULL)));
                        gm_t53at80pfdus3 t345;
                        memset(&t345, 0, sizeof t345);
                        GM_ST(uint8_t, ((uint8_t *)&t345 + 0), ((uint8_t)5ULL));
                        gm_l44 = t344;
                    }
                    goto gm_lb44;
                }
gm_lb45:;
            }
gm_lb44:;
            gm_b16_8 t346 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_l46 = t346;
            gm_l47 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t347 = gm_l47;
                    uint64_t t348 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                    uint8_t t349 = (t347 < t348);
                    if (!t349) {
                        goto gm_lb46;
                    }
                    {
                        void * t350 = GM_LD(void *, ((uint8_t *)&gm_l46));
                        uint64_t t351 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                        uint64_t t352 = gm_l47;
                        {
                            {
                                void * t353 = GM_LD(void *, (((uint8_t *)t350) + (uintptr_t)t352 * 8));
                                gm_l48 = t353;
                                {
                                    void * t354 = gm_l5;
                                    void * t355 = gm_l48;
                                    gm_t88rcucg1b7uk t356 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t355));
                                    gm_t53at80pfdus3 t357;
                                    gm_f_kind_jcnt4hm((void *)&t357, t354, GM_CONV(gm_csguankko4lmhd, t356));
                                    uint8_t t358 = GM_LD(uint8_t, (((uint8_t *)&t357) + 0));
                                    uint8_t t359 = (uint8_t)(!(t358 == ((uint8_t)5ULL)));
                                    gm_t53at80pfdus3 t360;
                                    memset(&t360, 0, sizeof t360);
                                    GM_ST(uint8_t, ((uint8_t *)&t360 + 0), ((uint8_t)5ULL));
                                    if (t359) {
                                        gm_l44 = ((uint8_t)0);
                                    }
                                }
                                goto gm_lb49;
                            }
gm_lb50:;
                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 672, 9);
                        }
gm_lb49:;
                    }
gm_lb48:;
                    uint64_t t361 = gm_l47;
                    uint64_t r362; bool o363 = __builtin_add_overflow(t361, ((uint64_t)1ULL), &r362);
                    uint64_t t364 = r362;
                    gm_l47 = t364;
                }
            }
gm_lb46:;
            {
                {
                    uint8_t t365 = (uint8_t)((((uint8_t *)&F.l8))[32] != 0);
                    if (!t365) {
                        goto gm_lb52;
                    }
                    {
                        memmove(((uint8_t *)&gm_l49), ((uint8_t *)&F.l8), 32);
                    }
                    {
                        void * t366 = gm_l5;
                        void * t367 = GM_LD(void *, (((uint8_t *)&gm_l49) + 16));
                        gm_t88rcucg1b7uk t368 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t367));
                        gm_t53at80pfdus3 t369;
                        gm_f_kind_jcnt4hm((void *)&t369, t366, GM_CONV(gm_csguankko4lmhd, t368));
                        uint8_t t370 = GM_LD(uint8_t, (((uint8_t *)&t369) + 0));
                        uint8_t t371 = (uint8_t)(!(t370 == ((uint8_t)5ULL)));
                        if (!t371) {
                            goto gm_lb52;
                        }
                    }
                    gm_l44 = ((uint8_t)0);
                    goto gm_lb51;
                }
gm_lb52:;
            }
gm_lb51:;
            uint8_t t372 = gm_l44;
            if (t372) {
                void * t373 = gm_l5;
                gm_t88rcucg1b7uk t374 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t373);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l32 = t374;
            }
        }
    }
    {
        {
            {
                uint8_t t375 = (uint8_t)((((uint8_t *)&F.l8))[32] != 0);
                if (!t375) {
                    goto gm_lb54;
                }
                {
                    memmove(((uint8_t *)&gm_l50), ((uint8_t *)&F.l8), 32);
                }
                uint8_t t376 = gm_l4;
                if (t376) {
                    void * t377 = gm_l0;
                    void * t378 = GM_LD(void *, (((uint8_t *)&gm_l50) + 16));
                    gm_t88rcucg1b7uk t379 = gm_l32;
                    void * t380 = gm_f_join_branch_anseitf((void *)NULL, cx, NULL, t377, t378, t379);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l51 = t380;
                } else {
                    void * t381 = GM_LD(void *, (((uint8_t *)&gm_l50) + 16));
                    gm_l51 = t381;
                }
                uint8_t t382 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
                if (t382) {
                    void * t383 = GM_LD(void *, ((uint8_t *)&gm_l9));
                    gm_l52 = t383;
                } else {
                    void * t384 = gm_l0;
                    void * t385 = GM_LD(void *, (((uint8_t *)t384) + 384));
                    void * t386 = gm_l1;
                    gm_tl874t2atnlh3 t387 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t386) + 72));
                    void * t388 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t385, t387);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t388;
                    goto gm_fret;
                }
                {
                    gm_trqfvmjtt4sij t389;
                    gm_f_list_58nr42v_2((void *)&t389, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l53 = t389;
                }
                {
                    void * t390 = (void *)((uint8_t *)&F.l53);
                    void * t391 = GM_LD(void *, (((uint8_t *)&gm_l50) + 8));
                    void * t392 = gm_l51;
                    gm_tbbqefuhv2r8h t393;
                    GM_ST(void *, ((uint8_t *)&t393 + 0), t391);
                    GM_ST(void *, ((uint8_t *)&t393 + 8), ((void *)0));
                    GM_ST(void *, ((uint8_t *)&t393 + 16), t392);
                    gm_b0_1 t394 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t390, &t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t395 = (void *)((uint8_t *)&F.l53);
                    void * t396 = GM_LD(void *, (((uint8_t *)&gm_l50) + 24));
                    void * t397 = gm_l52;
                    gm_tbbqefuhv2r8h t398;
                    GM_ST(void *, ((uint8_t *)&t398 + 0), t396);
                    GM_ST(void *, ((uint8_t *)&t398 + 8), ((void *)0));
                    GM_ST(void *, ((uint8_t *)&t398 + 16), t397);
                    gm_b0_1 t399 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t395, &t398);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_t88rcucg1b7uk t400 = gm_l32;
                    void * t401 = GM_LD(void *, ((uint8_t *)&gm_l50));
                    gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)&F.l53));
                    gm_tkaapcii86udk t403;
                    GM_ST(void *, ((uint8_t *)&t403 + 0), t401);
                    GM_ST(gm_b16_8, ((uint8_t *)&t403 + 8), t402);
                    void * t404 = gm_l51;
                    gm_tl874t2atnlh3 t405 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t404) + 72));
                    gm_tmun1frmr8p8u t406;
                    memset(&t406, 0, sizeof t406);
                    GM_ST(uint8_t, ((uint8_t *)&t406 + 0), ((uint8_t)43ULL));
                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t406 + 8), t403);
                    void * t407 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t400, &t406, t405);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t407;
                }
                goto gm_lb53;
            }
gm_lb54:;
        }
gm_lb53:;
        uint64_t t408 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
        gm_l54 = t408;
        {
            for (;;) {
                uint64_t t409 = gm_l54;
                uint8_t t410 = (t409 > ((uint64_t)0ULL));
                if (!t410) {
                    goto gm_lb55;
                }
                {
                    uint64_t t411 = gm_l54;
                    uint64_t r412; bool o413 = __builtin_sub_overflow(t411, ((uint64_t)1ULL), &r412);
                    if (o413) gm_trap("integer overflow in `-`", gm_srch2l5nl06vsci, 689, 9);
                    uint64_t t414 = r412;
                    gm_l54 = t414;
                    void * t415 = GM_LD(void *, ((uint8_t *)&F.l7));
                    uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                    uint64_t t417 = gm_l54;
                    if ((uintptr_t)t417 >= (uintptr_t)(t416)) gm_trap_index((uintptr_t)t417, t416, gm_srch2l5nl06vsci, 690, 17);
                    void * t418 = GM_LD(void *, (((uint8_t *)t415) + (uintptr_t)t417 * 8));
                    gm_l55 = t418;
                    {
                        gm_t88rcucg1b7uk t419 = gm_l32;
                        void * t420 = GM_LD(void *, ((uint8_t *)&F.l6));
                        uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                        uint64_t t422 = gm_l54;
                        if ((uintptr_t)t422 >= (uintptr_t)(t421)) gm_trap_index((uintptr_t)t422, t421, gm_srch2l5nl06vsci, 691, 49);
                        gm_b16_8 t423 = GM_LD(gm_b16_8, (((uint8_t *)t420) + (uintptr_t)t422 * 16));
                        void * t424 = gm_l55;
                        void * t425 = gm_l9;
                        gm_trl2khmuphncd t426;
                        GM_ST(gm_b16_8, ((uint8_t *)&t426 + 0), t423);
                        GM_ST(void *, ((uint8_t *)&t426 + 16), t424);
                        GM_ST(void *, ((uint8_t *)&t426 + 24), t425);
                        void * t427 = gm_l55;
                        gm_tl874t2atnlh3 t428 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t427) + 72));
                        gm_tmun1frmr8p8u t429;
                        GM_ST(uint8_t, (uint8_t *)&t429 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t429 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t429 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t429 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t429 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t429 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)46ULL));
                        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t429 + 8), t426);
                        void * t430 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t419, &t429, t428);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t430;
                    }
                }
gm_lb57:;
            }
        }
gm_lb55:;
    }
    {
        uint8_t t431 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l9)) != 0);
        if (t431) {
            void * t432 = GM_LD(void *, ((uint8_t *)&gm_l9));
            gm_l56 = t432;
        } else {
            void * t433 = gm_l0;
            void * t434 = GM_LD(void *, (((uint8_t *)t433) + 384));
            void * t435 = gm_l1;
            gm_tl874t2atnlh3 t436 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t435) + 72));
            void * t437 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t434, t436);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l56 = t437;
        }
        void * t438 = gm_l56;
        void * t439 = gm_l1;
        gm_tl874t2atnlh3 t440 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t439) + 72));
        GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t438) + 72), t440);
        void * t441 = gm_l56;
        F.ret = t441;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_part_7kb7erm(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_index_of_part_7kb7erm F;
    gm_b16_8 gm_l0; /* parts */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t3gcf8sa6b1tu gm_l6;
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
                {
                    uint64_t t11 = gm_l3;
                    void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t14 = gm_l3;
                    gm_tm7a6rksvs6n5 t15 = GM_LD(gm_tm7a6rksvs6n5, (((uint8_t *)t12) + (uintptr_t)t14 * 48));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t11);
                    GM_ST(gm_tm7a6rksvs6n5, ((uint8_t *)&gm_l6 + 8), t15);
                }
                {
                    {
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t16;
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l6) + 8), 48);
                        }
                        {
                            gm_b16_8 t17 = gm_l1;
                            gm_th2lqbo77pvsc t18;
                            GM_ST(uint8_t, (uint8_t *)&t18 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t18 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t18 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t18), t17);
                            ((uint8_t *)&t18)[16] = 1;
                            gm_th2lqbo77pvsc t19 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&F.l5));
                            uint8_t t20 = (gm_eq0ogca82g1f(((uint8_t *)&t19), ((uint8_t *)&t18)));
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
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 583, 5);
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
extern __attribute__((aligned(4))) void * gm_f_join_branch_anseitf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_type_cck70vp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_join_type_cck70vp F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* branches */
    void * gm_l2; /* tys */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l6; /* t */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_t88rcucg1b7uk gm_l10; /* rt */
    uint8_t gm_l11; /* joins */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_t88rcucg1b7uk gm_l14; /* u0 */
    gm_t88rcucg1b7uk gm_l15; /* u */
    gm_t88rcucg1b7uk gm_l16; /* elem */
    GM_STACK_CHECK(&F, 853u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_th2lqbo77pvsc gm_l19;
    gm_tkn42u7na3t81 gm_l20;
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
    void * t26 = (void *)(((uint8_t *)t25) + 8);
    gm_l2 = t26;
    gm_trqfvmjtt4sij t27;
    gm_f_list_nof7vfj((void *)&t27, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t27;
    gm_b16_8 t28 = gm_l1;
    gm_l4 = t28;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l5;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t34 = gm_l5;
                {
                    {
                        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t32) + (uintptr_t)t34 * 4));
                        gm_l6 = t35;
                        {
                            void * t36 = gm_l2;
                            gm_t88rcucg1b7uk t37 = gm_l6;
                            gm_t53at80pfdus3 t38;
                            gm_f_kind_jcnt4hm((void *)&t38, t36, GM_CONV(gm_csguankko4lmhd, t37));
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&t38) + 0));
                            uint8_t t40 = (uint8_t)(!(t39 == ((uint8_t)5ULL)));
                            gm_t53at80pfdus3 t41;
                            memset(&t41, 0, sizeof t41);
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)5ULL));
                            if (t40) {
                                void * t42 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t43 = gm_l6;
                                gm_b0_1 t44 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 714, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l5;
            uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
            uint64_t t48 = r46;
            gm_l5 = t48;
        }
    }
gm_lb1:;
    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint8_t t50 = ((t49 == ((uint64_t)0ULL)));
    if (t50) {
        void * t51 = gm_l2;
        gm_t88rcucg1b7uk t52 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t52;
        goto gm_fret;
    }
    gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_l7 = t53;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t54 = gm_l8;
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t56 = (t54 < t55);
            if (!t56) {
                goto gm_lb6;
            }
            {
                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t59 = gm_l8;
                {
                    {
                        gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t57) + (uintptr_t)t59 * 4));
                        gm_l9 = t60;
                        void * t61 = gm_l0;
                        void * t62 = (void *)(((uint8_t *)t61) + 440);
                        void * t63 = gm_l0;
                        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 384));
                        gm_t88rcucg1b7uk t65 = gm_l9;
                        gm_t88rcucg1b7uk t66 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t62, t64, t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t66;
                        void * t67 = gm_l2;
                        gm_t88rcucg1b7uk t68 = gm_l10;
                        uint8_t t69 = gm_f_has_infer_3o82a0b(t67, GM_CONV(gm_csguankko4lmhd, t68));
                        if (t69) {
                            goto gm_lb8;
                        }
                        gm_l11 = ((uint8_t)1);
                        gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                        gm_l12 = t70;
                        gm_l13 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t71 = gm_l13;
                                uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint8_t t73 = (t71 < t72);
                                if (!t73) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t74 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t76 = gm_l13;
                                    {
                                        {
                                            gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t74) + (uintptr_t)t76 * 4));
                                            gm_l14 = t77;
                                            void * t78 = gm_l0;
                                            void * t79 = (void *)(((uint8_t *)t78) + 440);
                                            void * t80 = gm_l0;
                                            void * t81 = GM_LD(void *, (((uint8_t *)t80) + 384));
                                            gm_t88rcucg1b7uk t82 = gm_l14;
                                            gm_t88rcucg1b7uk t83 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t79, t81, t82);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l15 = t83;
                                            {
                                                {
                                                    gm_t88rcucg1b7uk t84 = gm_l15;
                                                    gm_t88rcucg1b7uk t85 = gm_l10;
                                                    uint8_t t86 = (!gm_eq9m6mvtmgde(((uint8_t *)&t84), ((uint8_t *)&t85)));
                                                    if (!t86) {
                                                        goto gm_lb17;
                                                    }
                                                    void * t87 = gm_l2;
                                                    gm_t88rcucg1b7uk t88 = gm_l15;
                                                    uint8_t t89 = gm_f_has_infer_3o82a0b(t87, GM_CONV(gm_csguankko4lmhd, t88));
                                                    if (t89) {
                                                        gm_l17 = ((uint8_t)1);
                                                    } else {
                                                        void * t90 = gm_l0;
                                                        gm_t88rcucg1b7uk t91 = gm_l15;
                                                        gm_t88rcucg1b7uk t92 = gm_l10;
                                                        gm_f_coercion_steps_ibqvhta((void *)&gm_l19, (void *)NULL, cx, NULL, t90, t91, t92);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        {
                                                            {
                                                                uint8_t t93 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                                                                if (t93) {
                                                                    goto gm_lb19;
                                                                }
                                                                gm_l18 = ((uint8_t)1);
                                                                goto gm_lb18;
                                                            }
gm_lb19:;
                                                            {
                                                                gm_l18 = ((uint8_t)0);
                                                                goto gm_lb18;
                                                            }
gm_lb20:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 724, 53);
                                                        }
gm_lb18:;
                                                        uint8_t t94 = gm_l18;
                                                        gm_l17 = t94;
                                                    }
                                                    uint8_t t95 = gm_l17;
                                                    if (!t95) {
                                                        goto gm_lb17;
                                                    }
                                                    gm_l11 = ((uint8_t)0);
                                                    goto gm_lb16;
                                                }
gm_lb17:;
                                            }
gm_lb16:;
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 722, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t96 = gm_l13;
                                uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)1ULL), &r97);
                                uint64_t t99 = r97;
                                gm_l13 = t99;
                            }
                        }
gm_lb11:;
                        uint8_t t100 = gm_l11;
                        if (t100) {
                            gm_t88rcucg1b7uk t101 = gm_l9;
                            F.ret = t101;
                            goto gm_fret;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 718, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t102 = gm_l8;
            uint64_t r103; bool o104 = __builtin_add_overflow(t102, ((uint64_t)1ULL), &r103);
            uint64_t t105 = r103;
            gm_l8 = t105;
        }
    }
gm_lb6:;
    {
        {
            void * t106 = gm_l0;
            gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
            gm_tkn42u7na3t81 t109 = gm_f_array_elem_join_clnoo81((void *)NULL, cx, NULL, t106, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l20 = t109;
            uint8_t t110 = (uint8_t)((((uint8_t *)&gm_l20))[4] != 0);
            if (!t110) {
                goto gm_lb22;
            }
            gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l20));
            gm_l16 = t111;
            void * t112 = gm_l2;
            gm_t88rcucg1b7uk t113 = gm_l16;
            gm_t88rcucg1b7uk t114 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t112, ((uint8_t)1), t113);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t114;
            goto gm_fret;
        }
gm_lb22:;
    }
gm_lb21:;
    void * t115 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t116, gm_srch2l5nl06vsci, 730, 12);
    gm_t88rcucg1b7uk t117 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t115) + (uintptr_t)((uint64_t)0ULL) * 4));
    F.ret = t117;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_len_value_t6b3fd0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_len_value_t6b3fd0 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* len */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    uint32_t gm_l4; /* p */
    void * gm_l5; /* v */
    gm_t428ue2u3hf5g gm_l6; /* k */
    gm_t9qkh0rsooc8d gm_l8; /* op */
    gm_t88rcucg1b7uk gm_l9; /* lhs */
    gm_t88rcucg1b7uk gm_l10; /* rhs */
    gm_ts6oqppjh0ba3 gm_l11; /* bop */
    void * gm_l12; /* l */
    void * gm_l13; /* r */
    GM_STACK_CHECK(&F, 1078u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l14;
    gm_t53at80pfdus3 gm_l15;
    gm_thrdpodrs8pgt gm_l16;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_l3 = t20;
    void * t21 = gm_l3;
    gm_t88rcucg1b7uk t22 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l15, t21, GM_CONV(gm_csguankko4lmhd, t22));
    {
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)19ULL));
            if (!t24) {
                goto gm_lb2;
            }
            uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l15) + 8));
            gm_l4 = t25;
            {
                void * t26 = gm_l0;
                uint32_t t27 = gm_l4;
                gm_t88rcucg1b7uk t28 = gm_f_value_param_ty_qrv22u4((void *)NULL, cx, NULL, t26, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t29 = gm_l4;
                gm_tl874t2atnlh3 t30 = gm_l2;
                gm_tmun1frmr8p8u t31;
                memset(&t31, 0, sizeof t31);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)8ULL));
                GM_ST(uint32_t, ((uint8_t *)&t31 + 8), t29);
                void * t32 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t28, &t31, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t32;
            }
            void * t33 = gm_l5;
            gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
            void * t35 = gm_l3;
            gm_t88rcucg1b7uk t36 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t37 = (gm_eq9m6mvtmgde(((uint8_t *)&t34), ((uint8_t *)&t36)));
            if (t37) {
                void * t38 = gm_l5;
                F.ret = t38;
                goto gm_fret;
            }
            {
                void * t39 = gm_l3;
                gm_t88rcucg1b7uk t40 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t41 = gm_l5;
                gm_tmn7n0n9raou5 t42;
                GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)0ULL));
                gm_t8jsc4n9vp2ib t43;
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t43 + 0), t42);
                GM_ST(void *, ((uint8_t *)&t43 + 8), t41);
                gm_tl874t2atnlh3 t44 = gm_l2;
                gm_tmun1frmr8p8u t45;
                memset(&t45, 0, sizeof t45);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)31ULL));
                GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t45 + 8), t43);
                void * t46 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t40, &t45, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t46;
                goto gm_fret;
            }
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)21ULL));
            if (!t48) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l15) + 8), 32);
            }
            {
                void * t49 = gm_l0;
                void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
                gm_t428ue2u3hf5g t51 = GM_LD(gm_t428ue2u3hf5g, ((uint8_t *)&gm_l6));
                gm_f_key_int_pqscuvn((void *)&gm_l16, (void *)NULL, cx, NULL, t50, &t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l16))[48] != 0);
            if (t52) {
                memmove(((uint8_t *)&F.l7), ((uint8_t *)&gm_l16), 48);
            } else {
                void * t53 = gm_l0;
                void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
                gm_tl874t2atnlh3 t55 = gm_l2;
                void * t56 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t54, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t56;
                goto gm_fret;
            }
            {
                void * t57 = gm_l3;
                gm_t88rcucg1b7uk t58 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tbci5ospk5nnn t59 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l7));
                gm_tl874t2atnlh3 t60 = gm_l2;
                gm_tmun1frmr8p8u t61;
                GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t61 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t61 + 8), t59);
                void * t62 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t58, &t61, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t62;
                goto gm_fret;
            }
        }
gm_lb3:;
        {
            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)22ULL));
            if (!t64) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t65 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l15) + 8));
            gm_l8 = t65;
            gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l15) + 8) + 4));
            gm_l9 = t66;
            gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l15) + 8) + 8));
            gm_l10 = t67;
            {
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)0ULL));
                    if (!t69) {
                        goto gm_lb6;
                    }
                    gm_t9qkh0rsooc8d t70;
                    GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t71;
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t71 + 1), t70);
                    gm_l11 = t71;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t73 = (uint8_t)(t72 == ((uint8_t)1ULL));
                    if (!t73) {
                        goto gm_lb7;
                    }
                    gm_t9qkh0rsooc8d t74;
                    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t75 + 1), t74);
                    gm_l11 = t75;
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)2ULL));
                    if (!t77) {
                        goto gm_lb8;
                    }
                    gm_t9qkh0rsooc8d t78;
                    GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t79;
                    GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t79 + 1), t78);
                    gm_l11 = t79;
                    goto gm_lb5;
                }
gm_lb8:;
                {
                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)5ULL));
                    if (!t81) {
                        goto gm_lb9;
                    }
                    gm_t9qkh0rsooc8d t82;
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)0ULL));
                    gm_ts6oqppjh0ba3 t83;
                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t83 + 1), t82);
                    gm_l11 = t83;
                    goto gm_lb5;
                }
gm_lb9:;
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)3ULL));
                    if (!t85) {
                        goto gm_lb10;
                    }
                    gm_ts6oqppjh0ba3 t86;
                    GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)4ULL));
                    gm_l11 = t86;
                    goto gm_lb5;
                }
gm_lb10:;
                {
                    uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t88 = (uint8_t)(t87 == ((uint8_t)4ULL));
                    if (!t88) {
                        goto gm_lb11;
                    }
                    gm_ts6oqppjh0ba3 t89;
                    GM_ST(uint8_t, (uint8_t *)&t89 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)5ULL));
                    gm_l11 = t89;
                    goto gm_lb5;
                }
gm_lb11:;
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)6ULL));
                    if (!t91) {
                        goto gm_lb12;
                    }
                    gm_ts6oqppjh0ba3 t92;
                    GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)6ULL));
                    gm_l11 = t92;
                    goto gm_lb5;
                }
gm_lb12:;
                {
                    uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t94 = (uint8_t)(t93 == ((uint8_t)7ULL));
                    if (!t94) {
                        goto gm_lb13;
                    }
                    gm_ts6oqppjh0ba3 t95;
                    GM_ST(uint8_t, (uint8_t *)&t95 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)7ULL));
                    gm_l11 = t95;
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)8ULL));
                    if (!t97) {
                        goto gm_lb14;
                    }
                    gm_ts6oqppjh0ba3 t98;
                    GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)8ULL));
                    gm_l11 = t98;
                    goto gm_lb5;
                }
gm_lb14:;
                {
                    uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t100 = (uint8_t)(t99 == ((uint8_t)9ULL));
                    if (!t100) {
                        goto gm_lb15;
                    }
                    gm_ts6oqppjh0ba3 t101;
                    GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)9ULL));
                    gm_l11 = t101;
                    goto gm_lb5;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 330, 30);
            }
gm_lb5:;
            void * t102 = gm_l0;
            gm_t88rcucg1b7uk t103 = gm_l9;
            gm_tl874t2atnlh3 t104 = gm_l2;
            void * t105 = gm_f_len_value_t6b3fd0((void *)NULL, cx, NULL, t102, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t105;
            void * t106 = gm_l0;
            gm_t88rcucg1b7uk t107 = gm_l10;
            gm_tl874t2atnlh3 t108 = gm_l2;
            void * t109 = gm_f_len_value_t6b3fd0((void *)NULL, cx, NULL, t106, t107, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l13 = t109;
            {
                void * t110 = gm_l3;
                gm_t88rcucg1b7uk t111 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t110);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_ts6oqppjh0ba3 t112 = gm_l11;
                void * t113 = gm_l12;
                void * t114 = gm_l13;
                gm_trl9d7m1k5lbd t115;
                GM_ST(uint16_t, (uint8_t *)&t115 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 0), t112);
                GM_ST(void *, ((uint8_t *)&t115 + 8), t113);
                GM_ST(void *, ((uint8_t *)&t115 + 16), t114);
                gm_tl874t2atnlh3 t116 = gm_l2;
                gm_tmun1frmr8p8u t117;
                memset(&t117, 0, sizeof t117);
                GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)29ULL));
                GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t117 + 8), t115);
                void * t118 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t111, &t117, t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t118;
                goto gm_fret;
            }
        }
gm_lb4:;
        {
            void * t119 = gm_l0;
            void * t120 = GM_LD(void *, (((uint8_t *)t119) + 384));
            gm_tl874t2atnlh3 t121 = gm_l2;
            void * t122 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t120, t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t122;
            goto gm_fret;
        }
gm_lb16:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 319, 5);
    }
gm_lb1:;
    void * t123 = gm_l14;
    F.ret = t123;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_name_blqdq2r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_name_blqdq2r F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l5; /* id */
    gm_t88rcucg1b7uk gm_l7; /* ty */
    uint32_t gm_l8; /* f */
    gm_t88rcucg1b7uk gm_l11; /* t */
    uint32_t gm_l12; /* pid */
    uint8_t gm_l16; /* mutable */
    uint32_t gm_l18; /* f */
    uint64_t gm_l19; /* d */
    uint8_t gm_l20; /* effect_param */
    gm_t88rcucg1b7uk gm_l21; /* t */
    uint32_t gm_l22; /* p */
    GM_STACK_CHECK(&F, 3101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ts06rfofvi8k9 gm_l23;
    gm_t9805qtonbsag gm_l24;
    gm_t98r5jebsjs4m gm_l25;
    gm_t9805qtonbsag gm_l26;
    gm_tf5srh4mp4b3i gm_l27;
    gm_tkn42u7na3t81 gm_l28;
    gm_t53at80pfdus3 gm_l29;
    {
        {
            {
                {
                    void * t27 = gm_l0;
                    gm_b16_8 t28 = gm_l1;
                    gm_f_lookup_local_at_ntm4scs((void *)&gm_l23, t27, t28);
                }
                uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l23))[120] != 0);
                if (!t29) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l23), 120);
                }
                {
                    {
                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
                        if (!t31) {
                            goto gm_lb4;
                        }
                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                        gm_l5 = t32;
                        {
                            void * t33 = gm_l0;
                            uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 112));
                            uint32_t t35 = gm_l5;
                            gm_f_local_at_p388mm4((void *)&F.l6, t33, t34, t35);
                        }
                        gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 16));
                        gm_l7 = t36;
                        void * t37 = gm_l0;
                        void * t38 = GM_LD(void *, (((uint8_t *)t37) + 384));
                        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 24));
                        gm_tl874t2atnlh3 t40 = gm_l3;
                        gm_b0_1 t41 = gm_f_note_local_use_h4lf1jh((void *)NULL, cx, NULL, t38, t39, t40);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 112));
                        void * t43 = gm_l0;
                        uint32_t t44 = gm_f_depth_fr7pn6n(t43);
                        uint8_t t45 = (t42 < t44);
                        if (t45) {
                            void * t46 = gm_l0;
                            uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 112));
                            gm_f_note_capture_0p0af7r(t46, t47);
                            gm_t88rcucg1b7uk t48 = gm_l7;
                            void * t49 = gm_l0;
                            uint32_t t50 = gm_f_depth_fr7pn6n(t49);
                            uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 112));
                            uint32_t r52; bool o53 = __builtin_sub_overflow(t50, t51, &r52);
                            if (o53) gm_trap("integer overflow in `-`", gm_srch2l5nl06vsci, 249, 46);
                            uint32_t t54 = r52;
                            uint32_t t55 = gm_l5;
                            gm_tcc1rq4n1avb2 t56;
                            GM_ST(uint32_t, ((uint8_t *)&t56 + 0), t54);
                            GM_ST(uint32_t, ((uint8_t *)&t56 + 4), t55);
                            gm_tl874t2atnlh3 t57 = gm_l3;
                            gm_tmun1frmr8p8u t58;
                            memset(&t58, 0, sizeof t58);
                            GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)15ULL));
                            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t58 + 8), t56);
                            void * t59 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t48, &t58, t57);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t59;
                            goto gm_fret;
                        }
                        {
                            gm_t88rcucg1b7uk t60 = gm_l7;
                            uint32_t t61 = gm_l5;
                            gm_tl874t2atnlh3 t62 = gm_l3;
                            gm_tmun1frmr8p8u t63;
                            memset(&t63, 0, sizeof t63);
                            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)14ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t63 + 8), t61);
                            void * t64 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t60, &t63, t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t64;
                            goto gm_fret;
                        }
                    }
gm_lb4:;
                    {
                        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t66 = (uint8_t)(t65 == ((uint8_t)3ULL));
                        if (!t66) {
                            goto gm_lb5;
                        }
                        uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 8));
                        gm_l8 = t67;
                        uint32_t t68 = gm_l8;
                        void * t69 = gm_l0;
                        gm_b16_8 t70 = GM_LD(gm_b16_8, (((uint8_t *)t69) + 1000));
                        uint8_t t71 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t70) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t70))) + i * 4, ((uint8_t *)&t68))) { t71 = 1; break; }
                        uint8_t t72 = (uint8_t)(t71);
                        if (t72) {
                            void * t73 = gm_l0;
                            gm_b16_8 t74 = gm_l1;
                            gm_tl874t2atnlh3 t75 = gm_l3;
                            gm_b0_1 t76 = gm_f_recursive_without_ret_48l31rm((void *)NULL, cx, NULL, t73, t74, t75);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t77 = gm_l0;
                            void * t78 = GM_LD(void *, (((uint8_t *)t77) + 384));
                            gm_tl874t2atnlh3 t79 = gm_l3;
                            void * t80 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t78, t79);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t80;
                            goto gm_fret;
                        }
                        void * t81 = gm_l0;
                        uint32_t t82 = gm_l8;
                        gm_b16_8 t83 = gm_l1;
                        gm_tkn42u7na3t81 t84 = gm_l2;
                        gm_tl874t2atnlh3 t85 = gm_l3;
                        void * t86 = gm_f_named_fn_value_b79g18s((void *)NULL, cx, NULL, t81, t82, t83, t84, t85);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t86;
                        goto gm_fret;
                    }
gm_lb5:;
                    {
                        uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t88 = (uint8_t)(t87 == ((uint8_t)1ULL));
                        if (!t88) {
                            goto gm_lb6;
                        }
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l4) + 8), 104);
                        void * t89 = gm_l0;
                        void * t90 = (void *)((uint8_t *)&F.l9);
                        gm_tl874t2atnlh3 t91 = gm_l3;
                        void * t92 = gm_f_untyped_literal_pfu1ft4((void *)NULL, cx, NULL, t89, t90, t91);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t92;
                        goto gm_fret;
                    }
gm_lb6:;
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)4ULL));
                        if (!t94) {
                            goto gm_lb7;
                        }
                        {
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)&F.l4) + 8), 40);
                        }
                        {
                            gm_t88rcucg1b7uk t95 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l10));
                            gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 8));
                            gm_tl874t2atnlh3 t97 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l10) + 24));
                            gm_t08olq97rscn3 t98;
                            GM_ST(uint32_t, (uint8_t *)&t98 + 28, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t96);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t98 + 16), t97);
                            gm_tl874t2atnlh3 t99 = gm_l3;
                            gm_tmun1frmr8p8u t100;
                            GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t100 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t100 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t100 + 40, 0);
                            GM_ST(uint64_t, (uint8_t *)&t100 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t100 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)13ULL));
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t100 + 8), t98);
                            void * t101 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t95, &t100, t99);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t101;
                            goto gm_fret;
                        }
                    }
gm_lb7:;
                    {
                        uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t103 = (uint8_t)(t102 == ((uint8_t)2ULL));
                        if (!t103) {
                            goto gm_lb8;
                        }
                        void * t104 = gm_l0;
                        gm_tl874t2atnlh3 t105 = gm_l3;
                        gm_b16_8 t106 = gm_l1;
                        gm_tnpifv20irnph t107;
                        GM_ST(gm_b16_8, ((uint8_t *)&t107 + 0), t106);
                        gm_b16_8 t108 = gm_f_format_vau3iu8((void *)NULL, cx, NULL, t107);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
                        gm_b0_1 t110 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t104, t105, t109);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t111 = gm_l0;
                        void * t112 = GM_LD(void *, (((uint8_t *)t111) + 384));
                        gm_tl874t2atnlh3 t113 = gm_l3;
                        void * t114 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t112, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t114;
                        goto gm_fret;
                    }
gm_lb8:;
                    {
                        uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                        uint8_t t116 = (uint8_t)(t115 == ((uint8_t)5ULL));
                        if (!t116) {
                            goto gm_lb9;
                        }
                        gm_t88rcucg1b7uk t117 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 8));
                        gm_l11 = t117;
                        void * t118 = gm_l0;
                        void * t119 = GM_LD(void *, (((uint8_t *)t118) + 384));
                        void * t120 = (void *)(((uint8_t *)t119) + 8);
                        gm_t88rcucg1b7uk t121 = gm_l11;
                        uint8_t t122 = gm_f_is_error_8k27gd1(t120, GM_CONV(gm_csguankko4lmhd, t121));
                        uint8_t t123 = (uint8_t)!t122;
                        if (t123) {
                            void * t124 = gm_l0;
                            gm_tl874t2atnlh3 t125 = gm_l3;
                            void * t126 = gm_l0;
                            gm_t88rcucg1b7uk t127 = gm_l11;
                            gm_b16_8 t128 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t126, t127);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t129;
                            GM_ST(gm_b16_8, ((uint8_t *)&t129 + 0), t128);
                            gm_b16_8 t130 = gm_f_format_r8e1h45((void *)NULL, cx, NULL, t129);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&t130));
                            gm_b0_1 t132 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t124, t125, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t133 = gm_l0;
                        void * t134 = GM_LD(void *, (((uint8_t *)t133) + 384));
                        gm_tl874t2atnlh3 t135 = gm_l3;
                        void * t136 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t134, t135);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t136;
                        goto gm_fret;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 241, 9);
                }
gm_lb3:;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                void * t137 = gm_l0;
                void * t138 = GM_LD(void *, (((uint8_t *)t137) + 384));
                gm_b16_8 t139 = gm_l1;
                gm_t9805qtonbsag t140 = gm_f_value_param_tof1h6t(t138, t139);
                gm_l24 = t140;
                uint8_t t141 = (uint8_t)((((uint8_t *)&gm_l24))[4] != 0);
                if (!t141) {
                    goto gm_lb11;
                }
                uint32_t t142 = GM_LD(uint32_t, ((uint8_t *)&gm_l24));
                gm_l12 = t142;
                void * t143 = gm_l0;
                uint32_t t144 = gm_l12;
                gm_t88rcucg1b7uk t145 = gm_f_value_param_ty_qrv22u4((void *)NULL, cx, NULL, t143, t144);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t146 = gm_l12;
                gm_tl874t2atnlh3 t147 = gm_l3;
                gm_tmun1frmr8p8u t148;
                memset(&t148, 0, sizeof t148);
                GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)8ULL));
                GM_ST(uint32_t, ((uint8_t *)&t148 + 8), t146);
                void * t149 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t145, &t148, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t149;
                goto gm_fret;
            }
gm_lb11:;
        }
gm_lb10:;
        {
            {
                {
                    void * t150 = gm_l0;
                    void * t151 = GM_LD(void *, (((uint8_t *)t150) + 384));
                    gm_b16_8 t152 = gm_l1;
                    gm_f_local_const_idpokjh((void *)&gm_l25, t151, t152);
                }
                uint8_t t153 = (uint8_t)((((uint8_t *)&gm_l25))[128] != 0);
                if (!t153) {
                    goto gm_lb13;
                }
                {
                    memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l25), 128);
                }
                {
                    {
                        uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)&F.l13) + 16) + 0));
                        uint8_t t155 = (uint8_t)(t154 == ((uint8_t)0ULL));
                        if (!t155) {
                            goto gm_lb15;
                        }
                        memmove(((uint8_t *)&F.l14), ((((uint8_t *)&F.l13) + 16) + 8), 104);
                        void * t156 = gm_l0;
                        void * t157 = (void *)((uint8_t *)&F.l14);
                        gm_tl874t2atnlh3 t158 = gm_l3;
                        void * t159 = gm_f_untyped_literal_pfu1ft4((void *)NULL, cx, NULL, t156, t157, t158);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t159;
                        goto gm_fret;
                    }
gm_lb15:;
                    {
                        uint8_t t160 = GM_LD(uint8_t, ((((uint8_t *)&F.l13) + 16) + 0));
                        uint8_t t161 = (uint8_t)(t160 == ((uint8_t)1ULL));
                        if (!t161) {
                            goto gm_lb16;
                        }
                        {
                            memmove(((uint8_t *)&F.l15), ((((uint8_t *)&F.l13) + 16) + 8), 40);
                        }
                        {
                            gm_t88rcucg1b7uk t162 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l15));
                            gm_b16_8 t163 = GM_LD(gm_b16_8, (((uint8_t *)&F.l15) + 8));
                            gm_tl874t2atnlh3 t164 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l15) + 24));
                            gm_t08olq97rscn3 t165;
                            GM_ST(uint32_t, (uint8_t *)&t165 + 28, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t163);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t165 + 16), t164);
                            gm_tl874t2atnlh3 t166 = gm_l3;
                            gm_tmun1frmr8p8u t167;
                            GM_ST(uint8_t, (uint8_t *)&t167 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t167 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t167 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t167 + 40, 0);
                            GM_ST(uint64_t, (uint8_t *)&t167 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t167 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)13ULL));
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t167 + 8), t165);
                            void * t168 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t162, &t167, t166);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t168;
                            goto gm_fret;
                        }
                    }
gm_lb16:;
                    {
                        uint8_t t169 = GM_LD(uint8_t, ((((uint8_t *)&F.l13) + 16) + 0));
                        uint8_t t170 = (uint8_t)(t169 == ((uint8_t)2ULL));
                        if (!t170) {
                            goto gm_lb17;
                        }
                        uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)&F.l13) + 16) + 8));
                        gm_l16 = t171;
                        uint8_t t172 = gm_l16;
                        if (t172) {
                            {
                                gm_tl874t2atnlh3 t173 = gm_l3;
                                gm_b16_8 t174 = gm_l1;
                                gm_tnpifv20irnph t175;
                                GM_ST(gm_b16_8, ((uint8_t *)&t175 + 0), t174);
                                gm_b16_8 t176 = gm_f_format_9hpfisf((void *)NULL, cx, NULL, t175);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
                                gm_t4gut2c9fj1kt t178;
                                gm_f_error_s6hn871((void *)&t178, (void *)NULL, cx, NULL, t173, t177);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l17 = t178;
                            }
                            void * t179 = (void *)((uint8_t *)&F.l17);
                            gm_b16_8 t180;
                            GM_ST(void *, (uint8_t *)&t180, (void *)(gm_safvj03783ie0));
                            GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(64));
                            gm_b0_1 t181 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t179, t180);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t182 = gm_l0;
                                void * t183 = GM_LD(void *, (((uint8_t *)t182) + 384));
                                gm_b0_1 t184 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t183, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l17)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        } else {
                            void * t185 = gm_l0;
                            gm_tl874t2atnlh3 t186 = gm_l3;
                            gm_b16_8 t187 = gm_l1;
                            gm_tnpifv20irnph t188;
                            GM_ST(gm_b16_8, ((uint8_t *)&t188 + 0), t187);
                            gm_b16_8 t189 = gm_f_format_t4rjetu((void *)NULL, cx, NULL, t188);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&t189));
                            gm_b0_1 t191 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t185, t186, t190);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t192 = gm_l0;
                        void * t193 = GM_LD(void *, (((uint8_t *)t192) + 384));
                        gm_tl874t2atnlh3 t194 = gm_l3;
                        void * t195 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t193, t194);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t195;
                        goto gm_fret;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 275, 9);
                }
gm_lb14:;
            }
gm_lb13:;
        }
gm_lb12:;
    }
    {
        {
            {
                void * t196 = gm_l0;
                void * t197 = GM_LD(void *, (((uint8_t *)t196) + 384));
                gm_b16_8 t198 = gm_l1;
                gm_t9805qtonbsag t199 = gm_f_local_fn_aji8qnd(t197, t198);
                gm_l26 = t199;
                uint8_t t200 = (uint8_t)((((uint8_t *)&gm_l26))[4] != 0);
                if (!t200) {
                    goto gm_lb19;
                }
                uint32_t t201 = GM_LD(uint32_t, ((uint8_t *)&gm_l26));
                gm_l18 = t201;
                void * t202 = gm_l0;
                uint32_t t203 = gm_l18;
                gm_tl874t2atnlh3 t204 = gm_l3;
                void * t205 = gm_f_fn_ref_aqs2fl4((void *)NULL, cx, NULL, t202, t203, t204);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t205;
                goto gm_fret;
            }
gm_lb19:;
        }
gm_lb18:;
        {
            {
                void * t206 = gm_l0;
                void * t207 = GM_LD(void *, (((uint8_t *)t206) + 384));
                void * t208 = gm_l0;
                uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)t208) + 392));
                gm_b16_8 t210 = gm_l1;
                gm_tf5srh4mp4b3i t211 = gm_f_lookup_module_name_cukfp7t((void *)NULL, cx, NULL, t207, t209, t210);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l27 = t211;
                uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l27))[8] != 0);
                if (!t212) {
                    goto gm_lb21;
                }
                uint64_t t213 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                gm_l19 = t213;
                void * t214 = gm_l0;
                uint64_t t215 = gm_l19;
                gm_b16_8 t216 = gm_l1;
                gm_tkn42u7na3t81 t217 = gm_l2;
                gm_tl874t2atnlh3 t218 = gm_l3;
                void * t219 = gm_f_decl_expr_lv2h8vf((void *)NULL, cx, NULL, t214, t215, t216, t217, t218);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t219;
                goto gm_fret;
            }
gm_lb21:;
        }
gm_lb20:;
        gm_l20 = ((uint8_t)0);
        {
            {
                void * t220 = gm_l0;
                void * t221 = GM_LD(void *, (((uint8_t *)t220) + 384));
                gm_b16_8 t222 = gm_l1;
                gm_tkn42u7na3t81 t223 = gm_f_type_param_3av4r8i(t221, t222);
                gm_l28 = t223;
                uint8_t t224 = (uint8_t)((((uint8_t *)&gm_l28))[4] != 0);
                if (!t224) {
                    goto gm_lb23;
                }
                gm_t88rcucg1b7uk t225 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l28));
                gm_l21 = t225;
                {
                    {
                        void * t226 = gm_l0;
                        void * t227 = GM_LD(void *, (((uint8_t *)t226) + 384));
                        void * t228 = (void *)(((uint8_t *)t227) + 8);
                        gm_t88rcucg1b7uk t229 = gm_l21;
                        gm_f_kind_jcnt4hm((void *)&gm_l29, t228, GM_CONV(gm_csguankko4lmhd, t229));
                        uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t231 = (uint8_t)(t230 == ((uint8_t)19ULL));
                        if (!t231) {
                            goto gm_lb25;
                        }
                        uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l22 = t232;
                        void * t233 = gm_l0;
                        void * t234 = GM_LD(void *, (((uint8_t *)t233) + 384));
                        uint32_t t235 = gm_l22;
                        gm_tnnjeerolos0a t236 = gm_f_param_kind_a0aikmb(t234, t235);
                        uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&t236) + 0));
                        uint8_t t238 = (uint8_t)((t237 == ((uint8_t)1ULL)));
                        gm_tnnjeerolos0a t239;
                        GM_ST(uint8_t, (uint8_t *)&t239 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t239 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t239 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t239 + 0), ((uint8_t)1ULL));
                        gm_l20 = t238;
                        goto gm_lb24;
                    }
gm_lb25:;
                }
gm_lb24:;
                goto gm_lb22;
            }
gm_lb23:;
        }
gm_lb22:;
    }
    {
        uint8_t t240 = gm_l20;
        if (t240) {
            void * t241 = gm_l0;
            gm_tl874t2atnlh3 t242 = gm_l3;
            gm_b16_8 t243 = gm_l1;
            gm_tnpifv20irnph t244;
            GM_ST(gm_b16_8, ((uint8_t *)&t244 + 0), t243);
            gm_b16_8 t245 = gm_f_format_r6aoskm((void *)NULL, cx, NULL, t244);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&t245));
            gm_b0_1 t247 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t241, t242, t246);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            gm_b16_8 t248 = gm_l1;
            uint8_t t249 = gm_f_is_builtin_type_name_v5ttoka(t248);
            if (t249) {
                void * t250 = gm_l0;
                gm_tl874t2atnlh3 t251 = gm_l3;
                gm_b16_8 t252 = gm_l1;
                gm_tnpifv20irnph t253;
                GM_ST(gm_b16_8, ((uint8_t *)&t253 + 0), t252);
                gm_b16_8 t254 = gm_f_format_r8e1h45((void *)NULL, cx, NULL, t253);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&t254));
                gm_b0_1 t256 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t250, t251, t255);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                gm_b16_8 t257 = gm_l1;
                gm_b16_8 t258;
                GM_ST(void *, (uint8_t *)&t258, (void *)(gm_s2r7keqsravo0));
                GM_ST(uintptr_t, (uint8_t *)&t258 + 8, (uintptr_t)(5));
                gm_b16_8 t259;
                GM_ST(void *, (uint8_t *)&t259, (void *)(gm_so4gnucc3fl4v));
                GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(6));
                gm_b16_8 t260;
                GM_ST(void *, (uint8_t *)&t260, (void *)(gm_sinmpfqtbo9in));
                GM_ST(uintptr_t, (uint8_t *)&t260 + 8, (uintptr_t)(4));
                gm_b16_8 t261;
                GM_ST(void *, (uint8_t *)&t261, (void *)(gm_s9ur7sj9r0g63));
                GM_ST(uintptr_t, (uint8_t *)&t261 + 8, (uintptr_t)(6));
                gm_b16_8 t262;
                GM_ST(void *, (uint8_t *)&t262, (void *)(gm_s3231a310mran));
                GM_ST(uintptr_t, (uint8_t *)&t262 + 8, (uintptr_t)(9));
                gm_tud7oovfvnf43 t263;
                GM_ST(gm_b16_8, ((uint8_t *)&t263 + 0), t258);
                GM_ST(gm_b16_8, ((uint8_t *)&t263 + 16), t259);
                GM_ST(gm_b16_8, ((uint8_t *)&t263 + 32), t260);
                GM_ST(gm_b16_8, ((uint8_t *)&t263 + 48), t261);
                GM_ST(gm_b16_8, ((uint8_t *)&t263 + 64), t262);
                uint8_t t264 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t263) + 0, ((uint8_t *)&t257))) t264 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t263) + 16, ((uint8_t *)&t257))) t264 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t263) + 32, ((uint8_t *)&t257))) t264 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t263) + 48, ((uint8_t *)&t257))) t264 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t263) + 64, ((uint8_t *)&t257))) t264 = 1;
                uint8_t t265 = (uint8_t)(t264);
                if (t265) {
                    void * t266 = gm_l0;
                    gm_tl874t2atnlh3 t267 = gm_l3;
                    gm_b16_8 t268 = gm_l1;
                    gm_tnpifv20irnph t269;
                    GM_ST(gm_b16_8, ((uint8_t *)&t269 + 0), t268);
                    gm_b16_8 t270 = gm_f_format_aovijlt((void *)NULL, cx, NULL, t269);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                    gm_b0_1 t272 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t266, t267, t271);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t273 = gm_l0;
                    void * t274 = GM_LD(void *, (((uint8_t *)t273) + 384));
                    void * t275 = gm_l0;
                    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)t275) + 392));
                    gm_b16_8 t277 = gm_l1;
                    gm_tl874t2atnlh3 t278 = gm_l3;
                    gm_b0_1 t279 = gm_f_unknown_name_dmegum5((void *)NULL, cx, NULL, t274, t276, t277, t278);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
        }
        void * t280 = gm_l0;
        void * t281 = GM_LD(void *, (((uint8_t *)t280) + 384));
        gm_tl874t2atnlh3 t282 = gm_l3;
        void * t283 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t281, t282);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t283;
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
inline __attribute__((aligned(4))) void * gm_f_named_fn_value_b79g18s(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_named_fn_value_b79g18s F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* name */
    gm_tkn42u7na3t81 gm_l3; /* expect */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* e */
    GM_STACK_CHECK(&F, 366u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l6;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 344));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 344) + 8));
    uint32_t t8 = gm_l1;
    if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srch2l5nl06vsci, 352, 8);
    uint64_t t9 = GM_LD(uint64_t, (((((uint8_t *)t6) + (uintptr_t)t8 * 200) + 80) + 8));
    uint8_t t10 = (t9 > ((uint64_t)0ULL));
    if (t10) {
        {
            {
                void * t11 = gm_l0;
                uint32_t t12 = gm_l1;
                gm_tkn42u7na3t81 t13 = gm_l3;
                gm_tl874t2atnlh3 t14 = gm_l4;
                void * t15 = gm_f_generic_fn_from_expected_ok2k7go((void *)NULL, cx, NULL, t11, t12, t13, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t15;
                uint8_t t16 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                if (!t16) {
                    goto gm_lb2;
                }
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l6));
                gm_l5 = t17;
                void * t18 = gm_l5;
                F.ret = t18;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t19 = gm_l0;
        gm_tl874t2atnlh3 t20 = gm_l4;
        gm_b16_8 t21 = gm_l2;
        gm_b16_8 t22 = gm_l2;
        gm_t6j6smj7qoctu t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t22);
        gm_b16_8 t24 = gm_f_format_54ifjd1((void *)NULL, cx, NULL, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b0_1 t26 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t19, t20, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 384));
        gm_tl874t2atnlh3 t29 = gm_l4;
        void * t30 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t30;
        goto gm_fret;
    }
    void * t31 = gm_l0;
    uint32_t t32 = gm_l1;
    gm_tl874t2atnlh3 t33 = gm_l4;
    void * t34 = gm_f_fn_ref_aqs2fl4((void *)NULL, cx, NULL, t31, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t34;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_null_value_ruu6332(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_null_value_ruu6332 F;
    void * gm_l0; /* cx */
    gm_tkn42u7na3t81 gm_l1; /* expect */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_t88rcucg1b7uk gm_l3; /* x */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_t88rcucg1b7uk gm_l5; /* ok */
    GM_STACK_CHECK(&F, 623u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l6;
    gm_t53at80pfdus3 gm_l7;
    gm_t53at80pfdus3 gm_l8;
    uint8_t gm_l9;
    gm_t53at80pfdus3 gm_l10;
    {
        {
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l1))[4] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l1));
            gm_l3 = t13;
            void * t14 = gm_l0;
            void * t15 = (void *)(((uint8_t *)t14) + 440);
            void * t16 = gm_l0;
            void * t17 = GM_LD(void *, (((uint8_t *)t16) + 384));
            void * t18 = (void *)(((uint8_t *)t17) + 8);
            gm_t88rcucg1b7uk t19 = gm_l3;
            gm_t88rcucg1b7uk t20 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t15, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
            void * t23 = (void *)(((uint8_t *)t22) + 8);
            gm_t88rcucg1b7uk t24 = gm_l4;
            gm_f_kind_jcnt4hm((void *)&gm_l7, t23, GM_CONV(gm_csguankko4lmhd, t24));
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
                    if (!t26) {
                        goto gm_lb4;
                    }
                    gm_l6 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 197, 12);
            }
gm_lb3:;
            uint8_t t27 = gm_l6;
            if (t27) {
                gm_t88rcucg1b7uk t28 = gm_l4;
                gm_tl874t2atnlh3 t29 = gm_l2;
                gm_tmun1frmr8p8u t30;
                memset(&t30, 0, sizeof t30);
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)6ULL));
                void * t31 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t28, &t30, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t31;
                goto gm_fret;
            }
            {
                {
                    {
                        void * t32 = gm_l0;
                        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
                        void * t34 = (void *)(((uint8_t *)t33) + 8);
                        gm_t88rcucg1b7uk t35 = gm_l4;
                        gm_f_kind_jcnt4hm((void *)&gm_l8, t34, GM_CONV(gm_csguankko4lmhd, t35));
                    }
                    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
                    if (!t37) {
                        goto gm_lb7;
                    }
                    gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l8) + 8) + 4));
                    gm_l5 = t38;
                    {
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, (((uint8_t *)t39) + 384));
                        void * t41 = (void *)(((uint8_t *)t40) + 8);
                        gm_t88rcucg1b7uk t42 = gm_l5;
                        gm_f_kind_jcnt4hm((void *)&gm_l10, t41, GM_CONV(gm_csguankko4lmhd, t42));
                    }
                    {
                        {
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)13ULL));
                            if (!t44) {
                                goto gm_lb9;
                            }
                            gm_l9 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l9 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 198, 51);
                    }
gm_lb8:;
                    uint8_t t45 = gm_l9;
                    if (!t45) {
                        goto gm_lb7;
                    }
                    {
                        gm_t88rcucg1b7uk t46 = gm_l5;
                        gm_tl874t2atnlh3 t47 = gm_l2;
                        gm_tmun1frmr8p8u t48;
                        memset(&t48, 0, sizeof t48);
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)6ULL));
                        void * t49 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t46, &t48, t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t49;
                        goto gm_fret;
                    }
                }
gm_lb7:;
            }
gm_lb6:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t50 = gm_l0;
    gm_tl874t2atnlh3 t51 = gm_l2;
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(gm_ssfg7m66qbmvk));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(64));
    gm_b0_1 t53 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t50, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t54 = gm_l0;
    void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
    gm_tl874t2atnlh3 t56 = gm_l2;
    void * t57 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t55, t56);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t57;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_prefix_on_call_f7od3q2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_prefix_on_call_f7od3q2 F;
    void * gm_l0; /* e */
    void * gm_l1; /* inner */
    void * gm_l2; /* inner */
    void * gm_l3; /* inner */
    void * gm_l4; /* inner */
    GM_STACK_CHECK(&F, 103u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    void * t11 = gm_l0;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)18ULL));
            if (!t13) {
                goto gm_lb2;
            }
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)23ULL));
                    if (!t15) {
                        goto gm_lb5;
                    }
                    void * t16 = GM_LD(void *, ((((uint8_t *)t11) + 8) + 8));
                    gm_l1 = t16;
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)24ULL));
                    if (!t18) {
                        goto gm_lb6;
                    }
                    void * t19 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
                    gm_l1 = t19;
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)25ULL));
                    if (!t21) {
                        goto gm_lb7;
                    }
                    void * t22 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
                    gm_l1 = t22;
                    goto gm_lb4;
                }
gm_lb7:;
                {
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)26ULL));
                    if (!t24) {
                        goto gm_lb8;
                    }
                    void * t25 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
                    gm_l1 = t25;
                    goto gm_lb4;
                }
gm_lb8:;
                goto gm_lb3;
            }
gm_lb4:;
            void * t26 = gm_l1;
            uint8_t t27 = gm_f_prefix_on_call_f7od3q2(t26);
            gm_l5 = t27;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 141, 53);
    }
gm_lb1:;
    uint8_t t28 = gm_l5;
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_reject_second_class_c561fm5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_reject_second_class_c561fm5 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 350u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l3;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 440);
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = gm_l1;
    gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t13));
    gm_t88rcucg1b7uk t15 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t10, t12, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_kind_jcnt4hm((void *)&gm_l3, t8, GM_CONV(gm_csguankko4lmhd, t15));
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)15ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = gm_l0;
            void * t19 = gm_l1;
            gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 72));
            gm_b16_8 t21 = gm_l2;
            gm_tnpifv20irnph t22;
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
            gm_b16_8 t23 = gm_f_format_io9sb4j((void *)NULL, cx, NULL, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            gm_b0_1 t25 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t18, t20, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)25ULL));
            if (!t27) {
                goto gm_lb3;
            }
            void * t28 = gm_l0;
            void * t29 = gm_l1;
            gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 72));
            gm_b16_8 t31 = gm_l2;
            gm_tnpifv20irnph t32;
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t31);
            gm_b16_8 t33 = gm_f_format_aqpcar1((void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
            gm_b0_1 t35 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t28, t30, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 591, 5);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_resolve_ty_uk6c1lp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_b16_8 gm_l3; /* args */
    uint64_t gm_l5; /* performed */
    void * gm_l6; /* v */
    GM_STACK_CHECK(&F, 375u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t6 = gm_l1;
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)48ULL));
            if (!t8) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t6) + 8) + 8), 56);
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_slbgk65sat4bm));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(7));
            uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
            if (!t11) {
                goto gm_lb2;
            }
            {
                {
                    uint8_t t12 = (uint8_t)(((((uint8_t *)&F.l2) + 32))[16] != 0);
                    if (!t12) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
                    gm_l3 = t13;
                    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t15 = ((t14 == ((uint64_t)1ULL)));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_srch2l5nl06vsci, 166, 68);
                    uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l4), ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                    void * t20 = gm_l0;
                    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 64) + 8));
                    gm_l5 = t21;
                    void * t22 = gm_l0;
                    void * t23 = (void *)((uint8_t *)&F.l4);
                    gm_tkn42u7na3t81 t24;
                    memset(&t24, 0, sizeof t24);
                    void * t25 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t22, t23, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l6 = t25;
                    void * t26 = gm_l0;
                    void * t27 = (void *)(((uint8_t *)t26) + 64);
                    uint64_t t28 = gm_l5;
                    gm_f_truncate_ua7l21h(t27, t28);
                    void * t29 = gm_l0;
                    void * t30 = gm_l6;
                    gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t30));
                    void * t32 = gm_l1;
                    gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + 80));
                    gm_t88rcucg1b7uk t34 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t29, t31, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t34;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            void * t35 = gm_l0;
            void * t36 = gm_l1;
            gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t36) + 80));
            gm_b16_8 t38;
            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_sfpopfqbubj89));
            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(34));
            gm_b0_1 t39 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t35, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t40 = gm_l0;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
            void * t42 = (void *)(((uint8_t *)t41) + 8);
            gm_t88rcucg1b7uk t43 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t43;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t44 = gm_l0;
    void * t45 = GM_LD(void *, (((uint8_t *)t44) + 384));
    void * t46 = gm_l0;
    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t46) + 392));
    void * t48 = gm_l1;
    gm_t88rcucg1b7uk t49 = gm_f_resolve_type_jjodbei((void *)NULL, cx, NULL, t45, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_spread_tuple_6180uqs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_spread_tuple_6180uqs F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* elems */
    gm_tkn42u7na3t81 gm_l2; /* want */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_b16_8 gm_l5; /* want_elems */
    gm_b16_8 gm_l6; /* want_names */
    gm_t88rcucg1b7uk gm_l7; /* w */
    gm_b16_8 gm_l8; /* es */
    gm_b16_8 gm_l9; /* ns */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l16; /* ps */
    uint8_t gm_l17; /* reported */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_tpouv9r7lrri2 gm_l20; /* p */
    gm_b16_8 gm_l21; /* n */
    gm_tkn42u7na3t81 gm_l22; /* exp */
    gm_tl874t2atnlh3 gm_l23; /* at */
    gm_t08olq97rscn3 gm_l24; /* n */
    uint64_t gm_l25; /* i */
    gm_t88rcucg1b7uk gm_l26; /* t */
    void * gm_l27; /* v */
    uint64_t gm_l28; /* i */
    void * gm_l29; /* v */
    gm_t08olq97rscn3 gm_l30; /* n */
    uint8_t gm_l31; /* named */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    uint8_t gm_l35; /* fits */
    gm_b16_8 gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* i */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    void * gm_l47; /* v */
    gm_b16_8 gm_l48; /* n */
    gm_t88rcucg1b7uk gm_l49; /* ty */
    void * gm_l50; /* agg */
    GM_STACK_CHECK(&F, 3670u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l51;
    gm_th2lqbo77pvsc gm_l52;
    uint8_t gm_l53;
    gm_tf5srh4mp4b3i gm_l54;
    gm_tf5srh4mp4b3i gm_l55;
    gm_tf5srh4mp4b3i gm_l56;
    gm_th2lqbo77pvsc gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    gm_t3gcf8sa6b1tu gm_l63;
    gm_t3gcf8sa6b1tu gm_l64;
    {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
        void * t58 = (void *)(((uint8_t *)t57) + 8);
        gm_l4 = t58;
        gm_b16_8 t59 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
        gm_l5 = t60;
        gm_b16_8 t61 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
        gm_l6 = t62;
        {
            {
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
                if (!t63) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
                gm_l7 = t64;
                {
                    {
                        void * t65 = gm_l4;
                        gm_t88rcucg1b7uk t66 = gm_l7;
                        gm_f_kind_jcnt4hm((void *)&gm_l51, t65, GM_CONV(gm_csguankko4lmhd, t66));
                        uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                        uint8_t t68 = (uint8_t)(t67 == ((uint8_t)12ULL));
                        if (!t68) {
                            goto gm_lb4;
                        }
                        gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 8));
                        gm_l8 = t69;
                        gm_b16_8 t70 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l51) + 8) + 16));
                        gm_l9 = t70;
                        gm_b16_8 t71 = gm_l8;
                        gm_l5 = t71;
                        gm_b16_8 t72 = gm_l9;
                        gm_l6 = t72;
                        goto gm_lb3;
                    }
gm_lb4:;
                }
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_trqfvmjtt4sij t73;
        gm_f_list_ir0h3tc_2((void *)&t73, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t73;
        gm_trqfvmjtt4sij t74;
        gm_f_list_5kthfl8((void *)&t74, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t74;
        gm_trqfvmjtt4sij t75;
        gm_f_list_s83jn2q((void *)&t75, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t75;
        gm_b16_8 t76 = gm_l1;
        gm_l13 = t76;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t77 = gm_l14;
                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t79 = (t77 < t78);
                if (!t79) {
                    goto gm_lb5;
                }
                {
                    void * t80 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t82 = gm_l14;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l15), (((uint8_t *)t80) + (uintptr_t)t82 * 144), 144);
                            }
                            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 136));
                            if (t83) {
                                void * t84 = gm_l0;
                                void * t85 = (void *)(((uint8_t *)&F.l15) + 40);
                                void * t86 = (void *)((uint8_t *)&F.l10);
                                gm_f_spread_parts_e62q2l2((void *)&gm_l52, (void *)NULL, cx, NULL, t84, t85, t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t87 = (uint8_t)((((uint8_t *)&gm_l52))[16] != 0);
                                if (t87) {
                                    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l52));
                                    gm_l16 = t88;
                                } else {
                                    goto gm_lb7;
                                }
                                gm_l17 = ((uint8_t)0);
                                gm_b16_8 t89 = gm_l16;
                                gm_l18 = t89;
                                gm_l19 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t90 = gm_l19;
                                        uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                        uint8_t t92 = (t90 < t91);
                                        if (!t92) {
                                            goto gm_lb10;
                                        }
                                        {
                                            void * t93 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                            uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                            uint64_t t95 = gm_l19;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&gm_l20), (((uint8_t *)t93) + (uintptr_t)t95 * 32), 32);
                                                    }
                                                    {
                                                        {
                                                            uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                                                            if (!t96) {
                                                                goto gm_lb16;
                                                            }
                                                            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                            gm_l21 = t97;
                                                            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                                            gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                                                            gm_b16_8 t100 = gm_l21;
                                                            gm_tf5srh4mp4b3i t101 = gm_f_index_of_part_7kb7erm(t99, t100);
                                                            gm_l54 = t101;
                                                            {
                                                                {
                                                                    uint8_t t102 = (uint8_t)((((uint8_t *)&gm_l54))[8] != 0);
                                                                    if (t102) {
                                                                        goto gm_lb18;
                                                                    }
                                                                    gm_l53 = ((uint8_t)0);
                                                                    goto gm_lb17;
                                                                }
gm_lb18:;
                                                                {
                                                                    gm_l53 = ((uint8_t)1);
                                                                    goto gm_lb17;
                                                                }
gm_lb19:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 513, 24);
                                                            }
gm_lb17:;
                                                            uint8_t t103 = gm_l53;
                                                            if (t103) {
                                                                uint8_t t104 = gm_l17;
                                                                uint8_t t105 = (uint8_t)!t104;
                                                                if (t105) {
                                                                    void * t106 = gm_l0;
                                                                    gm_tl874t2atnlh3 t107 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l15) + 40) + 80));
                                                                    gm_b16_8 t108 = gm_l21;
                                                                    gm_tnpifv20irnph t109;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t108);
                                                                    gm_b16_8 t110 = gm_f_format_ta7nl7k((void *)NULL, cx, NULL, t109);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                                                    gm_b0_1 t112 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t106, t107, t111);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                gm_l17 = ((uint8_t)1);
                                                                goto gm_lb12;
                                                            }
                                                            goto gm_lb15;
                                                        }
gm_lb16:;
                                                    }
gm_lb15:;
                                                    {
                                                        void * t113 = (void *)((uint8_t *)&F.l11);
                                                        void * t114 = GM_LD(void *, (((uint8_t *)&gm_l20) + 24));
                                                        gm_tl874t2atnlh3 t115 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l15) + 40) + 80));
                                                        gm_th2lqbo77pvsc t116 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l20));
                                                        gm_tm7a6rksvs6n5 t117;
                                                        GM_ST(uint32_t, (uint8_t *)&t117 + 44, 0);
                                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t117 + 0), t116);
                                                        GM_ST(void *, ((uint8_t *)&t117 + 24), t114);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t117 + 32), t115);
                                                        gm_b0_1 t118 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t113, &t117);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    void * t119 = (void *)((uint8_t *)&F.l12);
                                                    gm_b0_1 t120 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t119, ((uint8_t)1));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb13;
                                                }
gm_lb14:;
                                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 511, 13);
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        uint64_t t121 = gm_l19;
                                        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                                        uint64_t t124 = r122;
                                        gm_l19 = t124;
                                    }
                                }
gm_lb10:;
                                goto gm_lb7;
                            }
                            gm_tkn42u7na3t81 t125;
                            memset(&t125, 0, sizeof t125);
                            gm_l22 = t125;
                            gm_tl874t2atnlh3 t126 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l15) + 40) + 80));
                            gm_l23 = t126;
                            {
                                {
                                    uint8_t t127 = (uint8_t)((((uint8_t *)&F.l15))[32] != 0);
                                    if (!t127) {
                                        goto gm_lb21;
                                    }
                                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&F.l15), 32);
                                    gm_tl874t2atnlh3 t128 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l24) + 16));
                                    gm_l23 = t128;
                                    {
                                        {
                                            gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
                                            gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                                            gm_tf5srh4mp4b3i t132 = gm_f_index_of_part_7kb7erm(t130, t131);
                                            gm_l55 = t132;
                                            uint8_t t133 = (uint8_t)((((uint8_t *)&gm_l55))[8] != 0);
                                            if (!t133) {
                                                goto gm_lb23;
                                            }
                                            uint64_t t134 = GM_LD(uint64_t, ((uint8_t *)&gm_l55));
                                            gm_l25 = t134;
                                            void * t135 = GM_LD(void *, ((uint8_t *)&F.l12));
                                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                            uint64_t t137 = gm_l25;
                                            if ((uintptr_t)t137 >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)t137, t136, gm_srch2l5nl06vsci, 529, 24);
                                            uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)t135) + (uintptr_t)t137 * 1));
                                            uint8_t t139 = (uint8_t)!t138;
                                            if (t139) {
                                                void * t140 = gm_l0;
                                                gm_tl874t2atnlh3 t141 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l24) + 16));
                                                gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                                                gm_tnpifv20irnph t143;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t143 + 0), t142);
                                                gm_b16_8 t144 = gm_f_format_6nmb1bf((void *)NULL, cx, NULL, t143);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
                                                gm_b0_1 t146 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t140, t141, t145);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb7;
                                            }
                                            void * t147 = GM_LD(void *, ((uint8_t *)&F.l11));
                                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                            uint64_t t149 = gm_l25;
                                            if ((uintptr_t)t149 >= (uintptr_t)(t148)) gm_trap_index((uintptr_t)t149, t148, gm_srch2l5nl06vsci, 534, 22);
                                            void * t150 = GM_LD(void *, ((((uint8_t *)t147) + (uintptr_t)t149 * 48) + 24));
                                            gm_t88rcucg1b7uk t151 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t150));
                                            gm_l26 = t151;
                                            void * t152 = gm_l0;
                                            void * t153 = gm_l0;
                                            void * t154 = (void *)(((uint8_t *)&F.l15) + 40);
                                            gm_t88rcucg1b7uk t155 = gm_l26;
                                            gm_tkn42u7na3t81 t156;
                                            GM_ST(uint8_t, (uint8_t *)&t156 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t156 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t156), t155);
                                            ((uint8_t *)&t156)[4] = 1;
                                            void * t157 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t153, t154, t156);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_t88rcucg1b7uk t158 = gm_l26;
                                            void * t159 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t152, t157, t158);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l27 = t159;
                                            void * t160 = gm_l0;
                                            void * t161 = gm_l27;
                                            gm_b16_8 t162;
                                            GM_ST(void *, (uint8_t *)&t162, (void *)(gm_sj4o6222mnbmq));
                                            GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(15));
                                            uint8_t t163 = gm_f_reject_second_class_c561fm5((void *)NULL, cx, NULL, t160, t161, t162);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            {
                                                void * t164 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                uint64_t t166 = gm_l25;
                                                if ((uintptr_t)t166 >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)t166, t165, gm_srch2l5nl06vsci, 537, 17);
                                                gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                                                gm_th2lqbo77pvsc t168;
                                                GM_ST(uint8_t, (uint8_t *)&t168 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t168 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t168 + 20, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t168), t167);
                                                ((uint8_t *)&t168)[16] = 1;
                                                void * t169 = gm_l0;
                                                void * t170 = gm_l27;
                                                void * t171 = (void *)((uint8_t *)&F.l10);
                                                void * t172 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t169, t170, t171);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t173 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l24) + 16));
                                                gm_tm7a6rksvs6n5 t174;
                                                GM_ST(uint32_t, (uint8_t *)&t174 + 44, 0);
                                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t174 + 0), t168);
                                                GM_ST(void *, ((uint8_t *)&t174 + 24), t172);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t174 + 32), t173);
                                                GM_ST(gm_tm7a6rksvs6n5, (((uint8_t *)t164) + (uintptr_t)t166 * 48), t174);
                                            }
                                            void * t175 = GM_LD(void *, ((uint8_t *)&F.l12));
                                            uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                            uint64_t t177 = gm_l25;
                                            if ((uintptr_t)t177 >= (uintptr_t)(t176)) gm_trap_index((uintptr_t)t177, t176, gm_srch2l5nl06vsci, 538, 17);
                                            GM_ST(uint8_t, (((uint8_t *)t175) + (uintptr_t)t177 * 1), ((uint8_t)0));
                                            goto gm_lb7;
                                        }
gm_lb23:;
                                    }
gm_lb22:;
                                    {
                                        {
                                            gm_b16_8 t178 = gm_l6;
                                            gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                                            gm_tf5srh4mp4b3i t180 = gm_f_index_of_o9r57ha(t178, t179);
                                            gm_l56 = t180;
                                            uint8_t t181 = (uint8_t)((((uint8_t *)&gm_l56))[8] != 0);
                                            if (!t181) {
                                                goto gm_lb25;
                                            }
                                            uint64_t t182 = GM_LD(uint64_t, ((uint8_t *)&gm_l56));
                                            gm_l28 = t182;
                                            void * t183 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                            uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                            uint64_t t185 = gm_l28;
                                            if ((uintptr_t)t185 >= (uintptr_t)(t184)) gm_trap_index((uintptr_t)t185, t184, gm_srch2l5nl06vsci, 541, 58);
                                            gm_t88rcucg1b7uk t186 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t183) + (uintptr_t)t185 * 4));
                                            gm_tkn42u7na3t81 t187;
                                            GM_ST(uint8_t, (uint8_t *)&t187 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t187 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t187), t186);
                                            ((uint8_t *)&t187)[4] = 1;
                                            gm_l22 = t187;
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    goto gm_lb20;
                                }
gm_lb21:;
                                uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint8_t t190 = (t188 < t189);
                                if (t190) {
                                    void * t191 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                    if ((uintptr_t)t193 >= (uintptr_t)(t192)) gm_trap_index((uintptr_t)t193, t192, gm_srch2l5nl06vsci, 543, 19);
                                    gm_t88rcucg1b7uk t194 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t191) + (uintptr_t)t193 * 4));
                                    gm_tkn42u7na3t81 t195;
                                    GM_ST(uint8_t, (uint8_t *)&t195 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t195 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t195), t194);
                                    ((uint8_t *)&t195)[4] = 1;
                                    gm_l22 = t195;
                                }
                            }
gm_lb20:;
                            void * t196 = gm_l0;
                            void * t197 = gm_l0;
                            void * t198 = (void *)(((uint8_t *)&F.l15) + 40);
                            gm_tkn42u7na3t81 t199 = gm_l22;
                            void * t200 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t197, t198, t199);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkn42u7na3t81 t201 = gm_l22;
                            void * t202 = gm_f_coerce_element_9ue7d7u((void *)NULL, cx, NULL, t196, t200, t201);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l29 = t202;
                            void * t203 = gm_l0;
                            void * t204 = gm_l29;
                            gm_b16_8 t205;
                            GM_ST(void *, (uint8_t *)&t205, (void *)(gm_sj4o6222mnbmq));
                            GM_ST(uintptr_t, (uint8_t *)&t205 + 8, (uintptr_t)(15));
                            uint8_t t206 = gm_f_reject_second_class_c561fm5((void *)NULL, cx, NULL, t203, t204, t205);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t207 = (void *)((uint8_t *)&F.l11);
                                {
                                    {
                                        uint8_t t208 = (uint8_t)((((uint8_t *)&F.l15))[32] != 0);
                                        if (!t208) {
                                            goto gm_lb27;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l30), ((uint8_t *)&F.l15), 32);
                                        }
                                        {
                                            gm_b16_8 t209 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l30));
                                            GM_ST(uint8_t, (uint8_t *)&gm_l57 + 17, 0);
                                            GM_ST(uint16_t, (uint8_t *)&gm_l57 + 18, 0);
                                            GM_ST(uint32_t, (uint8_t *)&gm_l57 + 20, 0);
                                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l57), t209);
                                            ((uint8_t *)&gm_l57)[16] = 1;
                                        }
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    memset(&gm_l57, 0, sizeof gm_l57);
                                }
gm_lb26:;
                                void * t210 = gm_l0;
                                void * t211 = gm_l29;
                                void * t212 = (void *)((uint8_t *)&F.l10);
                                gm_th2lqbo77pvsc t213 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l57));
                                void * t214 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t210, t211, t212);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t215 = gm_l23;
                                gm_tm7a6rksvs6n5 t216;
                                GM_ST(uint32_t, (uint8_t *)&t216 + 44, 0);
                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t216 + 0), t213);
                                GM_ST(void *, ((uint8_t *)&t216 + 24), t214);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t216 + 32), t215);
                                gm_b0_1 t217 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t207, &t216);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t218 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t219 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t218, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb8;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 507, 5);
                    }
gm_lb8:;
                }
gm_lb7:;
                uint64_t t220 = gm_l14;
                uint64_t r221; bool o222 = __builtin_add_overflow(t220, ((uint64_t)1ULL), &r221);
                uint64_t t223 = r221;
                gm_l14 = t223;
            }
        }
gm_lb5:;
    }
    {
        uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint8_t t225 = (t224 > ((uint64_t)0ULL));
        if (t225) {
            void * t226 = GM_LD(void *, ((uint8_t *)&F.l11));
            uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t227)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t227, gm_srch2l5nl06vsci, 550, 32);
            {
                {
                    uint8_t t228 = (uint8_t)(((((uint8_t *)t226) + (uintptr_t)((uint64_t)0ULL) * 48))[16] != 0);
                    if (t228) {
                        goto gm_lb29;
                    }
                    gm_l59 = ((uint8_t)0);
                    goto gm_lb28;
                }
gm_lb29:;
                {
                    gm_l59 = ((uint8_t)1);
                    goto gm_lb28;
                }
gm_lb30:;
                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 550, 32);
            }
gm_lb28:;
            uint8_t t229 = gm_l59;
            gm_l58 = t229;
        } else {
            gm_l58 = ((uint8_t)0);
        }
        uint8_t t230 = gm_l58;
        gm_l31 = t230;
        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_l32 = t231;
        gm_l33 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t232 = gm_l33;
                uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                uint8_t t234 = (t232 < t233);
                if (!t234) {
                    goto gm_lb31;
                }
                {
                    void * t235 = GM_LD(void *, ((uint8_t *)&gm_l32));
                    uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                    uint64_t t237 = gm_l33;
                    {
                        {
                            memmove(((uint8_t *)&F.l34), (((uint8_t *)t235) + (uintptr_t)t237 * 48), 48);
                            {
                                {
                                    uint8_t t238 = (uint8_t)((((uint8_t *)&F.l34))[16] != 0);
                                    if (t238) {
                                        goto gm_lb37;
                                    }
                                    gm_l60 = ((uint8_t)0);
                                    goto gm_lb36;
                                }
gm_lb37:;
                                {
                                    gm_l60 = ((uint8_t)1);
                                    goto gm_lb36;
                                }
gm_lb38:;
                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 552, 13);
                            }
gm_lb36:;
                            uint8_t t239 = gm_l60;
                            uint8_t t240 = gm_l31;
                            uint8_t t241 = (!(t239 == t240));
                            if (t241) {
                                void * t242 = gm_l0;
                                gm_tl874t2atnlh3 t243 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l34) + 32));
                                gm_b16_8 t244;
                                GM_ST(void *, (uint8_t *)&t244, (void *)(gm_serasf77ce9g3));
                                GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(51));
                                gm_b0_1 t245 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t242, t243, t244);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t246 = gm_l0;
                                void * t247 = GM_LD(void *, (((uint8_t *)t246) + 384));
                                gm_tl874t2atnlh3 t248 = gm_l3;
                                void * t249 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t247, t248);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t249;
                                goto gm_fret;
                            }
                            goto gm_lb34;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 551, 5);
                    }
gm_lb34:;
                }
gm_lb33:;
                uint64_t t250 = gm_l33;
                uint64_t r251; bool o252 = __builtin_add_overflow(t250, ((uint64_t)1ULL), &r251);
                uint64_t t253 = r251;
                gm_l33 = t253;
            }
        }
gm_lb31:;
    }
    {
        uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint8_t t256 = ((t254 == t255));
        if (t256) {
            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t258 = ((t257 == ((uint64_t)0ULL)));
            if (t258) {
                gm_l62 = ((uint8_t)1);
            } else {
                uint8_t t259 = gm_l31;
                uint8_t t260 = (uint8_t)!t259;
                gm_l62 = t260;
            }
            uint8_t t261 = gm_l62;
            gm_l61 = t261;
        } else {
            gm_l61 = ((uint8_t)0);
        }
        uint8_t t262 = gm_l61;
        gm_l35 = t262;
        {
            {
                uint8_t t263 = gm_l31;
                if (!t263) {
                    goto gm_lb40;
                }
                uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                uint8_t t266 = ((t264 == t265));
                if (!t266) {
                    goto gm_lb40;
                }
                gm_l35 = ((uint8_t)1);
                gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_b16_8 t268 = GM_LD(gm_b16_8, ((uint8_t *)&t267));
                gm_l36 = t268;
                gm_l37 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t269 = gm_l37;
                        uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                        uint8_t t271 = (t269 < t270);
                        if (!t271) {
                            goto gm_lb41;
                        }
                        {
                            {
                                uint64_t t272 = gm_l37;
                                void * t273 = GM_LD(void *, ((uint8_t *)&gm_l36));
                                uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                uint64_t t275 = gm_l37;
                                gm_tm7a6rksvs6n5 t276 = GM_LD(gm_tm7a6rksvs6n5, (((uint8_t *)t273) + (uintptr_t)t275 * 48));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l63 + 0), t272);
                                GM_ST(gm_tm7a6rksvs6n5, ((uint8_t *)&gm_l63 + 8), t276);
                            }
                            {
                                {
                                    uint64_t t277 = GM_LD(uint64_t, ((uint8_t *)&gm_l63));
                                    gm_l38 = t277;
                                    {
                                        memmove(((uint8_t *)&F.l39), (((uint8_t *)&gm_l63) + 8), 48);
                                    }
                                    {
                                        void * t278 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t280 = gm_l38;
                                        if ((uintptr_t)t280 >= (uintptr_t)(t279)) gm_trap_index((uintptr_t)t280, t279, gm_srch2l5nl06vsci, 562, 30);
                                        gm_b16_8 t281 = GM_LD(gm_b16_8, (((uint8_t *)t278) + (uintptr_t)t280 * 16));
                                        gm_th2lqbo77pvsc t282;
                                        GM_ST(uint8_t, (uint8_t *)&t282 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t282 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t282 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t282), t281);
                                        ((uint8_t *)&t282)[16] = 1;
                                        gm_th2lqbo77pvsc t283 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&F.l39));
                                        uint8_t t284 = (!gm_eq0ogca82g1f(((uint8_t *)&t283), ((uint8_t *)&t282)));
                                        if (t284) {
                                            gm_l35 = ((uint8_t)0);
                                        }
                                    }
                                    goto gm_lb44;
                                }
gm_lb45:;
                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 561, 9);
                            }
gm_lb44:;
                        }
gm_lb43:;
                        uint64_t t285 = gm_l37;
                        uint64_t r286; bool o287 = __builtin_add_overflow(t285, ((uint64_t)1ULL), &r286);
                        uint64_t t288 = r286;
                        gm_l37 = t288;
                    }
                }
gm_lb41:;
                goto gm_lb39;
            }
gm_lb40:;
        }
gm_lb39:;
    }
    {
        gm_trqfvmjtt4sij t289;
        gm_f_list_vp1djv1_2((void *)&t289, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l40 = t289;
        gm_trqfvmjtt4sij t290;
        gm_f_list_nof7vfj((void *)&t290, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t290;
        gm_trqfvmjtt4sij t291;
        gm_f_list_epvducg((void *)&t291, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l42 = t291;
        gm_b16_8 t292 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t293 = GM_LD(gm_b16_8, ((uint8_t *)&t292));
        gm_l43 = t293;
        gm_l44 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t294 = gm_l44;
                uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                uint8_t t296 = (t294 < t295);
                if (!t296) {
                    goto gm_lb46;
                }
                {
                    {
                        uint64_t t297 = gm_l44;
                        void * t298 = GM_LD(void *, ((uint8_t *)&gm_l43));
                        uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                        uint64_t t300 = gm_l44;
                        gm_tm7a6rksvs6n5 t301 = GM_LD(gm_tm7a6rksvs6n5, (((uint8_t *)t298) + (uintptr_t)t300 * 48));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l64 + 0), t297);
                        GM_ST(gm_tm7a6rksvs6n5, ((uint8_t *)&gm_l64 + 8), t301);
                    }
                    {
                        {
                            uint64_t t302 = GM_LD(uint64_t, ((uint8_t *)&gm_l64));
                            gm_l45 = t302;
                            {
                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l64) + 8), 48);
                            }
                            void * t303 = GM_LD(void *, (((uint8_t *)&F.l46) + 24));
                            gm_l47 = t303;
                            {
                                {
                                    uint8_t t304 = gm_l35;
                                    if (!t304) {
                                        goto gm_lb52;
                                    }
                                    void * t305 = GM_LD(void *, ((uint8_t *)&F.l12));
                                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
                                    uint64_t t307 = gm_l45;
                                    if ((uintptr_t)t307 >= (uintptr_t)(t306)) gm_trap_index((uintptr_t)t307, t306, gm_srch2l5nl06vsci, 570, 21);
                                    uint8_t t308 = GM_LD(uint8_t, (((uint8_t *)t305) + (uintptr_t)t307 * 1));
                                    if (!t308) {
                                        goto gm_lb52;
                                    }
                                    void * t309 = gm_l0;
                                    void * t310 = gm_l47;
                                    void * t311 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t313 = gm_l45;
                                    if ((uintptr_t)t313 >= (uintptr_t)(t312)) gm_trap_index((uintptr_t)t313, t312, gm_srch2l5nl06vsci, 570, 58);
                                    gm_t88rcucg1b7uk t314 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t311) + (uintptr_t)t313 * 4));
                                    gm_tkn42u7na3t81 t315;
                                    GM_ST(uint8_t, (uint8_t *)&t315 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t315 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t315), t314);
                                    ((uint8_t *)&t315)[4] = 1;
                                    void * t316 = gm_f_coerce_element_9ue7d7u((void *)NULL, cx, NULL, t309, t310, t315);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l47 = t316;
                                    goto gm_lb51;
                                }
gm_lb52:;
                            }
gm_lb51:;
                            {
                                void * t317 = (void *)((uint8_t *)&F.l40);
                                void * t318 = gm_l47;
                                gm_b0_1 t319 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t317, &(*(gm_th7vjdre624ls *)((uint8_t *)t318)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t320 = (void *)((uint8_t *)&F.l41);
                            void * t321 = gm_l47;
                            gm_t88rcucg1b7uk t322 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t321));
                            gm_b0_1 t323 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t320, t322);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    uint8_t t324 = (uint8_t)((((uint8_t *)&F.l46))[16] != 0);
                                    if (!t324) {
                                        goto gm_lb54;
                                    }
                                    gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                    gm_l48 = t325;
                                    void * t326 = (void *)((uint8_t *)&F.l42);
                                    gm_b16_8 t327 = gm_l48;
                                    gm_b0_1 t328 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t326, t327);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb53;
                                }
gm_lb54:;
                            }
gm_lb53:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 568, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t329 = gm_l44;
                uint64_t r330; bool o331 = __builtin_add_overflow(t329, ((uint64_t)1ULL), &r330);
                uint64_t t332 = r330;
                gm_l44 = t332;
            }
        }
gm_lb46:;
    }
    {
        void * t333 = gm_l4;
        gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&F.l41));
        gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
        gm_b16_8 t336 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
        gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&t336));
        gm_t6j6smj7qoctu t338;
        GM_ST(gm_b16_8, ((uint8_t *)&t338 + 0), t335);
        GM_ST(gm_b16_8, ((uint8_t *)&t338 + 16), t337);
        gm_t53at80pfdus3 t339;
        GM_ST(uint8_t, (uint8_t *)&t339 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t339 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t339 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t339 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t339 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t339 + 0), ((uint8_t)12ULL));
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t339 + 8), t338);
        gm_t88rcucg1b7uk t340 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t333, &t339);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l49 = t340;
        gm_t88rcucg1b7uk t341 = gm_l49;
        gm_b16_8 t342 = GM_LD(gm_b16_8, ((uint8_t *)&F.l40));
        gm_tl874t2atnlh3 t343 = gm_l3;
        gm_tmun1frmr8p8u t344;
        memset(&t344, 0, sizeof t344);
        GM_ST(uint8_t, ((uint8_t *)&t344 + 0), ((uint8_t)34ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t344 + 8), t342);
        void * t345 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t341, &t344, t343);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l50 = t345;
        uint64_t t346 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
        uint8_t t347 = ((t346 == ((uint64_t)0ULL)));
        if (t347) {
            void * t348 = gm_l50;
            F.ret = t348;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t349 = gm_l49;
        gm_b16_8 t350 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        void * t351 = gm_l50;
        gm_tl874t2atnlh3 t352 = gm_l3;
        void * t353 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t349, t350, t351, t352);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t353;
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
inline __attribute__((aligned(4))) uint8_t gm_f_struct_literal_t1i9e66(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_struct_literal_t1i9e66 F;
    gm_b16_8 gm_l0; /* elems */
    uint8_t gm_l1; /* named */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_l1 = ((uint8_t)0);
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
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t14) + (uintptr_t)t16 * 144), 144);
                        {
                            {
                                uint8_t t17 = (uint8_t)((((uint8_t *)&F.l4))[32] != 0);
                                if (t17) {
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
                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 465, 12);
                        }
gm_lb6:;
                        uint8_t t18 = gm_l5;
                        if (t18) {
                            gm_l1 = ((uint8_t)1);
                        } else {
                            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 136));
                            uint8_t t20 = (uint8_t)!t19;
                            if (t20) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 464, 5);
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
    uint8_t t25 = gm_l1;
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_tuple_field_dmnnit2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_tuple_field_dmnnit2 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* base */
    uint32_t gm_l2; /* index */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* b */
    gm_t88rcucg1b7uk gm_l5; /* bt */
    gm_b16_8 gm_l6; /* elems */
    GM_STACK_CHECK(&F, 665u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l7;
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    gm_tkn42u7na3t81 t8;
    memset(&t8, 0, sizeof t8);
    void * t9 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t9;
    void * t10 = gm_l0;
    void * t11 = (void *)(((uint8_t *)t10) + 440);
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
    void * t14 = gm_l4;
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
    gm_t88rcucg1b7uk t16 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t11, t13, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t16;
    void * t17 = gm_l0;
    void * t18 = gm_l4;
    void * t19 = gm_f_auto_deref_vdb1hdn((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t19;
    {
        void * t20 = gm_l0;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l0;
        void * t24 = (void *)(((uint8_t *)t23) + 440);
        void * t25 = gm_l0;
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
        void * t27 = gm_l4;
        gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t27));
        gm_t88rcucg1b7uk t29 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_kind_jcnt4hm((void *)&gm_l7, t22, GM_CONV(gm_csguankko4lmhd, t29));
    }
    {
        {
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t31 = (uint8_t)(t30 == ((uint8_t)12ULL));
            if (!t31) {
                goto gm_lb2;
            }
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_l6 = t32;
            uint32_t t33 = gm_l2;
            uint64_t t34 = (uint64_t)t33;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t36 = (t34 < t35);
            if (t36) {
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint32_t t39 = gm_l2;
                if ((uintptr_t)t39 >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)t39, t38, gm_srch2l5nl06vsci, 224, 73);
                gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t37) + (uintptr_t)t39 * 4));
                void * t41 = gm_l4;
                uint32_t t42 = gm_l2;
                gm_tbl8il92l97ut t43;
                GM_ST(uint32_t, (uint8_t *)&t43 + 12, 0);
                GM_ST(void *, ((uint8_t *)&t43 + 0), t41);
                GM_ST(uint32_t, ((uint8_t *)&t43 + 8), t42);
                gm_tl874t2atnlh3 t44 = gm_l3;
                gm_tmun1frmr8p8u t45;
                memset(&t45, 0, sizeof t45);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)18ULL));
                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t45 + 8), t43);
                void * t46 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t40, &t45, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t46;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)26ULL));
            if (!t48) {
                goto gm_lb3;
            }
            void * t49 = gm_l0;
            void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
            gm_tl874t2atnlh3 t51 = gm_l3;
            void * t52 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t52;
            goto gm_fret;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 223, 5);
    }
gm_lb1:;
    {
        void * t53 = gm_l0;
        gm_tl874t2atnlh3 t54 = gm_l3;
        void * t55 = gm_l0;
        gm_t88rcucg1b7uk t56 = gm_l5;
        gm_b16_8 t57 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t58 = gm_l2;
        gm_tommf4j9upomc t59;
        GM_ST(uint32_t, (uint8_t *)&t59 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t57);
        GM_ST(uint32_t, ((uint8_t *)&t59 + 16), t58);
        gm_b16_8 t60 = gm_f_format_c0n18m1((void *)NULL, cx, NULL, &t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
        gm_b0_1 t62 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t54, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t63 = gm_l0;
    void * t64 = GM_LD(void *, (((uint8_t *)t63) + 384));
    gm_tl874t2atnlh3 t65 = gm_l3;
    void * t66 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t64, t65);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t66;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_tuple_qkn0cor(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tkn42u7na3t81 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_tuple_qkn0cor F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* elems */
    gm_tkn42u7na3t81 gm_l2; /* expect */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_tkn42u7na3t81 gm_l5; /* want */
    gm_t88rcucg1b7uk gm_l6; /* x */
    gm_t88rcucg1b7uk gm_l7; /* w */
    gm_t88rcucg1b7uk gm_l8; /* inner */
    gm_t88rcucg1b7uk gm_l9; /* inner */
    gm_t88rcucg1b7uk gm_l10; /* w */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_t08olq97rscn3 gm_l15; /* n */
    gm_th2lqbo77pvsc gm_l17; /* expected_elems */
    gm_t88rcucg1b7uk gm_l18; /* w */
    gm_b16_8 gm_l19; /* es */
    uint8_t gm_l20; /* named */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* i */
    gm_tkn42u7na3t81 gm_l29; /* exp */
    gm_b16_8 gm_l30; /* es */
    void * gm_l31; /* v */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    gm_t08olq97rscn3 gm_l37; /* n */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    GM_STACK_CHECK(&F, 3376u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l42;
    uint8_t gm_l43;
    gm_th2lqbo77pvsc gm_l44;
    gm_t53at80pfdus3 gm_l45;
    uint8_t gm_l46;
    uint8_t gm_l47;
    uint8_t gm_l48;
    gm_tc8prftqfklfn gm_l49;
    gm_tc8prftqfklfn gm_l50;
    {
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, (((uint8_t *)t59) + 384));
        void * t61 = (void *)(((uint8_t *)t60) + 8);
        gm_l4 = t61;
        gm_tkn42u7na3t81 t62;
        memset(&t62, 0, sizeof t62);
        gm_l5 = t62;
        {
            {
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l2))[4] != 0);
                if (!t63) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l2));
                gm_l6 = t64;
                void * t65 = gm_l0;
                void * t66 = (void *)(((uint8_t *)t65) + 440);
                void * t67 = gm_l4;
                gm_t88rcucg1b7uk t68 = gm_l6;
                gm_t88rcucg1b7uk t69 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t66, t67, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tkn42u7na3t81 t70;
                GM_ST(uint8_t, (uint8_t *)&t70 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t70 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t70), t69);
                ((uint8_t *)&t70)[4] = 1;
                gm_l5 = t70;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            for (;;) {
                uint8_t t71 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
                if (!t71) {
                    goto gm_lb3;
                }
                gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                gm_l7 = t72;
                {
                    void * t73 = gm_l4;
                    gm_t88rcucg1b7uk t74 = gm_l7;
                    gm_f_kind_jcnt4hm((void *)&gm_l42, t73, GM_CONV(gm_csguankko4lmhd, t74));
                    {
                        {
                            {
                                {
                                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)13ULL));
                                    if (!t76) {
                                        goto gm_lb9;
                                    }
                                    gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l42) + 8));
                                    gm_l8 = t77;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)14ULL));
                                    if (!t79) {
                                        goto gm_lb10;
                                    }
                                    gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l42) + 8) + 4));
                                    gm_l8 = t80;
                                    goto gm_lb8;
                                }
gm_lb10:;
                                goto gm_lb7;
                            }
gm_lb8:;
                            void * t81 = gm_l0;
                            void * t82 = (void *)(((uint8_t *)t81) + 440);
                            void * t83 = gm_l4;
                            gm_t88rcucg1b7uk t84 = gm_l8;
                            gm_t88rcucg1b7uk t85 = gm_f_shallow_8ur803a((void *)NULL, cx, NULL, t82, t83, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkn42u7na3t81 t86;
                            GM_ST(uint8_t, (uint8_t *)&t86 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t86 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t86), t85);
                            ((uint8_t *)&t86)[4] = 1;
                            gm_l5 = t86;
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            goto gm_lb3;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 409, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
            }
        }
gm_lb3:;
        {
            {
                uint8_t t87 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
                if (!t87) {
                    goto gm_lb13;
                }
                gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                gm_l10 = t88;
                {
                    void * t89 = gm_l0;
                    void * t90 = GM_LD(void *, (((uint8_t *)t89) + 384));
                    gm_t88rcucg1b7uk t91 = gm_l10;
                    gm_f_struct_fields_chqu3it((void *)&gm_l44, t90, GM_CONV(gm_csguankko4lmhd, t91));
                }
                {
                    {
                        uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l44))[16] != 0);
                        if (t92) {
                            goto gm_lb15;
                        }
                        gm_l43 = ((uint8_t)0);
                        goto gm_lb14;
                    }
gm_lb15:;
                    {
                        gm_l43 = ((uint8_t)1);
                        goto gm_lb14;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 415, 23);
                }
gm_lb14:;
                uint8_t t93 = gm_l43;
                if (!t93) {
                    goto gm_lb13;
                }
                gm_b16_8 t94 = gm_l1;
                uint8_t t95 = gm_f_struct_literal_t1i9e66(t94);
                if (!t95) {
                    goto gm_lb13;
                }
                {
                    gm_trqfvmjtt4sij t96;
                    gm_f_list_6oos54v((void *)&t96, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l11 = t96;
                }
                gm_b16_8 t97 = gm_l1;
                gm_l12 = t97;
                gm_l13 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t98 = gm_l13;
                        uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint8_t t100 = (t98 < t99);
                        if (!t100) {
                            goto gm_lb17;
                        }
                        {
                            void * t101 = GM_LD(void *, ((uint8_t *)&gm_l12));
                            uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint64_t t103 = gm_l13;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)t101) + (uintptr_t)t103 * 144), 144);
                                    }
                                    {
                                        {
                                            uint8_t t104 = (uint8_t)((((uint8_t *)&F.l14))[32] != 0);
                                            if (!t104) {
                                                goto gm_lb23;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l15), ((uint8_t *)&F.l14), 32);
                                            }
                                            {
                                                gm_t08olq97rscn3 t105 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l15));
                                                gm_t5si4verbkncp t106 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)&F.l14) + 40));
                                                gm_tjtk8h3nu7tan t107;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t107 + 0), t105);
                                                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t107 + 32), t106);
                                                GM_ST(uint8_t, (uint8_t *)&F.l16 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&F.l16 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&F.l16 + 4, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&F.l16 + 0), ((uint8_t)1ULL));
                                                GM_ST(gm_tjtk8h3nu7tan, ((uint8_t *)&F.l16 + 8), t107);
                                            }
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        {
                                            gm_t5si4verbkncp t108 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)&F.l14) + 40));
                                            memset(&F.l16, 0, sizeof F.l16);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l16 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l16 + 8), t108);
                                        }
                                    }
gm_lb22:;
                                    {
                                        void * t109 = (void *)((uint8_t *)&F.l11);
                                        gm_tl874t2atnlh3 t110 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l14) + 40) + 80));
                                        gm_t7gks08e82ne4 t111 = GM_LD(gm_t7gks08e82ne4, ((uint8_t *)&F.l16));
                                        gm_tghiimnea794m t112;
                                        GM_ST(uint32_t, (uint8_t *)&t112 + 148, 0);
                                        GM_ST(gm_t7gks08e82ne4, ((uint8_t *)&t112 + 0), t111);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t112 + 136), t110);
                                        gm_b0_1 t113 = gm_f_push_jis5lhu((void *)NULL, cx, NULL, t109, &t112);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb20;
                                }
gm_lb21:;
                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 417, 9);
                            }
gm_lb20:;
                        }
gm_lb19:;
                        uint64_t t114 = gm_l13;
                        uint64_t r115; bool o116 = __builtin_add_overflow(t114, ((uint64_t)1ULL), &r115);
                        uint64_t t117 = r115;
                        gm_l13 = t117;
                    }
                }
gm_lb17:;
                void * t118 = gm_l0;
                gm_t88rcucg1b7uk t119 = gm_l10;
                gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                gm_tl874t2atnlh3 t122 = gm_l3;
                void * t123 = gm_f_conversion_2qjq323((void *)NULL, cx, NULL, t118, t119, t121, t122);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t123;
                goto gm_fret;
            }
gm_lb13:;
        }
gm_lb12:;
    }
    {
        gm_b16_8 t124 = gm_l1;
        uint8_t t125 = gm_f_has_spread_bndtpd6(t124);
        if (t125) {
            void * t126 = gm_l0;
            gm_b16_8 t127 = gm_l1;
            gm_tkn42u7na3t81 t128 = gm_l5;
            gm_tl874t2atnlh3 t129 = gm_l3;
            void * t130 = gm_f_spread_tuple_6180uqs((void *)NULL, cx, NULL, t126, t127, t128, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t130;
            goto gm_fret;
        }
        memset(&gm_l17, 0, sizeof gm_l17);
        {
            {
                uint8_t t131 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
                if (!t131) {
                    goto gm_lb25;
                }
                gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                gm_l18 = t132;
                {
                    {
                        {
                            void * t133 = gm_l4;
                            gm_t88rcucg1b7uk t134 = gm_l18;
                            gm_f_kind_jcnt4hm((void *)&gm_l45, t133, GM_CONV(gm_csguankko4lmhd, t134));
                        }
                        uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                        uint8_t t136 = (uint8_t)(t135 == ((uint8_t)12ULL));
                        if (!t136) {
                            goto gm_lb27;
                        }
                        gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l45) + 8));
                        gm_l19 = t137;
                        uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t140 = ((t138 == t139));
                        if (!t140) {
                            goto gm_lb27;
                        }
                        {
                            gm_b16_8 t141 = gm_l19;
                            GM_ST(uint8_t, (uint8_t *)&gm_l17 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l17 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l17 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l17), t141);
                            ((uint8_t *)&gm_l17)[16] = 1;
                        }
                        goto gm_lb26;
                    }
gm_lb27:;
                }
gm_lb26:;
                goto gm_lb24;
            }
gm_lb25:;
        }
gm_lb24:;
        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t143 = (t142 > ((uint64_t)0ULL));
        if (t143) {
            void * t144 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            {
                {
                    uint8_t t146 = (uint8_t)(((((uint8_t *)t144) + (uintptr_t)((uint64_t)0ULL) * 144))[32] != 0);
                    if (t146) {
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
                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 428, 32);
            }
gm_lb28:;
            uint8_t t147 = gm_l47;
            gm_l46 = t147;
        } else {
            gm_l46 = ((uint8_t)0);
        }
        uint8_t t148 = gm_l46;
        gm_l20 = t148;
        gm_b16_8 t149 = gm_l1;
        gm_l21 = t149;
        gm_l22 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t150 = gm_l22;
                uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                uint8_t t152 = (t150 < t151);
                if (!t152) {
                    goto gm_lb31;
                }
                {
                    void * t153 = GM_LD(void *, ((uint8_t *)&gm_l21));
                    uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint64_t t155 = gm_l22;
                    {
                        {
                            memmove(((uint8_t *)&F.l23), (((uint8_t *)t153) + (uintptr_t)t155 * 144), 144);
                            {
                                {
                                    uint8_t t156 = (uint8_t)((((uint8_t *)&F.l23))[32] != 0);
                                    if (t156) {
                                        goto gm_lb37;
                                    }
                                    gm_l48 = ((uint8_t)0);
                                    goto gm_lb36;
                                }
gm_lb37:;
                                {
                                    gm_l48 = ((uint8_t)1);
                                    goto gm_lb36;
                                }
gm_lb38:;
                                gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 430, 13);
                            }
gm_lb36:;
                            uint8_t t157 = gm_l48;
                            uint8_t t158 = gm_l20;
                            uint8_t t159 = (!(t157 == t158));
                            if (t159) {
                                void * t160 = gm_l0;
                                gm_tl874t2atnlh3 t161 = gm_l3;
                                gm_b16_8 t162;
                                GM_ST(void *, (uint8_t *)&t162, (void *)(gm_serasf77ce9g3));
                                GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(51));
                                gm_b0_1 t163 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t160, t161, t162);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb31;
                            }
                            goto gm_lb34;
                        }
gm_lb35:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 429, 5);
                    }
gm_lb34:;
                }
gm_lb33:;
                uint64_t t164 = gm_l22;
                uint64_t r165; bool o166 = __builtin_add_overflow(t164, ((uint64_t)1ULL), &r165);
                uint64_t t167 = r165;
                gm_l22 = t167;
            }
        }
gm_lb31:;
    }
    {
        gm_trqfvmjtt4sij t168;
        gm_f_list_vp1djv1_2((void *)&t168, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l24 = t168;
        gm_b16_8 t169 = gm_l1;
        gm_l25 = t169;
        gm_l26 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t170 = gm_l26;
                uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                uint8_t t172 = (t170 < t171);
                if (!t172) {
                    goto gm_lb39;
                }
                {
                    {
                        uint64_t t173 = gm_l26;
                        void * t174 = GM_LD(void *, ((uint8_t *)&gm_l25));
                        uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint64_t t176 = gm_l26;
                        gm_t73fjcitlc1g0 t177 = GM_LD(gm_t73fjcitlc1g0, (((uint8_t *)t174) + (uintptr_t)t176 * 144));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l49 + 0), t173);
                        GM_ST(gm_t73fjcitlc1g0, ((uint8_t *)&gm_l49 + 8), t177);
                    }
                    {
                        {
                            uint64_t t178 = GM_LD(uint64_t, ((uint8_t *)&gm_l49));
                            gm_l27 = t178;
                            {
                                memmove(((uint8_t *)&F.l28), (((uint8_t *)&gm_l49) + 8), 144);
                            }
                            gm_tkn42u7na3t81 t179;
                            memset(&t179, 0, sizeof t179);
                            gm_l29 = t179;
                            {
                                {
                                    uint8_t t180 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                                    if (!t180) {
                                        goto gm_lb45;
                                    }
                                    gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                                    gm_l30 = t181;
                                    void * t182 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                    uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint64_t t184 = gm_l27;
                                    if ((uintptr_t)t184 >= (uintptr_t)(t183)) gm_trap_index((uintptr_t)t184, t183, gm_srch2l5nl06vsci, 438, 42);
                                    gm_t88rcucg1b7uk t185 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t182) + (uintptr_t)t184 * 4));
                                    gm_tkn42u7na3t81 t186;
                                    GM_ST(uint8_t, (uint8_t *)&t186 + 5, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t186 + 6, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t186), t185);
                                    ((uint8_t *)&t186)[4] = 1;
                                    gm_l29 = t186;
                                    goto gm_lb44;
                                }
gm_lb45:;
                            }
gm_lb44:;
                            void * t187 = gm_l0;
                            void * t188 = (void *)(((uint8_t *)&F.l28) + 40);
                            gm_tkn42u7na3t81 t189 = gm_l29;
                            void * t190 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t187, t188, t189);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t190;
                            void * t191 = gm_l0;
                            void * t192 = gm_l31;
                            gm_tkn42u7na3t81 t193 = gm_l29;
                            void * t194 = gm_f_coerce_element_9ue7d7u((void *)NULL, cx, NULL, t191, t192, t193);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t194;
                            void * t195 = gm_l0;
                            void * t196 = gm_l31;
                            gm_b16_8 t197;
                            GM_ST(void *, (uint8_t *)&t197, (void *)(gm_sj4o6222mnbmq));
                            GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(15));
                            uint8_t t198 = gm_f_reject_second_class_c561fm5((void *)NULL, cx, NULL, t195, t196, t197);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t199 = (void *)((uint8_t *)&F.l24);
                                void * t200 = gm_l31;
                                gm_b0_1 t201 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t199, &(*(gm_th7vjdre624ls *)((uint8_t *)t200)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb42;
                        }
gm_lb43:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 436, 5);
                    }
gm_lb42:;
                }
gm_lb41:;
                uint64_t t202 = gm_l26;
                uint64_t r203; bool o204 = __builtin_add_overflow(t202, ((uint64_t)1ULL), &r203);
                uint64_t t205 = r203;
                gm_l26 = t205;
            }
        }
gm_lb39:;
    }
    {
        gm_trqfvmjtt4sij t206;
        gm_f_list_epvducg((void *)&t206, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t206;
        uint8_t t207 = gm_l20;
        if (t207) {
            gm_b16_8 t208 = gm_l1;
            gm_l33 = t208;
            gm_l34 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t209 = gm_l34;
                    uint64_t t210 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    uint8_t t211 = (t209 < t210);
                    if (!t211) {
                        goto gm_lb46;
                    }
                    {
                        {
                            uint64_t t212 = gm_l34;
                            void * t213 = GM_LD(void *, ((uint8_t *)&gm_l33));
                            uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                            uint64_t t215 = gm_l34;
                            gm_t73fjcitlc1g0 t216 = GM_LD(gm_t73fjcitlc1g0, (((uint8_t *)t213) + (uintptr_t)t215 * 144));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l50 + 0), t212);
                            GM_ST(gm_t73fjcitlc1g0, ((uint8_t *)&gm_l50 + 8), t216);
                        }
                        {
                            {
                                uint64_t t217 = GM_LD(uint64_t, ((uint8_t *)&gm_l50));
                                gm_l35 = t217;
                                memmove(((uint8_t *)&F.l36), (((uint8_t *)&gm_l50) + 8), 144);
                                {
                                    {
                                        uint8_t t218 = (uint8_t)((((uint8_t *)&F.l36))[32] != 0);
                                        if (!t218) {
                                            goto gm_lb52;
                                        }
                                        memmove(((uint8_t *)&gm_l37), ((uint8_t *)&F.l36), 32);
                                        gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l37));
                                        gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        uint8_t t221 = 0;
                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t220) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t220))) + i * 16, ((uint8_t *)&t219))) { t221 = 1; break; }
                                        uint8_t t222 = (uint8_t)(t221);
                                        if (t222) {
                                            void * t223 = gm_l0;
                                            gm_tl874t2atnlh3 t224 = gm_l3;
                                            gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l37));
                                            gm_tnpifv20irnph t226;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t226 + 0), t225);
                                            gm_b16_8 t227 = gm_f_format_6nmb1bf((void *)NULL, cx, NULL, t226);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&t227));
                                            gm_b0_1 t229 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t223, t224, t228);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t230 = (void *)((uint8_t *)&F.l32);
                                        gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l37));
                                        gm_b0_1 t232 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t230, t231);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb51;
                                    }
gm_lb52:;
                                }
gm_lb51:;
                                goto gm_lb49;
                            }
gm_lb50:;
                            gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 446, 9);
                        }
gm_lb49:;
                    }
gm_lb48:;
                    uint64_t t233 = gm_l34;
                    uint64_t r234; bool o235 = __builtin_add_overflow(t233, ((uint64_t)1ULL), &r234);
                    uint64_t t236 = r234;
                    gm_l34 = t236;
                }
            }
gm_lb46:;
        }
        gm_trqfvmjtt4sij t237;
        gm_f_list_nof7vfj((void *)&t237, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l38 = t237;
        gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
        gm_l39 = t238;
        gm_l40 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t239 = gm_l40;
                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                uint8_t t241 = (t239 < t240);
                if (!t241) {
                    goto gm_lb53;
                }
                {
                    void * t242 = GM_LD(void *, ((uint8_t *)&gm_l39));
                    uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                    uint64_t t244 = gm_l40;
                    {
                        {
                            memmove(((uint8_t *)&F.l41), (((uint8_t *)t242) + (uintptr_t)t244 * 88), 88);
                            void * t245 = (void *)((uint8_t *)&F.l38);
                            gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l41));
                            gm_b0_1 t247 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t245, t246);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb56;
                        }
gm_lb57:;
                        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 456, 5);
                    }
gm_lb56:;
                }
gm_lb55:;
                uint64_t t248 = gm_l40;
                uint64_t r249; bool o250 = __builtin_add_overflow(t248, ((uint64_t)1ULL), &r249);
                uint64_t t251 = r249;
                gm_l40 = t251;
            }
        }
gm_lb53:;
    }
    {
        void * t252 = gm_l4;
        gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
        gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
        gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
        gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&t255));
        gm_t6j6smj7qoctu t257;
        GM_ST(gm_b16_8, ((uint8_t *)&t257 + 0), t254);
        GM_ST(gm_b16_8, ((uint8_t *)&t257 + 16), t256);
        gm_t53at80pfdus3 t258;
        GM_ST(uint8_t, (uint8_t *)&t258 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t258 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t258 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t258 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t258 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t258 + 0), ((uint8_t)12ULL));
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t258 + 8), t257);
        gm_t88rcucg1b7uk t259 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t252, &t258);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
        gm_tl874t2atnlh3 t261 = gm_l3;
        gm_tmun1frmr8p8u t262;
        memset(&t262, 0, sizeof t262);
        GM_ST(uint8_t, ((uint8_t *)&t262 + 0), ((uint8_t)34ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t262 + 8), t260);
        void * t263 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t259, &t262, t261);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t263;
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
__attribute__((aligned(4))) void * gm_f_type_is_683ln2e(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_type_is_683ln2e F;
    void * gm_l0; /* cx */
    uint8_t gm_l1; /* negated */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t88rcucg1b7uk gm_l5; /* a */
    gm_t88rcucg1b7uk gm_l6; /* b */
    GM_STACK_CHECK(&F, 623u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    void * t2 = gm_l0;
    void * t3 = gm_l2;
    uint8_t t4 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t6 = gm_l0;
        void * t7 = gm_l3;
        uint8_t t8 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t9 = (uint8_t)!t8;
        gm_l7 = t9;
    }
    uint8_t t10 = gm_l7;
    if (t10) {
        void * t11 = gm_l0;
        gm_tl874t2atnlh3 t12 = gm_l4;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sk531tvbsm11t));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(43));
        gm_b0_1 t14 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t15 = gm_l0;
        void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
        gm_tl874t2atnlh3 t17 = gm_l4;
        void * t18 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t18;
        goto gm_fret;
    }
    void * t19 = gm_l0;
    void * t20 = gm_l2;
    gm_t88rcucg1b7uk t21 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t21;
    void * t22 = gm_l0;
    void * t23 = gm_l3;
    gm_t88rcucg1b7uk t24 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t24;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_t88rcucg1b7uk t28 = gm_l5;
    uint8_t t29 = gm_f_is_error_8k27gd1(t27, GM_CONV(gm_csguankko4lmhd, t28));
    if (t29) {
        gm_l8 = ((uint8_t)1);
    } else {
        void * t30 = gm_l0;
        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
        void * t32 = (void *)(((uint8_t *)t31) + 8);
        gm_t88rcucg1b7uk t33 = gm_l6;
        uint8_t t34 = gm_f_is_error_8k27gd1(t32, GM_CONV(gm_csguankko4lmhd, t33));
        gm_l8 = t34;
    }
    uint8_t t35 = gm_l8;
    if (t35) {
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
    void * t40 = gm_l0;
    void * t41 = GM_LD(void *, (((uint8_t *)t40) + 384));
    void * t42 = (void *)(((uint8_t *)t41) + 8);
    gm_t88rcucg1b7uk t43 = gm_l5;
    uint8_t t44 = gm_f_has_param_u9t0efs(t42, GM_CONV(gm_csguankko4lmhd, t43));
    if (t44) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_t88rcucg1b7uk t48 = gm_l6;
        uint8_t t49 = gm_f_has_param_u9t0efs(t47, GM_CONV(gm_csguankko4lmhd, t48));
        gm_l9 = t49;
    }
    uint8_t t50 = gm_l9;
    if (t50) {
        void * t51 = gm_l0;
        void * t52 = GM_LD(void *, (((uint8_t *)t51) + 384));
        void * t53 = (void *)(((uint8_t *)t52) + 8);
        gm_t88rcucg1b7uk t54 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t55 = gm_l5;
        gm_t88rcucg1b7uk t56 = gm_l6;
        uint8_t t57 = gm_l1;
        gm_t3rcjibl8kkg4 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 10, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t58 + 0), t55);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t58 + 4), t56);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 8), t57);
        gm_tl874t2atnlh3 t59 = gm_l4;
        gm_tmun1frmr8p8u t60;
        memset(&t60, 0, sizeof t60);
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)12ULL));
        GM_ST(gm_t3rcjibl8kkg4, ((uint8_t *)&t60 + 8), t58);
        void * t61 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t54, &t60, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t61;
        goto gm_fret;
    }
    void * t62 = gm_l0;
    void * t63 = GM_LD(void *, (((uint8_t *)t62) + 384));
    void * t64 = (void *)(((uint8_t *)t63) + 8);
    gm_t88rcucg1b7uk t65 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t66 = gm_l5;
    gm_t88rcucg1b7uk t67 = gm_l6;
    uint8_t t68 = (gm_eq9m6mvtmgde(((uint8_t *)&t66), ((uint8_t *)&t67)));
    uint8_t t69 = gm_l1;
    uint8_t t70 = (!(t68 == t69));
    gm_tl874t2atnlh3 t71 = gm_l4;
    gm_tmun1frmr8p8u t72;
    memset(&t72, 0, sizeof t72);
    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)3ULL));
    GM_ST(uint8_t, ((uint8_t *)&t72 + 8), t70);
    void * t73 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t65, &t72, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t73;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_type_operand_ta2mhln(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void * gm_f_untyped_literal_pfu1ft4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_untyped_literal_pfu1ft4 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    void * gm_l6; /* zero */
    uint8_t gm_l7; /* b */
    GM_STACK_CHECK(&F, 819u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l8;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_l3 = t9;
    void * t10 = gm_l1;
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t10) + 8), 48);
            }
            {
                void * t13 = gm_l0;
                void * t14 = (void *)(((uint8_t *)t13) + 440);
                void * t15 = gm_l3;
                gm_t9qkh0rsooc8d t16;
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
                gm_t88rcucg1b7uk t17 = gm_f_new_var_up2m1nq((void *)NULL, cx, NULL, t14, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tbci5ospk5nnn t18 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l4));
                gm_tl874t2atnlh3 t19 = gm_l2;
                gm_tmun1frmr8p8u t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t20 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t20 + 8), t18);
                void * t21 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t17, &t20, t19);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t21;
                goto gm_fret;
            }
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)1ULL));
            if (!t23) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&F.l5), (((uint8_t *)t10) + 8), 96);
            }
            {
                void * t24 = gm_l0;
                void * t25 = (void *)(((uint8_t *)t24) + 440);
                void * t26 = gm_l3;
                gm_t9qkh0rsooc8d t27;
                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)1ULL));
                gm_t88rcucg1b7uk t28 = gm_f_new_var_up2m1nq((void *)NULL, cx, NULL, t25, t26, t27);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tmun1frmr8p8u t29;
                gm_f_untyped_float_m6lbr0g((void *)&t29, (void *)NULL, cx, NULL, &(*(gm_tngtuiuskn938 *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t30 = gm_l2;
                void * t31 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t28, &t29, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t31;
                goto gm_fret;
            }
        }
gm_lb3:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)2ULL));
            if (!t33) {
                goto gm_lb4;
            }
            {
                void * t34 = gm_l0;
                void * t35 = (void *)(((uint8_t *)t34) + 440);
                void * t36 = gm_l3;
                gm_t9qkh0rsooc8d t37;
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)1ULL));
                gm_t88rcucg1b7uk t38 = gm_f_new_var_up2m1nq((void *)NULL, cx, NULL, t35, t36, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tngtuiuskn938 t39;
                gm_f_zero_9r6o7sj((void *)&t39, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tmun1frmr8p8u t40;
                gm_f_untyped_float_m6lbr0g((void *)&t40, (void *)NULL, cx, NULL, &t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t41 = gm_l2;
                void * t42 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t38, &t40, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t42;
            }
            {
                void * t43 = gm_l6;
                gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t43));
                void * t45 = gm_l6;
                gm_t9qkh0rsooc8d t46;
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
                gm_t8ghgl2jj0qha t47;
                GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 0), t46);
                GM_ST(void *, ((uint8_t *)&t47 + 8), t45);
                gm_tl874t2atnlh3 t48 = gm_l2;
                gm_tmun1frmr8p8u t49;
                memset(&t49, 0, sizeof t49);
                GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)28ULL));
                GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t49 + 8), t47);
                void * t50 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t44, &t49, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t50;
                goto gm_fret;
            }
        }
gm_lb4:;
        {
            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t10) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
            if (!t52) {
                goto gm_lb5;
            }
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t10) + 8));
            gm_l7 = t53;
            void * t54 = gm_l3;
            gm_t88rcucg1b7uk t55 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t56 = gm_l7;
            gm_tl874t2atnlh3 t57 = gm_l2;
            gm_tmun1frmr8p8u t58;
            memset(&t58, 0, sizeof t58);
            GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)3ULL));
            GM_ST(uint8_t, ((uint8_t *)&t58 + 8), t56);
            void * t59 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t55, &t58, t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t59;
            goto gm_fret;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srch2l5nl06vsci, 392, 5);
    }
gm_lb1:;
    void * t60 = gm_l8;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_value_param_ty_qrv22u4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_value_param_ty_qrv22u4 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* pid */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk gm_l3;
    gm_tnnjeerolos0a gm_l4;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
            uint32_t t6 = gm_l1;
            gm_tnnjeerolos0a t7 = gm_f_param_kind_a0aikmb(t5, t6);
            gm_l4 = t7;
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)2ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 4));
            gm_l2 = t10;
            gm_t88rcucg1b7uk t11 = gm_l2;
            F.ret = t11;
            goto gm_fret;
            gm_l3 = GM_ZERO(gm_t88rcucg1b7uk);
            goto gm_lb1;
        }
gm_lb2:;
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_t88rcucg1b7uk t15 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t15;
        goto gm_fret;
        gm_l3 = GM_ZERO(gm_t88rcucg1b7uk);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t16 = gm_l3;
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
