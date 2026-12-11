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
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint16_t f0; uint16_t f1; uint16_t f2; uint16_t f3; } gm_thi29bned6br9;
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
typedef struct { gm_t88rcucg1b7uk a[4]; } gm_t3f48nlotlk49;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_t9qkh0rsooc8d a[56]; } gm_t5kdmrivid97p;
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
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
_Static_assert(sizeof(gm_thi29bned6br9) == 8 && _Alignof(gm_thi29bned6br9) == 2 && offsetof(gm_thi29bned6br9, f0) == 0 && offsetof(gm_thi29bned6br9, f1) == 2 && offsetof(gm_thi29bned6br9, f2) == 4 && offsetof(gm_thi29bned6br9, f3) == 6, "layout of `(u16, u16, u16, u16)`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; } gm_tif3elqk01bdl;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t pe[4]; } gm_tjbmaq4d1oucg;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk a[6]; } gm_tkfae4jn3ufjc;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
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
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { gm_tjbmaq4d1oucg f0; uint8_t f1; uint8_t pe[7]; } gm_t33n0l69h606q;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3f48nlotlk49) == 16 && _Alignof(gm_t3f48nlotlk49) == 4 && offsetof(gm_t3f48nlotlk49, a) == 0, "layout of `[4]Ty`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t5kdmrivid97p) == 56 && _Alignof(gm_t5kdmrivid97p) == 1 && offsetof(gm_t5kdmrivid97p, a) == 0, "layout of `[56]SysOp`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?Punct`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tif3elqk01bdl) == 96 && _Alignof(gm_tif3elqk01bdl) == 8 && offsetof(gm_tif3elqk01bdl, f0) == 0 && offsetof(gm_tif3elqk01bdl, f1) == 16 && offsetof(gm_tif3elqk01bdl, f2) == 32 && offsetof(gm_tif3elqk01bdl, f3) == 48 && offsetof(gm_tif3elqk01bdl, f4) == 64 && offsetof(gm_tif3elqk01bdl, f5) == 80, "layout of `(string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tjbmaq4d1oucg) == 32 && _Alignof(gm_tjbmaq4d1oucg) == 8 && offsetof(gm_tjbmaq4d1oucg, f0) == 0 && offsetof(gm_tjbmaq4d1oucg, f1) == 8 && offsetof(gm_tjbmaq4d1oucg, f2) == 24, "layout of `SysSig`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkfae4jn3ufjc) == 24 && _Alignof(gm_tkfae4jn3ufjc) == 4 && offsetof(gm_tkfae4jn3ufjc, a) == 0, "layout of `[6]Ty`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t33n0l69h606q) == 40 && _Alignof(gm_t33n0l69h606q) == 8 && offsetof(gm_t33n0l69h606q, f0) == 0 && offsetof(gm_t33n0l69h606q, f1) == 32, "layout of `?SysSig`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; uint8_t f2; uint8_t pe[7]; } gm_t59juu943t8sl;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbci5ospk5nnn f2; } gm_tckdobunaulee;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t419mo45g7j0a v0; void * v1; } f1; } gm_th1g69d7vpipg;
typedef struct { gm_tbci5ospk5nnn f0; uint8_t f1; uint8_t pe[7]; } gm_thrdpodrs8pgt;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_tddtjfggdat0d f0; uint8_t f1; uint8_t pe[7]; } gm_tt775pork2bs8;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t59juu943t8sl) == 104 && _Alignof(gm_t59juu943t8sl) == 8 && offsetof(gm_t59juu943t8sl, f0) == 0 && offsetof(gm_t59juu943t8sl, f1) == 48 && offsetof(gm_t59juu943t8sl, f2) == 96, "layout of `(lo: Int, hi: Int, inclusive: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; void * v1; gm_t59juu943t8sl v2; void * v3; void * v4; void * v5; gm_ttggq7ng4kp3p v6; gm_b16_8 v7; gm_b16_8 v8; } f1; } gm_tb38v5s9j1r32;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tckdobunaulee) == 72 && _Alignof(gm_tckdobunaulee) == 8 && offsetof(gm_tckdobunaulee, f0) == 0 && offsetof(gm_tckdobunaulee, f1) == 16 && offsetof(gm_tckdobunaulee, f2) == 24, "layout of `VariantDef`");
_Static_assert(sizeof(gm_th1g69d7vpipg) == 40 && _Alignof(gm_th1g69d7vpipg) == 8 && offsetof(gm_th1g69d7vpipg, f0) == 0 && offsetof(gm_th1g69d7vpipg, f1) == 8, "layout of `WriteSink`");
_Static_assert(sizeof(gm_thrdpodrs8pgt) == 56 && _Alignof(gm_thrdpodrs8pgt) == 8 && offsetof(gm_thrdpodrs8pgt, f0) == 0 && offsetof(gm_thrdpodrs8pgt, f1) == 48, "layout of `?Int`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; void * v13; void * v14; gm_t3mf58gv9kf3n v15; void * v16; gm_tlljg61a2ctgq v17; gm_t3mf58gv9kf3n v18; gm_tao63pk3r18v5 v19; gm_tioie2ju3q4ul v20; gm_tupk62cr6lbdu v21; void * v22; gm_tgtub0v94d5u5 v23; gm_tgtub0v94d5u5 v24; gm_tgtub0v94d5u5 v25; gm_t3mf58gv9kf3n v26; gm_t3mf58gv9kf3n v27; void * v28; void * v29; void * v30; void * v31; void * v32; gm_tpe1hv3fekn05 v33; void * v34; void * v35; gm_tibupt4dmcqai v36; void * v37; void * v38; void * v39; void * v40; void * v41; gm_t79rbdv4rafe5 v42; void * v43; gm_tchr52g0ema53 v44; gm_t1s75i08qtptd v45; gm_t3mf58gv9kf3n v46; gm_tet9guhev5r4u v47; } f1; } gm_tkb7965eurue0;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_tt775pork2bs8) == 56 && _Alignof(gm_tt775pork2bs8) == 8 && offsetof(gm_tt775pork2bs8, f0) == 0 && offsetof(gm_tt775pork2bs8, f1) == 48, "layout of `?FnTy`");
_Static_assert(sizeof(gm_tb38v5s9j1r32) == 112 && _Alignof(gm_tb38v5s9j1r32) == 8 && offsetof(gm_tb38v5s9j1r32, f0) == 0 && offsetof(gm_tb38v5s9j1r32, f1) == 8, "layout of `PatKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tb38v5s9j1r32 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tc9qv69frb08e;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tkb7965eurue0 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tjvju1g01nmsh;
_Static_assert(sizeof(gm_tkb7965eurue0) == 72 && _Alignof(gm_tkb7965eurue0) == 8 && offsetof(gm_tkb7965eurue0, f0) == 0 && offsetof(gm_tkb7965eurue0, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; gm_tiilmfd16v3fc v3; gm_tnpifv20irnph v4; uint32_t v5; gm_tcc1rq4n1avb2 v6; gm_t88rcucg1b7uk v7; gm_tkhefsnf04npe v8; uint64_t v9; gm_t88rcucg1b7uk v10; } f1; } gm_tp38dar543rag;
typedef struct { gm_t1s75i08qtptd f0; gm_tjvju1g01nmsh f1; uint8_t f2; uint8_t pe[7]; } gm_t210hqmf9borq;
typedef struct { gm_t08olq97rscn3 f0; gm_tjvju1g01nmsh f1; } gm_tb5ao4ufks8mu;
_Static_assert(sizeof(gm_tc9qv69frb08e) == 136 && _Alignof(gm_tc9qv69frb08e) == 8 && offsetof(gm_tc9qv69frb08e, f0) == 0 && offsetof(gm_tc9qv69frb08e, f1) == 8 && offsetof(gm_tc9qv69frb08e, f2) == 120, "layout of `Pat`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
_Static_assert(sizeof(gm_tjvju1g01nmsh) == 96 && _Alignof(gm_tjvju1g01nmsh) == 8 && offsetof(gm_tjvju1g01nmsh, f0) == 0 && offsetof(gm_tjvju1g01nmsh, f1) == 8 && offsetof(gm_tjvju1g01nmsh, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tp38dar543rag) == 112 && _Alignof(gm_tp38dar543rag) == 8 && offsetof(gm_tp38dar543rag, f0) == 0 && offsetof(gm_tp38dar543rag, f1) == 8, "layout of `DeclValue`");
_Static_assert(sizeof(gm_t210hqmf9borq) == 144 && _Alignof(gm_t210hqmf9borq) == 8 && offsetof(gm_t210hqmf9borq, f0) == 0 && offsetof(gm_t210hqmf9borq, f1) == 40 && offsetof(gm_t210hqmf9borq, f2) == 136, "layout of `TupleElem`");
_Static_assert(sizeof(gm_tb5ao4ufks8mu) == 128 && _Alignof(gm_tb5ao4ufks8mu) == 8 && offsetof(gm_tb5ao4ufks8mu, f0) == 0 && offsetof(gm_tb5ao4ufks8mu, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjvju1g01nmsh v0; gm_tb5ao4ufks8mu v1; gm_tjvju1g01nmsh v2; } f1; } gm_toolbt3gjr84n;
typedef struct { gm_toolbt3gjr84n f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tbvsttndb8sva;
_Static_assert(sizeof(gm_toolbt3gjr84n) == 136 && _Alignof(gm_toolbt3gjr84n) == 8 && offsetof(gm_toolbt3gjr84n, f0) == 0 && offsetof(gm_toolbt3gjr84n, f1) == 8, "layout of `ArgKind`");
_Static_assert(sizeof(gm_tbvsttndb8sva) == 152 && _Alignof(gm_tbvsttndb8sva) == 8 && offsetof(gm_tbvsttndb8sva, f0) == 0 && offsetof(gm_tbvsttndb8sva, f1) == 136, "layout of `Arg`");
struct gm_fr_adt_name_h7mjik7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_asm_entries_rl37bro {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* out */
    gm_t210hqmf9borq l8; /* el */
    gm_b16_8 ret;
};
struct gm_fr_asm_intrinsic_k1iq647 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* exprs */
    gm_tbvsttndb8sva l7; /* a */
    gm_tjvju1g01nmsh l8; /* e */
    gm_trqfvmjtt4sij l10; /* vals */
    gm_tjvju1g01nmsh l22; /* en */
    gm_tjvju1g01nmsh l35; /* c */
    void * ret;
};
struct gm_fr_asm_scalar_40g80dk {
    gm_frame h;
    gm_t53at80pfdus3 l3; /* k */
    uint8_t ret;
};
struct gm_fr_atomic_intrinsic_3043q6b {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* exprs */
    gm_tjvju1g01nmsh l15; /* e */
    gm_trqfvmjtt4sij l17; /* vals */
    gm_t53at80pfdus3 l24; /* ek */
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
struct gm_fr_coerced_args_csd6vvs {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* vals */
    gm_tjvju1g01nmsh l7; /* e */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_const_str_here_o6es0l2 {
    gm_frame h;
    gm_tl572d7579hns ret;
};
struct gm_fr_copy_intrinsic_927eg0q {
    gm_frame h;
    gm_tjvju1g01nmsh l4; /* d */
    gm_tjvju1g01nmsh l5; /* s */
    gm_trqfvmjtt4sij l10; /* vals */
    void * ret;
};
struct gm_fr_copy_pmkg67r {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_3v2gjd4_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8ckfo47 {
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
struct gm_fr_empty_slice_fa4sjvq {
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
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_2q04ubc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3mo2tb7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_44833dr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4beh42v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_506scju {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5lk0c41 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6hk79kh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_79vtsvt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7hpupod {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aa62g71 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ahgk48j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aoqs6rj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c6vg145 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ci5hb2n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dsemf9s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e79cvtl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_etfk1pg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fpoafkq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gv8amah {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_it2vapt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lc07prd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_li1975k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ltbcfgo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rqvn133 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_sphfl1m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u86is8s {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_vddm9q0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vlf90rk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hash_intrinsic_ondgght {
    gm_frame h;
    gm_tjvju1g01nmsh l4; /* xe */
    gm_tjvju1g01nmsh l5; /* se */
    gm_trqfvmjtt4sij l11; /* vals */
    void * ret;
};
struct gm_fr_heap_intrinsic_rbu92n5 {
    gm_frame h;
    gm_trqfvmjtt4sij l12; /* l */
    gm_trqfvmjtt4sij l17; /* l */
    void * ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_int_limit_nncqn56 {
    gm_frame h;
    gm_thrdpodrs8pgt ret;
};
struct gm_fr_intrinsic_type_arg_r5v6eil {
    gm_frame h;
    gm_tjvju1g01nmsh l5; /* e */
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_intrinsic_usmsf3f {
    gm_frame h;
    gm_tet9guhev5r4u l1; /* i */
    gm_tjvju1g01nmsh l7; /* x */
    gm_tjvju1g01nmsh l10; /* b */
    void * ret;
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
struct gm_fr_layout_intrinsic_2fccc2b {
    gm_frame h;
    void * ret;
};
struct gm_fr_layout_pending_6448s71 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_limit_intrinsic_iv84b1j {
    gm_frame h;
    gm_tbci5ospk5nnn l7; /* v */
    void * ret;
};
struct gm_fr_list_58nr42v_2 {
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
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_make_r4pbu77 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* m */
    gm_trqfvmjtt4sij l2; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_memory_order_ty_gfen1h0 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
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
struct gm_fr_neg_agd5c5k {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_never_ty_b949mgo {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_numeric_intrinsic_35ku5ld {
    gm_frame h;
    gm_tbvsttndb8sva l10; /* a */
    gm_trqfvmjtt4sij l11; /* vals */
    gm_tbvsttndb8sva l14; /* a */
    gm_tjvju1g01nmsh l15; /* e */
    void * ret;
};
struct gm_fr_offset_of_intrinsic_un7ah9l {
    gm_frame h;
    gm_tjvju1g01nmsh l7; /* fe */
    void * ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_expr_q6kn0hn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_optional_rh6okj3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_prefetch_intrinsic_ndfa4ud {
    gm_frame h;
    gm_tjvju1g01nmsh l3; /* pe */
    gm_trqfvmjtt4sij l6; /* stmts */
    void * ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_bits_glps5i7 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_ptr_t1h2m2d {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_tjvju1g01nmsh l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_th7vjdre624ls l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705 {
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
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shl_qqecl81 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn ret;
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
struct gm_fr_stack_size_intrinsic_vvuksus {
    gm_frame h;
    gm_tjvju1g01nmsh l3; /* fe */
    void * ret;
};
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_sub_pktm5cr {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_sys_intrinsic_abk2fag {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* vals */
    gm_tjvju1g01nmsh l9; /* e */
    void * ret;
};
struct gm_fr_sys_sig_281pr5s {
    gm_frame h;
    gm_t5kdmrivid97p l14; /* <tmp> */
    gm_t33n0l69h606q ret;
};
struct gm_fr_thread_entry_arg_ntrv19l {
    gm_frame h;
    gm_tddtjfggdat0d l6; /* sig */
    void * ret;
};
struct gm_fr_tys1_iubdpsh {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_tys2_lee81cn {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* l */
    gm_b16_8 ret;
};
struct gm_fr_tys3_rfsl91n {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* l */
    gm_b16_8 ret;
};
struct gm_fr_tys5_4sua51g {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* l */
    gm_b16_8 ret;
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
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_variant_name_intrinsic_29ejnoe {
    gm_frame h;
    gm_tjvju1g01nmsh l4; /* xe */
    gm_trqfvmjtt4sij l9; /* arms */
    void * ret;
};
struct gm_fr_variants_intrinsic_er3n73m {
    gm_frame h;
    gm_tckdobunaulee l10; /* v */
    gm_trqfvmjtt4sij l11; /* elems */
    void * ret;
};
struct gm_fr_write_intrinsic_7k2toqe {
    gm_frame h;
    gm_tbvsttndb8sva l7; /* a */
    gm_tjvju1g01nmsh l8; /* sink_e */
    gm_tjvju1g01nmsh l9; /* template */
    gm_tt775pork2bs8 l14; /* mut_sig */
    gm_tddtjfggdat0d l15; /* sig */
    gm_tddtjfggdat0d l16; /* sig */
    gm_tddtjfggdat0d l17; /* sig */
    void * ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_adt_name_h7mjik7(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_asm_entries_rl37bro(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void * gm_f_asm_intrinsic_k1iq647(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_asm_scalar_40g80dk(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_atomic_intrinsic_3043q6b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_l1kjtap(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_build_write_k6dcf8r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_coerced_args_csd6vvs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_compile_error_qlau792(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_const_str_here_o6es0l2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_copy_intrinsic_927eg0q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_fiber_intrinsic_os7v2ur(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2q04ubc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3mo2tb7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_44833dr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4beh42v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_506scju(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5lk0c41(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6hk79kh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79vtsvt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7hpupod(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aa62g71(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aoqs6rj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c6vg145(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ci5hb2n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsemf9s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e79cvtl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_etfk1pg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fpoafkq(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gv8amah(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_it2vapt(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc07prd(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_li1975k(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ltbcfgo(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rqvn133(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sphfl1m(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u86is8s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vddm9q0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vlf90rk(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_has_spread_bndtpd6(gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_hash_intrinsic_ondgght(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_heap_intrinsic_rbu92n5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) void gm_f_int_limit_nncqn56(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_intrinsic_type_arg_r5v6eil(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint64_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_intrinsic_usmsf3f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_is_c_union_p1r4eve(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_layout_intrinsic_2fccc2b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint8_t gm_f_layout_pending_6448s71(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_limit_intrinsic_iv84b1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_mag_shl_5df643p(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_make_r4pbu77(void *gm_out, uint8_t a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_memory_order_ty_gfen1h0(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_migrate_l0jtj2l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_pat_hr2l6c4(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_never_ty_b949mgo(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_new_1b2khgi(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_numeric_intrinsic_35ku5ld(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_offset_of_intrinsic_un7ah9l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_param_has_2r09oc7(void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_pending_layout_ikknuv1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_prefetch_intrinsic_ndfa4ud(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_ptr_bits_glps5i7(void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_effects_0eel5vu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_signed_add_ek0dpmo(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint8_t a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_soa_columns_tuple_ns477md(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_source_location_nc1oola(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_stack_size_0gijrqq(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_stack_size_intrinsic_vvuksus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_static_assert_k8dt551(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_sys_effect_97o96a1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_sys_intrinsic_abk2fag(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_sys_name_pcdoujk(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_sys_set_pqe8mto(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_sys_sig_281pr5s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_thread_entry_arg_ntrv19l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_trim_8rdppmk(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys1_iubdpsh(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_tys5_4sua51g(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_unit_ohk62mc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_variant_name_intrinsic_29ejnoe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_variants_intrinsic_er3n73m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_write_intrinsic_7k2toqe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern uint8_t gm_c3t36dlh4g5[16] __attribute__((aligned(8)));
extern uint8_t gm_k16cm0fk4h4[40] __attribute__((aligned(8)));
extern uint8_t gm_k3rg0rcn2gh[40] __attribute__((aligned(8)));
extern uint8_t gm_kqo3mlkd8q1[40] __attribute__((aligned(8)));
extern const uint8_t gm_s0hlhgvgnhpal[60];
extern const uint8_t gm_s0tfhmgv1pal7[9];
extern const uint8_t gm_s0uum3co6vapt[23];
extern const uint8_t gm_s156lri6d35ip[77];
extern const uint8_t gm_s197lbpp098pv[9];
extern const uint8_t gm_s1mud7cvvuuon[4];
extern const uint8_t gm_s1o010pu82atd[17];
extern const uint8_t gm_s263r2tflkl4v[25];
extern const uint8_t gm_s2j1m46v0uc4p[10];
extern const uint8_t gm_s3876s0nhcdfo[99];
extern const uint8_t gm_s398novfl4jrd[5];
extern const uint8_t gm_s3bli9pbcj81a[12];
extern const uint8_t gm_s3kdrrcff51rt[69];
extern const uint8_t gm_s3lovgpoph0mh[9];
extern const uint8_t gm_s3m5ql5voef28[6];
extern const uint8_t gm_s49hc37hqf8v6[13];
extern const uint8_t gm_s511vp5vjnnnk[68];
extern const uint8_t gm_s520nu4qcaerc[6];
extern const uint8_t gm_s52ntohgadejq[12];
extern const uint8_t gm_s658vrmfgnecg[28];
extern const uint8_t gm_s6dmfj45vc0q0[11];
extern const uint8_t gm_s6h791v5191sh[11];
extern const uint8_t gm_s6jld2vf184ip[28];
extern const uint8_t gm_s6qihcjfe8481[10];
extern const uint8_t gm_s6tdh0p5an5le[51];
extern const uint8_t gm_s719fakvceli5[11];
extern const uint8_t gm_s7aoh8j3iph16[51];
extern const uint8_t gm_s7j8d035g0p9i[38];
extern const uint8_t gm_s8g92mbmiiva2[48];
extern const uint8_t gm_s8oln6mi5b5qr[46];
extern const uint8_t gm_s8vr59fbqtsbn[10];
extern const uint8_t gm_s9cb55ipdnrli[15];
extern const uint8_t gm_s9iu5gsqog7uc[5];
extern const uint8_t gm_s9k2jkfctp1g5[72];
extern const uint8_t gm_sa45sq4bgugc4[50];
extern const uint8_t gm_sa9e77lq9q04p[16];
extern const uint8_t gm_saean4ms0g52k[8];
extern const uint8_t gm_saimr6ebj0d4t[12];
extern const uint8_t gm_sasg9nroe4gk1[4];
extern const uint8_t gm_sb7lq2a8rdpq3[10];
extern const uint8_t gm_sbtpqmkmtr4s9[38];
extern const uint8_t gm_sd0rfmo1vm5au[12];
extern const uint8_t gm_sd2iiq8cuaks3[5];
extern const uint8_t gm_sd5iqorsg0rc4[73];
extern const uint8_t gm_sda02md5lagkh[11];
extern const uint8_t gm_sdd9sds4mgn8p[6];
extern const uint8_t gm_seno3sej6pod2[34];
extern const uint8_t gm_sfht1gt5dn60n[11];
extern const uint8_t gm_sfvc4ovr5hl6h[23];
extern const uint8_t gm_sga7ge5dc8qdr[50];
extern const uint8_t gm_sgh4cf979ohjn[11];
extern const uint8_t gm_sgo9an2jqt4mr[13];
extern const uint8_t gm_sgq6hvrcda4sp[37];
extern const uint8_t gm_sh7j5igqqg1id[10];
extern const uint8_t gm_shcmihp6nmad0[10];
extern const uint8_t gm_si23lpqv3htdl[27];
extern const uint8_t gm_sideqrlbldrh7[26];
extern const uint8_t gm_siflgunfq3r7b[11];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_siqc5cjnsa99v[38];
extern const uint8_t gm_sisvmc7d4huip[14];
extern const uint8_t gm_sk08jhmtvnjcb[62];
extern const uint8_t gm_sk9qhfibomcn3[48];
extern const uint8_t gm_skgcaidqnnhjr[11];
extern const uint8_t gm_skj7cpsc7j6g9[5];
extern const uint8_t gm_skmr2rgcse4gr[14];
extern const uint8_t gm_skpepkrdit47b[11];
extern const uint8_t gm_sl6nsu82ds641[44];
extern const uint8_t gm_sl802incsej58[19];
extern const uint8_t gm_slbnluika7poc[11];
extern const uint8_t gm_sljdfefkkeqgn[90];
extern const uint8_t gm_slkhlou8kve8h[32];
extern const uint8_t gm_sm1kt2tr7m23b[4];
extern const uint8_t gm_sm2tcicavq8d5[8];
extern const uint8_t gm_sm7hp6cgh4jle[6];
extern const uint8_t gm_smhve5pq35drr[9];
extern const uint8_t gm_smohsnbvmf059[10];
extern const uint8_t gm_smpb7l3te3i8n[52];
extern const uint8_t gm_smpdttgra9a1b[85];
extern const uint8_t gm_sn449k8j7bj3v[51];
extern const uint8_t gm_sn5rcg6kpf9gq[36];
extern const uint8_t gm_sn7k3frnltojm[8];
extern const uint8_t gm_snikjq3vkoue5[14];
extern const uint8_t gm_so28toh6qcgon[11];
extern const uint8_t gm_so5l2ibq9ia3i[65];
extern const uint8_t gm_sopacnadlsnva[99];
extern const uint8_t gm_spiad2tkfoc9s[4];
extern const uint8_t gm_spica4gaklfma[27];
extern const uint8_t gm_sq58pm227uuk8[53];
extern const uint8_t gm_sq6h1gpkivf38[41];
extern const uint8_t gm_sq89uknu8mulu[8];
extern const uint8_t gm_sqkk84ckt4rm6[46];
extern const uint8_t gm_sqtojn396s09d[11];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr8de1o4do8v1[11];
extern const uint8_t gm_sr9uf1l734d81[12];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_src4o48ksu43djd[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcruugaa9g5kd5[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srk226j8lb4rq[9];
extern const uint8_t gm_srramd997nju1[39];
extern const uint8_t gm_srthtvs2627tn[29];
extern const uint8_t gm_sssursgo48qb3[8];
extern const uint8_t gm_st3rnlu97af0r[63];
extern const uint8_t gm_st45ica2g07t9[53];
extern const uint8_t gm_st4r3sao0kja5[6];
extern const uint8_t gm_st6ksn77egld4[13];
extern const uint8_t gm_stlra8b089nel[53];
extern const uint8_t gm_su2vudghakb3u[55];
extern const uint8_t gm_su58q188fvc2a[12];
extern const uint8_t gm_suia0naoru7mp[7];
extern const uint8_t gm_suqko6d4btmqa[10];
extern const uint8_t gm_surrhqnv1nojd[46];
extern const uint8_t gm_sus2pjl36h2nd[10];
extern const uint8_t gm_svugg9vs1s4ss[58];
extern const gm_tmpl gm_tpl0oli8trq10sp;
extern const gm_tmpl gm_tpl14b6qietv6bm;
extern const gm_tmpl gm_tpl1jgrbdjt2sm3;
extern const gm_tmpl gm_tpl3gvm2qp5ptd2;
extern const gm_tmpl gm_tpl3vfd4n54b4lf;
extern const gm_tmpl gm_tpl4gs3p00joms4;
extern const gm_tmpl gm_tpl9vu8tqcv1d9s;
extern const gm_tmpl gm_tplcef5l6cvp5lt;
extern const gm_tmpl gm_tplcne9d7171tqp;
extern const gm_tmpl gm_tplcpt7hf5iscqd;
extern const gm_tmpl gm_tplcvnbkkkji94u;
extern const gm_tmpl gm_tple75bobdc6q0g;
extern const gm_tmpl gm_tplemu1bmibr9ve;
extern const gm_tmpl gm_tplf6hbp7abojsd;
extern const gm_tmpl gm_tplfb2ai3ogr30d;
extern const gm_tmpl gm_tplfcgbc9s4hmn7;
extern const gm_tmpl gm_tplhn9hprqs819d;
extern const gm_tmpl gm_tpljcso3h5g4o29;
extern const gm_tmpl gm_tpll1i6ur15ms5i;
extern const gm_tmpl gm_tpll8q455cp9mhi;
extern const gm_tmpl gm_tplloue1uueuiig;
extern const gm_tmpl gm_tpln65gnioheijm;
extern const gm_tmpl gm_tplnj647l00ku7g;
extern const gm_tmpl gm_tpls3fe84n8lo7i;
extern const gm_tmpl gm_tpls7559askt562;
extern const gm_tmpl gm_tpltag76st48j6c;
extern const gm_tmpl gm_tplu65jn8nvmavg;
extern const gm_tmpl gm_tplvfsvhglok6jj;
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
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_adt_name_h7mjik7(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_adt_name_h7mjik7 F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 136));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 136) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 268, 59);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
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
    void * t7 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3rg0rcn2gh)));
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcv1nri2247d2r, 89, 75);
    void * t6 = (void *)(((uint8_t *)t3) + (uintptr_t)t5 * 80);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2q04ubc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2q04ubc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3876s0nhcdfo));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(98));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls3fe84n8lo7i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3mo2tb7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3mo2tb7 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7j8d035g0p9i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl14b6qietv6bm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_44833dr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_44833dr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sa45sq4bgugc4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(49));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls7559askt562), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4beh42v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4beh42v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl6nsu82ds641));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(43));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfb2ai3ogr30d), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_506scju(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_506scju F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sq58pm227uuk8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljcso3h5g4o29), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5lk0c41(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5lk0c41 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s658vrmfgnecg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplemu1bmibr9ve), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6hk79kh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6hk79kh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srthtvs2627tn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf6hbp7abojsd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79vtsvt(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_79vtsvt F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk08jhmtvnjcb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl3vfd4n54b4lf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7hpupod(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7hpupod F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3kdrrcff51rt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfcgbc9s4hmn7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aa62g71(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_aa62g71 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgq6hvrcda4sp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcef5l6cvp5lt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aoqs6rj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_aoqs6rj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_smpdttgra9a1b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(84));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1jgrbdjt2sm3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c6vg145(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c6vg145 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spica4gaklfma));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl4gs3p00joms4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ci5hb2n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ci5hb2n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9k2jkfctp1g5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhn9hprqs819d), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsemf9s(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dsemf9s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_siqc5cjnsa99v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplloue1uueuiig), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_etfk1pg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_etfk1pg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfvc4ovr5hl6h));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvfsvhglok6jj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fpoafkq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_fpoafkq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so5l2ibq9ia3i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(64));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpll1i6ur15ms5i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gv8amah(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gv8amah F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_st3rnlu97af0r));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(62));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcne9d7171tqp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_it2vapt(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_it2vapt F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sn5rcg6kpf9gq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpltag76st48j6c), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_li1975k(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_li1975k F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7aoh8j3iph16));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(50));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcpt7hf5iscqd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ltbcfgo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ltbcfgo F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd5iqorsg0rc4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(72));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpln65gnioheijm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rqvn133(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rqvn133 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sq6h1gpkivf38));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl0oli8trq10sp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_sphfl1m(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_sphfl1m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_surrhqnv1nojd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(45));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcvnbkkkji94u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u86is8s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_u86is8s F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_slkhlou8kve8h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(31));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplnj647l00ku7g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vddm9q0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vddm9q0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su2vudghakb3u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu65jn8nvmavg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vlf90rk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vlf90rk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sga7ge5dc8qdr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(49));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3gvm2qp5ptd2), t2);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 141, 12);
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srcc2qutubarto1, 548, 78);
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
inline __attribute__((aligned(4))) void gm_f_make_r4pbu77(void *gm_out, uint8_t a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_make_r4pbu77 F;
    uint8_t gm_l0; /* negative */
    GM_STACK_CHECK_SHALLOW(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t gm_l3;
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&F.l1), 40);
    }
    void * t2 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t2);
    uint8_t t3 = gm_l0;
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        uint8_t t5 = (t4 > ((uint64_t)0ULL));
        gm_l3 = t5;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    {
        uint8_t t6 = gm_l3;
        gm_trqfvmjtt4sij t7 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), t6);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t7);
        goto gm_fdone;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_one_expr_q6kn0hn F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_vp1djv1_2((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        void * t4 = gm_l0;
        gm_b0_1 t5 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t3, &(*(gm_th7vjdre624ls *)((uint8_t *)t4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_ptr_t1h2m2d F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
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
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint64_t t5 = gm_l1;
    gm_trqfvmjtt4sij t6;
    gm_f_mag_shl_5df643p((void *)&t6, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t2, &t6);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t6 = (uint8_t)!t5;
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_f_signed_add_ek0dpmo((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, t4, t6, t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys1_iubdpsh(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_tys1_iubdpsh F;
    gm_t88rcucg1b7uk gm_l0; /* a */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_nof7vfj((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_tys2_lee81cn F;
    gm_t88rcucg1b7uk gm_l0; /* a */
    gm_t88rcucg1b7uk gm_l1; /* b */
    GM_STACK_CHECK(&F, 120u);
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
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_tys3_rfsl91n F;
    gm_t88rcucg1b7uk gm_l0; /* a */
    gm_t88rcucg1b7uk gm_l1; /* b */
    gm_t88rcucg1b7uk gm_l2; /* c */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t2;
    gm_f_list_nof7vfj((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t2;
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l3);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = (void *)((uint8_t *)&F.l3);
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b0_1 t11 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_asm_entries_rl37bro(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_asm_entries_rl37bro F;
    void * gm_l0; /* list_e */
    uint8_t gm_l1; /* pairs */
    void * gm_l2; /* l */
    void * gm_l3; /* inner */
    gm_b16_8 gm_l5; /* elems */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 390u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l9;
    void * t16 = gm_l0;
    gm_l2 = t16;
    {
        {
            void * t17 = gm_l2;
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)9ULL));
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = GM_LD(void *, ((((uint8_t *)t17) + 8) + 8));
            gm_l3 = t20;
            void * t21 = gm_l3;
            gm_l2 = t21;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_trqfvmjtt4sij t22;
    gm_f_list_vp1djv1((void *)&t22, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t22;
    {
        {
            void * t23 = gm_l2;
            uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)10ULL));
            if (!t25) {
                goto gm_lb4;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((((uint8_t *)t23) + 8) + 8));
            gm_l5 = t26;
            gm_b16_8 t27 = gm_l5;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
            uint8_t t29 = gm_f_has_spread_bndtpd6(t28);
            uint8_t t30 = (uint8_t)!t29;
            if (!t30) {
                goto gm_lb4;
            }
            {
                {
                    uint8_t t31 = gm_l1;
                    if (!t31) {
                        goto gm_lb6;
                    }
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t33 = (t32 > ((uint64_t)0ULL));
                    if (!t33) {
                        goto gm_lb6;
                    }
                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    {
                        {
                            uint8_t t36 = GM_LD(uint8_t, ((((((uint8_t *)t34) + (uintptr_t)((uint64_t)0ULL) * 144) + 40) + 8) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
                            if (!t37) {
                                goto gm_lb8;
                            }
                            gm_l9 = ((uint8_t)1);
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_l9 = ((uint8_t)0);
                            goto gm_lb7;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 767, 40);
                    }
gm_lb7:;
                    uint8_t t38 = gm_l9;
                    if (!t38) {
                        goto gm_lb6;
                    }
                    void * t39 = (void *)((uint8_t *)&F.l4);
                    void * t40 = gm_l2;
                    gm_b0_1 t41 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t39, &(*(gm_tjvju1g01nmsh *)((uint8_t *)t40)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                gm_b16_8 t42 = gm_l5;
                gm_l6 = t42;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t43 = gm_l7;
                        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t45 = (t43 < t44);
                        if (!t45) {
                            goto gm_lb10;
                        }
                        {
                            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t48 = gm_l7;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t46) + (uintptr_t)t48 * 144), 144);
                                    }
                                    {
                                        void * t49 = (void *)((uint8_t *)&F.l4);
                                        gm_b0_1 t50 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t49, &(*(gm_tjvju1g01nmsh *)(((uint8_t *)&F.l8) + 40)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb13;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 770, 13);
                            }
gm_lb13:;
                        }
gm_lb12:;
                        uint64_t t51 = gm_l7;
                        uint64_t r52; bool o53 = __builtin_add_overflow(t51, ((uint64_t)1ULL), &r52);
                        uint64_t t54 = r52;
                        gm_l7 = t54;
                    }
                }
gm_lb10:;
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
        void * t55 = (void *)((uint8_t *)&F.l4);
        void * t56 = gm_l2;
        gm_b0_1 t57 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t55, &(*(gm_tjvju1g01nmsh *)((uint8_t *)t56)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
gm_lb3:;
    gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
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
__attribute__((aligned(4))) void * gm_f_asm_intrinsic_k1iq647(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_asm_intrinsic_k1iq647 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_tnpifv20irnph gm_l9; /* sys */
    uint8_t gm_l11; /* ok */
    void * gm_l12; /* template */
    gm_b16_8 gm_l13; /* s */
    uint32_t gm_l14; /* outputs */
    uint32_t gm_l15; /* inputs */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    uint64_t gm_l18; /* k */
    gm_b16_8 gm_l19; /* entries */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l23; /* parts */
    gm_b16_8 gm_l24; /* ps */
    gm_b16_8 gm_l25; /* cs */
    gm_b16_8 gm_l26; /* s */
    void * gm_l27; /* v */
    gm_t88rcucg1b7uk gm_l28; /* t */
    uint8_t gm_l29; /* is_const */
    gm_t88rcucg1b7uk gm_l30; /* pointee */
    uint8_t gm_l31; /* fine */
    gm_b16_8 gm_l32; /* what */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    gm_b16_8 gm_l36; /* s */
    GM_STACK_CHECK(&F, 2703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tl572d7579hns gm_l37;
    gm_tl572d7579hns gm_l38;
    uint8_t gm_l39;
    gm_t53at80pfdus3 gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    gm_tl572d7579hns gm_l43;
    {
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        void * t44 = (void *)(((uint8_t *)t43) + 8);
        gm_l3 = t44;
        gm_trqfvmjtt4sij t45;
        gm_f_list_vp1djv1((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t45;
        gm_b16_8 t46 = gm_l1;
        gm_l5 = t46;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t47 = gm_l6;
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t49 = (t47 < t48);
                if (!t49) {
                    goto gm_lb1;
                }
                {
                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t52 = gm_l6;
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t50) + (uintptr_t)t52 * 152), 152);
                            {
                                {
                                    uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                    uint8_t t54 = (uint8_t)(t53 == ((uint8_t)0ULL));
                                    if (!t54) {
                                        goto gm_lb7;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&F.l7) + 8), 96);
                                    }
                                    {
                                        void * t55 = (void *)((uint8_t *)&F.l4);
                                        gm_b0_1 t56 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t55, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l8)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 791, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t57 = gm_l6;
                uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                uint64_t t60 = r58;
                gm_l6 = t60;
            }
        }
gm_lb1:;
        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        uint8_t t62 = (!(t61 == ((uint64_t)4ULL)));
        if (t62) {
            void * t63 = gm_l0;
            gm_tl874t2atnlh3 t64 = gm_l2;
            gm_b16_8 t65;
            GM_ST(void *, (uint8_t *)&t65, (void *)(gm_sopacnadlsnva));
            GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(98));
            gm_b0_1 t66 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t63, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t67 = gm_l0;
            void * t68 = GM_LD(void *, ((uint8_t *)t67));
            gm_tl874t2atnlh3 t69 = gm_l2;
            void * t70 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t68, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t70;
            goto gm_fret;
        }
        uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t73 = (!(t71 == t72));
        if (t73) {
            void * t74 = gm_l0;
            gm_tl874t2atnlh3 t75 = gm_l2;
            gm_b16_8 t76;
            GM_ST(void *, (uint8_t *)&t76, (void *)(gm_srramd997nju1));
            GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(38));
            gm_b0_1 t77 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t78 = gm_l0;
        void * t79 = GM_LD(void *, ((uint8_t *)t78));
        gm_tnpifv20irnph t80 = gm_f_sys_set_pqe8mto((void *)NULL, cx, NULL, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t80;
        void * t81 = gm_l0;
        void * t82 = (void *)((uint8_t *)&gm_l9);
        gm_tl874t2atnlh3 t83 = gm_l2;
        gm_b0_1 t84 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t81, t82, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t85;
        gm_f_list_vp1djv1_2((void *)&t85, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t85;
        gm_l11 = ((uint8_t)1);
        void * t86 = GM_LD(void *, ((uint8_t *)&F.l4));
        uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t87)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t87, gm_srcruugaa9g5kd5, 803, 18);
        void * t88 = (void *)(((uint8_t *)t86) + (uintptr_t)((uint64_t)0ULL) * 96);
        gm_l12 = t88;
        void * t89 = gm_l0;
        void * t90 = gm_l12;
        gm_f_const_str_here_o6es0l2((void *)&gm_l37, (void *)NULL, cx, NULL, t89, t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)0ULL));
                if (!t92) {
                    goto gm_lb9;
                }
                gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l37) + 8));
                gm_l13 = t93;
                {
                    void * t94 = (void *)((uint8_t *)&F.l10);
                    void * t95 = gm_l3;
                    gm_t88rcucg1b7uk t96 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t95);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t97 = gm_l13;
                    void * t98 = gm_l12;
                    gm_tl874t2atnlh3 t99 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t98) + 80));
                    gm_tmun1frmr8p8u t100;
                    memset(&t100, 0, sizeof t100);
                    GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)4ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t100 + 8), t97);
                    void * t101 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t96, &t100, t99);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b0_1 t102 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t94, &(*(gm_th7vjdre624ls *)((uint8_t *)t101)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb8;
            }
gm_lb9:;
            {
                uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                uint8_t t104 = (uint8_t)(t103 == ((uint8_t)1ULL));
                if (!t104) {
                    goto gm_lb10;
                }
                void * t105 = gm_l0;
                void * t106 = gm_l12;
                gm_tl874t2atnlh3 t107 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t106) + 80));
                gm_b16_8 t108;
                GM_ST(void *, (uint8_t *)&t108, (void *)(gm_stlra8b089nel));
                GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(52));
                gm_b0_1 t109 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t105, t107, t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = ((uint8_t)0);
                goto gm_lb8;
            }
gm_lb10:;
            {
                uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                uint8_t t111 = (uint8_t)(t110 == ((uint8_t)2ULL));
                if (!t111) {
                    goto gm_lb11;
                }
                void * t112 = gm_l0;
                void * t113 = gm_l12;
                gm_tl874t2atnlh3 t114 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t113) + 80));
                gm_b16_8 t115;
                GM_ST(void *, (uint8_t *)&t115, (void *)(gm_sideqrlbldrh7));
                GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(25));
                void * t116 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t112, t114, t115);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t116;
                goto gm_fret;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 804, 5);
        }
gm_lb8:;
        gm_l14 = ((uint32_t)0ULL);
        gm_l15 = ((uint32_t)0ULL);
        gm_l17 = ((uint64_t)0ULL);
        gm_l16 = ((uint64_t)2ULL);
        {
            for (;;) {
                uint64_t t117 = gm_l17;
                uint64_t t118 = gm_l16;
                uint8_t t119 = (t117 < t118);
                if (!t119) {
                    goto gm_lb12;
                }
                {
                    {
                        {
                            uint64_t t120 = gm_l17;
                            gm_l18 = t120;
                            void * t121 = GM_LD(void *, ((uint8_t *)&F.l4));
                            uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint64_t t123 = gm_l18;
                            uint64_t r124; bool o125 = __builtin_add_overflow(t123, ((uint64_t)1ULL), &r124);
                            if (o125) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 815, 39);
                            uint64_t t126 = r124;
                            if ((uintptr_t)t126 >= (uintptr_t)(t122)) gm_trap_index((uintptr_t)t126, t122, gm_srcruugaa9g5kd5, 815, 33);
                            void * t127 = (void *)(((uint8_t *)t121) + (uintptr_t)t126 * 96);
                            gm_b16_8 t128 = gm_f_asm_entries_rl37bro((void *)NULL, cx, NULL, t127, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l19 = t128;
                            gm_b16_8 t129 = gm_l19;
                            gm_l20 = t129;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t130 = gm_l21;
                                    uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t132 = (t130 < t131);
                                    if (!t132) {
                                        goto gm_lb17;
                                    }
                                    {
                                        void * t133 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t135 = gm_l21;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l22), (((uint8_t *)t133) + (uintptr_t)t135 * 96), 96);
                                                }
                                                gm_b16_8 t136 = gm_f_empty_slice_8ckfo47();
                                                gm_l23 = t136;
                                                {
                                                    {
                                                        uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)&F.l22) + 8) + 0));
                                                        uint8_t t138 = (uint8_t)(t137 == ((uint8_t)10ULL));
                                                        if (!t138) {
                                                            goto gm_lb23;
                                                        }
                                                        gm_b16_8 t139 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l22) + 8) + 8));
                                                        gm_l24 = t139;
                                                        gm_b16_8 t140 = gm_l24;
                                                        gm_l23 = t140;
                                                        goto gm_lb22;
                                                    }
gm_lb23:;
                                                }
gm_lb22:;
                                                uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                uint8_t t142 = (!(t141 == ((uint64_t)2ULL)));
                                                if (t142) {
                                                    void * t143 = gm_l0;
                                                    gm_tl874t2atnlh3 t144 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l22) + 80));
                                                    gm_b16_8 t145;
                                                    GM_ST(void *, (uint8_t *)&t145, (void *)(gm_st45ica2g07t9));
                                                    GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(52));
                                                    gm_b0_1 t146 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t143, t144, t145);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l11 = ((uint8_t)0);
                                                    goto gm_lb19;
                                                }
                                                gm_b16_8 t147 = gm_f_empty_slice_ijtp9lo();
                                                gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&t147));
                                                gm_l25 = t148;
                                                {
                                                    void * t149 = gm_l0;
                                                    void * t150 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t151, gm_srcruugaa9g5kd5, 825, 38);
                                                    void * t152 = (void *)((((uint8_t *)t150) + (uintptr_t)((uint64_t)0ULL) * 144) + 40);
                                                    gm_f_const_str_here_o6es0l2((void *)&gm_l38, (void *)NULL, cx, NULL, t149, t152);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                                        uint8_t t154 = (uint8_t)(t153 == ((uint8_t)0ULL));
                                                        if (!t154) {
                                                            goto gm_lb25;
                                                        }
                                                        gm_b16_8 t155 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l38) + 8));
                                                        gm_l26 = t155;
                                                        gm_b16_8 t156 = gm_l26;
                                                        gm_l25 = t156;
                                                        goto gm_lb24;
                                                    }
gm_lb25:;
                                                    {
                                                        uint8_t t157 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                                        uint8_t t158 = (uint8_t)(t157 == ((uint8_t)1ULL));
                                                        if (!t158) {
                                                            goto gm_lb26;
                                                        }
                                                        void * t159 = gm_l0;
                                                        void * t160 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                        uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t161, gm_srcruugaa9g5kd5, 828, 30);
                                                        gm_tl874t2atnlh3 t162 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t160) + (uintptr_t)((uint64_t)0ULL) * 144) + 40) + 80));
                                                        gm_b16_8 t163;
                                                        GM_ST(void *, (uint8_t *)&t163, (void *)(gm_s6tdh0p5an5le));
                                                        GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(50));
                                                        gm_b0_1 t164 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t159, t162, t163);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l11 = ((uint8_t)0);
                                                        goto gm_lb19;
                                                    }
gm_lb26:;
                                                    {
                                                        uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                                        uint8_t t166 = (uint8_t)(t165 == ((uint8_t)2ULL));
                                                        if (!t166) {
                                                            goto gm_lb27;
                                                        }
                                                        void * t167 = gm_l0;
                                                        void * t168 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                        uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t169, gm_srcruugaa9g5kd5, 832, 55);
                                                        gm_tl874t2atnlh3 t170 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t168) + (uintptr_t)((uint64_t)0ULL) * 144) + 40) + 80));
                                                        gm_b16_8 t171;
                                                        GM_ST(void *, (uint8_t *)&t171, (void *)(gm_s6jld2vf184ip));
                                                        GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(27));
                                                        void * t172 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t167, t170, t171);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        F.ret = t172;
                                                        goto gm_fret;
                                                    }
gm_lb27:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 825, 13);
                                                }
gm_lb24:;
                                                void * t173 = gm_l0;
                                                void * t174 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t175, gm_srcruugaa9g5kd5, 834, 27);
                                                void * t176 = (void *)((((uint8_t *)t174) + (uintptr_t)((uint64_t)1ULL) * 144) + 40);
                                                gm_tkn42u7na3t81 t177;
                                                memset(&t177, 0, sizeof t177);
                                                void * t178 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t173, t176, t177);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l27 = t178;
                                                void * t179 = gm_l0;
                                                void * t180 = (void *)(((uint8_t *)t179) + 96);
                                                void * t181 = gm_l0;
                                                void * t182 = GM_LD(void *, ((uint8_t *)t181));
                                                void * t183 = gm_l27;
                                                gm_t88rcucg1b7uk t184 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t183));
                                                gm_t88rcucg1b7uk t185 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t180, t182, t184);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l28 = t185;
                                                uint64_t t186 = gm_l18;
                                                uint8_t t187 = ((t186 == ((uint64_t)0ULL)));
                                                if (t187) {
                                                    {
                                                        {
                                                            void * t188 = gm_l3;
                                                            gm_t88rcucg1b7uk t189 = gm_l28;
                                                            gm_f_kind_jcnt4hm((void *)&gm_l40, t188, GM_CONV(gm_csguankko4lmhd, t189));
                                                            uint8_t t190 = GM_LD(uint8_t, (((uint8_t *)&gm_l40) + 0));
                                                            uint8_t t191 = (uint8_t)(t190 == ((uint8_t)8ULL));
                                                            if (!t191) {
                                                                goto gm_lb29;
                                                            }
                                                            uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&gm_l40) + 8));
                                                            gm_l29 = t192;
                                                            gm_t88rcucg1b7uk t193 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l40) + 8) + 4));
                                                            gm_l30 = t193;
                                                            uint8_t t194 = gm_l29;
                                                            uint8_t t195 = (uint8_t)!t194;
                                                            if (t195) {
                                                                void * t196 = gm_l0;
                                                                gm_t88rcucg1b7uk t197 = gm_l30;
                                                                uint8_t t198 = gm_f_asm_scalar_40g80dk(t196, GM_CONV(gm_csguankko4lmhd, t197));
                                                                gm_l41 = t198;
                                                            } else {
                                                                gm_l41 = ((uint8_t)0);
                                                            }
                                                            uint8_t t199 = gm_l41;
                                                            gm_l39 = t199;
                                                            goto gm_lb28;
                                                        }
gm_lb29:;
                                                        gm_l39 = ((uint8_t)0);
                                                    }
gm_lb28:;
                                                    uint8_t t200 = gm_l39;
                                                    gm_l31 = t200;
                                                } else {
                                                    void * t201 = gm_l0;
                                                    gm_t88rcucg1b7uk t202 = gm_l28;
                                                    uint8_t t203 = gm_f_asm_scalar_40g80dk(t201, GM_CONV(gm_csguankko4lmhd, t202));
                                                    if (t203) {
                                                        gm_l42 = ((uint8_t)1);
                                                    } else {
                                                        void * t204 = gm_l3;
                                                        gm_t88rcucg1b7uk t205 = gm_l28;
                                                        uint8_t t206 = gm_f_is_error_8k27gd1(t204, GM_CONV(gm_csguankko4lmhd, t205));
                                                        gm_l42 = t206;
                                                    }
                                                    uint8_t t207 = gm_l42;
                                                    gm_l31 = t207;
                                                }
                                                {
                                                    {
                                                        uint8_t t208 = gm_l31;
                                                        uint8_t t209 = (uint8_t)!t208;
                                                        if (!t209) {
                                                            goto gm_lb31;
                                                        }
                                                        void * t210 = gm_l3;
                                                        gm_t88rcucg1b7uk t211 = gm_l28;
                                                        uint8_t t212 = gm_f_is_error_8k27gd1(t210, GM_CONV(gm_csguankko4lmhd, t211));
                                                        uint8_t t213 = (uint8_t)!t212;
                                                        if (!t213) {
                                                            goto gm_lb31;
                                                        }
                                                        uint64_t t214 = gm_l18;
                                                        uint8_t t215 = ((t214 == ((uint64_t)0ULL)));
                                                        if (t215) {
                                                            gm_b16_8 t216;
                                                            GM_ST(void *, (uint8_t *)&t216, (void *)(gm_seno3sej6pod2));
                                                            GM_ST(uintptr_t, (uint8_t *)&t216 + 8, (uintptr_t)(33));
                                                            gm_l32 = t216;
                                                        } else {
                                                            gm_b16_8 t217;
                                                            GM_ST(void *, (uint8_t *)&t217, (void *)(gm_s1o010pu82atd));
                                                            GM_ST(uintptr_t, (uint8_t *)&t217 + 8, (uintptr_t)(16));
                                                            gm_l32 = t217;
                                                        }
                                                        void * t218 = gm_l0;
                                                        void * t219 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                        uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t220)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t220, gm_srcruugaa9g5kd5, 844, 26);
                                                        gm_tl874t2atnlh3 t221 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t219) + (uintptr_t)((uint64_t)1ULL) * 144) + 40) + 80));
                                                        gm_b16_8 t222 = gm_l32;
                                                        void * t223 = gm_l0;
                                                        gm_t88rcucg1b7uk t224 = gm_l28;
                                                        gm_b16_8 t225 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t223, t224);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_t6j6smj7qoctu t226;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t226 + 0), t222);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t226 + 16), t225);
                                                        gm_b16_8 t227 = gm_f_format_44833dr((void *)NULL, cx, NULL, &t226);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t228 = GM_LD(gm_b16_8, ((uint8_t *)&t227));
                                                        gm_b0_1 t229 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t218, t221, t228);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l11 = ((uint8_t)0);
                                                        goto gm_lb30;
                                                    }
gm_lb31:;
                                                }
gm_lb30:;
                                                {
                                                    void * t230 = (void *)((uint8_t *)&F.l10);
                                                    void * t231 = gm_l3;
                                                    gm_t88rcucg1b7uk t232 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t231);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t233 = gm_l25;
                                                    void * t234 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                    uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t235, gm_srcruugaa9g5kd5, 847, 57);
                                                    gm_tl874t2atnlh3 t236 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t234) + (uintptr_t)((uint64_t)0ULL) * 144) + 40) + 80));
                                                    gm_tmun1frmr8p8u t237;
                                                    memset(&t237, 0, sizeof t237);
                                                    GM_ST(uint8_t, ((uint8_t *)&t237 + 0), ((uint8_t)4ULL));
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t237 + 8), t233);
                                                    void * t238 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t232, &t237, t236);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t239 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t230, &(*(gm_th7vjdre624ls *)((uint8_t *)t238)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    void * t240 = (void *)((uint8_t *)&F.l10);
                                                    void * t241 = gm_l27;
                                                    gm_b0_1 t242 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t240, &(*(gm_th7vjdre624ls *)((uint8_t *)t241)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint64_t t243 = gm_l18;
                                                uint8_t t244 = ((t243 == ((uint64_t)0ULL)));
                                                if (t244) {
                                                    uint32_t t245 = gm_l14;
                                                    uint32_t r246; bool o247 = __builtin_add_overflow(t245, ((uint32_t)1ULL), &r246);
                                                    if (o247) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 849, 25);
                                                    uint32_t t248 = r246;
                                                    gm_l14 = t248;
                                                } else {
                                                    uint32_t t249 = gm_l15;
                                                    uint32_t r250; bool o251 = __builtin_add_overflow(t249, ((uint32_t)1ULL), &r250);
                                                    if (o251) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 849, 47);
                                                    uint32_t t252 = r250;
                                                    gm_l15 = t252;
                                                }
                                                goto gm_lb20;
                                            }
gm_lb21:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 816, 9);
                                        }
gm_lb20:;
                                    }
gm_lb19:;
                                    uint64_t t253 = gm_l21;
                                    uint64_t r254; bool o255 = __builtin_add_overflow(t253, ((uint64_t)1ULL), &r254);
                                    uint64_t t256 = r254;
                                    gm_l21 = t256;
                                }
                            }
gm_lb17:;
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 814, 5);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t257 = gm_l17;
                uint64_t r258; bool o259 = __builtin_add_overflow(t257, ((uint64_t)1ULL), &r258);
                uint64_t t260 = r258;
                gm_l17 = t260;
            }
        }
gm_lb12:;
    }
    {
        void * t261 = GM_LD(void *, ((uint8_t *)&F.l4));
        uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
        if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t262, gm_srcruugaa9g5kd5, 852, 27);
        void * t263 = (void *)(((uint8_t *)t261) + (uintptr_t)((uint64_t)3ULL) * 96);
        gm_b16_8 t264 = gm_f_asm_entries_rl37bro((void *)NULL, cx, NULL, t263, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l33 = t264;
        gm_l34 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t265 = gm_l34;
                uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                uint8_t t267 = (t265 < t266);
                if (!t267) {
                    goto gm_lb32;
                }
                {
                    void * t268 = GM_LD(void *, ((uint8_t *)&gm_l33));
                    uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    uint64_t t270 = gm_l34;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l35), (((uint8_t *)t268) + (uintptr_t)t270 * 96), 96);
                            }
                            {
                                void * t271 = gm_l0;
                                void * t272 = (void *)((uint8_t *)&F.l35);
                                gm_f_const_str_here_o6es0l2((void *)&gm_l43, (void *)NULL, cx, NULL, t271, t272);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    uint8_t t273 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)0ULL));
                                    if (!t274) {
                                        goto gm_lb38;
                                    }
                                    gm_b16_8 t275 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l43) + 8));
                                    gm_l36 = t275;
                                    {
                                        void * t276 = (void *)((uint8_t *)&F.l10);
                                        void * t277 = gm_l3;
                                        gm_t88rcucg1b7uk t278 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t277);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t279 = gm_l36;
                                        gm_tl874t2atnlh3 t280 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l35) + 80));
                                        gm_tmun1frmr8p8u t281;
                                        memset(&t281, 0, sizeof t281);
                                        GM_ST(uint8_t, ((uint8_t *)&t281 + 0), ((uint8_t)4ULL));
                                        GM_ST(gm_b16_8, ((uint8_t *)&t281 + 8), t279);
                                        void * t282 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t278, &t281, t280);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t283 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t276, &(*(gm_th7vjdre624ls *)((uint8_t *)t282)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb37;
                                }
gm_lb38:;
                                {
                                    uint8_t t284 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t285 = (uint8_t)(t284 == ((uint8_t)1ULL));
                                    if (!t285) {
                                        goto gm_lb39;
                                    }
                                    void * t286 = gm_l0;
                                    gm_tl874t2atnlh3 t287 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l35) + 80));
                                    gm_b16_8 t288;
                                    GM_ST(void *, (uint8_t *)&t288, (void *)(gm_s8g92mbmiiva2));
                                    GM_ST(uintptr_t, (uint8_t *)&t288 + 8, (uintptr_t)(47));
                                    gm_b0_1 t289 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t286, t287, t288);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l11 = ((uint8_t)0);
                                    goto gm_lb37;
                                }
gm_lb39:;
                                {
                                    uint8_t t290 = GM_LD(uint8_t, (((uint8_t *)&gm_l43) + 0));
                                    uint8_t t291 = (uint8_t)(t290 == ((uint8_t)2ULL));
                                    if (!t291) {
                                        goto gm_lb40;
                                    }
                                    void * t292 = gm_l0;
                                    gm_tl874t2atnlh3 t293 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l35) + 80));
                                    gm_b16_8 t294;
                                    GM_ST(void *, (uint8_t *)&t294, (void *)(gm_s263r2tflkl4v));
                                    GM_ST(uintptr_t, (uint8_t *)&t294 + 8, (uintptr_t)(24));
                                    void * t295 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t292, t293, t294);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t295;
                                    goto gm_fret;
                                }
gm_lb40:;
                                gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 853, 9);
                            }
gm_lb37:;
                            goto gm_lb35;
                        }
gm_lb36:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 852, 5);
                    }
gm_lb35:;
                }
gm_lb34:;
                uint64_t t296 = gm_l34;
                uint64_t r297; bool o298 = __builtin_add_overflow(t296, ((uint64_t)1ULL), &r297);
                uint64_t t299 = r297;
                gm_l34 = t299;
            }
        }
gm_lb32:;
    }
    {
        uint8_t t300 = gm_l11;
        uint8_t t301 = (uint8_t)!t300;
        if (t301) {
            void * t302 = gm_l0;
            void * t303 = GM_LD(void *, ((uint8_t *)t302));
            gm_tl874t2atnlh3 t304 = gm_l2;
            void * t305 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t303, t304);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t305;
            goto gm_fret;
        }
        void * t306 = gm_l3;
        gm_t88rcucg1b7uk t307 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t306);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t308 = gm_l14;
        uint32_t t309 = gm_l15;
        gm_tcc1rq4n1avb2 t310;
        GM_ST(uint32_t, ((uint8_t *)&t310 + 0), t308);
        GM_ST(uint32_t, ((uint8_t *)&t310 + 4), t309);
        gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_t8588ma2cr9d7 t312;
        GM_ST(uint8_t, (uint8_t *)&t312 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t312 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t312 + 0), ((uint8_t)84ULL));
        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t312 + 4), t310);
        gm_t9q8lhljes74c t313;
        GM_ST(uint32_t, (uint8_t *)&t313 + 12, 0);
        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t313 + 0), t312);
        GM_ST(gm_b16_8, ((uint8_t *)&t313 + 16), t311);
        gm_tl874t2atnlh3 t314 = gm_l2;
        gm_tmun1frmr8p8u t315;
        GM_ST(uint8_t, (uint8_t *)&t315 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t315 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t315 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t315 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t315 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t315 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t315 + 0), ((uint8_t)32ULL));
        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t315 + 8), t313);
        void * t316 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t307, &t315, t314);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t316;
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
inline __attribute__((aligned(4))) uint8_t gm_f_asm_scalar_40g80dk(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_asm_scalar_40g80dk F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* tys */
    uint16_t gm_l4; /* bits */
    uint16_t gm_l5; /* bits */
    gm_t88rcucg1b7uk gm_l6; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l7;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_l2 = t19;
    void * t20 = gm_l2;
    gm_t88rcucg1b7uk t21 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&F.l3, t20, GM_CONV(gm_csguankko4lmhd, t21));
    {
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
            if (!t23) {
                goto gm_lb2;
            }
            uint16_t t24 = GM_LD(uint16_t, ((((uint8_t *)&F.l3) + 8) + 2));
            gm_l4 = t24;
            uint16_t t25 = gm_l4;
            gm_thi29bned6br9 t26;
            GM_ST(uint16_t, ((uint8_t *)&t26 + 0), ((uint16_t)8ULL));
            GM_ST(uint16_t, ((uint8_t *)&t26 + 2), ((uint16_t)16ULL));
            GM_ST(uint16_t, ((uint8_t *)&t26 + 4), ((uint16_t)32ULL));
            GM_ST(uint16_t, ((uint8_t *)&t26 + 6), ((uint16_t)64ULL));
            uint8_t t27 = 0;
            if (gm_eq9oqmmiu8qc(((uint8_t *)&t26) + 0, ((uint8_t *)&t25))) t27 = 1;
            if (gm_eq9oqmmiu8qc(((uint8_t *)&t26) + 2, ((uint8_t *)&t25))) t27 = 1;
            if (gm_eq9oqmmiu8qc(((uint8_t *)&t26) + 4, ((uint8_t *)&t25))) t27 = 1;
            if (gm_eq9oqmmiu8qc(((uint8_t *)&t26) + 6, ((uint8_t *)&t25))) t27 = 1;
            uint8_t t28 = (uint8_t)(t27);
            F.ret = t28;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)3ULL));
            if (!t30) {
                goto gm_lb4;
            }
            uint16_t t31 = GM_LD(uint16_t, (((uint8_t *)&F.l3) + 8));
            gm_l5 = t31;
            uint16_t t32 = gm_l5;
            uint8_t t33 = (!(t32 == ((uint16_t)16ULL)));
            F.ret = t33;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)1ULL));
            if (!t35) {
                goto gm_lb6;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb6:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)2ULL));
            if (!t37) {
                goto gm_lb7;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb7:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)4ULL));
            if (!t39) {
                goto gm_lb8;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb8:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)7ULL));
            if (!t41) {
                goto gm_lb9;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb9:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)8ULL));
            if (!t43) {
                goto gm_lb10;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb10:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)9ULL));
            if (!t45) {
                goto gm_lb11;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb11:;
        {
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)16ULL));
            if (!t47) {
                goto gm_lb12;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb5;
        }
gm_lb12:;
        {
            gm_l7 = ((uint8_t)0);
            goto gm_lb5;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 872, 8);
    }
gm_lb5:;
    uint8_t t48 = gm_l7;
    if (t48) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    {
        {
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)13ULL));
            if (!t50) {
                goto gm_lb15;
            }
            gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l3) + 8));
            gm_l6 = t51;
            void * t52 = gm_l0;
            void * t53 = GM_LD(void *, ((uint8_t *)t52));
            gm_t88rcucg1b7uk t54 = gm_l6;
            uint8_t t55 = gm_f_is_nullable_pointer_nkie06s(t53, GM_CONV(gm_csguankko4lmhd, t54));
            F.ret = t55;
            goto gm_fret;
        }
gm_lb15:;
    }
gm_lb14:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_atomic_intrinsic_3043q6b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_atomic_intrinsic_3043q6b F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t8588ma2cr9d7 gm_l5; /* op */
    uint64_t gm_l6; /* n_values */
    uint64_t gm_l7; /* n_orders */
    uint8_t gm_l8; /* writes */
    uint8_t gm_l9; /* has_ptr */
    uint64_t gm_l10; /* expected */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    gm_t88rcucg1b7uk gm_l16; /* order_ty */
    gm_t88rcucg1b7uk gm_l18; /* elem */
    uint8_t gm_l19; /* volatile */
    void * gm_l20; /* p */
    gm_t88rcucg1b7uk gm_l21; /* pt */
    uint8_t gm_l22; /* is_const */
    gm_t88rcucg1b7uk gm_l23; /* pointee */
    uint8_t gm_l25; /* int */
    uint8_t gm_l26; /* ptr */
    gm_t88rcucg1b7uk gm_l27; /* inner */
    uint8_t gm_l28; /* ok */
    gm_tnpifv20irnph gm_l29; /* sys */
    uint64_t gm_l30; /* first_value */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint64_t gm_l33; /* k */
    void * gm_l34; /* v */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* k */
    void * gm_l38; /* e */
    void * gm_l39; /* v */
    gm_ttggq7ng4kp3p gm_l40; /* ve */
    gm_tep2drsl9408b gm_l41; /* uv */
    gm_b16_8 gm_l42; /* order */
    uint8_t gm_l43; /* bad */
    gm_b16_8 gm_l44; /* what */
    gm_t88rcucg1b7uk gm_l45; /* ty */
    GM_STACK_CHECK(&F, 3816u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l46;
    uint8_t gm_l47;
    uint8_t gm_l48;
    gm_t53at80pfdus3 gm_l49;
    uint8_t gm_l50;
    uint8_t gm_l51;
    uint8_t gm_l52;
    uint8_t gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    uint8_t gm_l59;
    uint8_t gm_l60;
    uint8_t gm_l61;
    uint8_t gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    gm_tkn42u7na3t81 gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    gm_tdlpv0q69lov1 gm_l69;
    uint8_t gm_l70;
    {
        void * t89 = gm_l0;
        void * t90 = GM_LD(void *, ((uint8_t *)t89));
        void * t91 = (void *)(((uint8_t *)t90) + 8);
        gm_l4 = t91;
        gm_t8588ma2cr9d7 t92;
        GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t92 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)73ULL));
        gm_l5 = t92;
        gm_l6 = ((uint64_t)0ULL);
        gm_l7 = ((uint64_t)1ULL);
        gm_l8 = ((uint8_t)1);
        {
            {
                gm_b16_8 t93 = gm_l1;
                gm_b16_8 t94;
                GM_ST(void *, (uint8_t *)&t94, (void *)(gm_sr9uf1l734d81));
                GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(11));
                uint8_t t95 = (gm_eq0iqiubfm7e(((uint8_t *)&t93), ((uint8_t *)&t94)));
                if (!t95) {
                    goto gm_lb2;
                }
                gm_t8588ma2cr9d7 t96;
                GM_ST(uint8_t, (uint8_t *)&t96 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t96 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t96 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)68ULL));
                gm_l5 = t96;
                gm_l8 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_b16_8 t97 = gm_l1;
                gm_b16_8 t98;
                GM_ST(void *, (uint8_t *)&t98, (void *)(gm_s49hc37hqf8v6));
                GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(12));
                uint8_t t99 = (gm_eq0iqiubfm7e(((uint8_t *)&t97), ((uint8_t *)&t98)));
                if (!t99) {
                    goto gm_lb3;
                }
                gm_t8588ma2cr9d7 t100;
                GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t100 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t100 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t100 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)69ULL));
                gm_l5 = t100;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb3:;
            {
                gm_b16_8 t101 = gm_l1;
                gm_b16_8 t102;
                GM_ST(void *, (uint8_t *)&t102, (void *)(gm_su58q188fvc2a));
                GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(11));
                uint8_t t103 = (gm_eq0iqiubfm7e(((uint8_t *)&t101), ((uint8_t *)&t102)));
                if (!t103) {
                    goto gm_lb4;
                }
                gm_t8588ma2cr9d7 t104;
                GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t104 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)70ULL));
                gm_l5 = t104;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb4:;
            {
                gm_b16_8 t105 = gm_l1;
                gm_b16_8 t106;
                GM_ST(void *, (uint8_t *)&t106, (void *)(gm_sgh4cf979ohjn));
                GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(10));
                uint8_t t107 = (gm_eq0iqiubfm7e(((uint8_t *)&t105), ((uint8_t *)&t106)));
                if (!t107) {
                    goto gm_lb5;
                }
                gm_t8588ma2cr9d7 t108;
                GM_ST(uint8_t, (uint8_t *)&t108 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t108 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t108 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)71ULL));
                gm_l5 = t108;
                gm_l6 = ((uint64_t)2ULL);
                gm_l7 = ((uint64_t)2ULL);
                goto gm_lb1;
            }
gm_lb5:;
            {
                gm_b16_8 t109 = gm_l1;
                gm_b16_8 t110;
                GM_ST(void *, (uint8_t *)&t110, (void *)(gm_s719fakvceli5));
                GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(10));
                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                if (!t111) {
                    goto gm_lb6;
                }
                gm_t9qkh0rsooc8d t112;
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
                gm_t8588ma2cr9d7 t113;
                GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t113 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t113 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t113 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)72ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t113 + 4), t112);
                gm_l5 = t113;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb6:;
            {
                gm_b16_8 t114 = gm_l1;
                gm_b16_8 t115;
                GM_ST(void *, (uint8_t *)&t115, (void *)(gm_so28toh6qcgon));
                GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(10));
                uint8_t t116 = (gm_eq0iqiubfm7e(((uint8_t *)&t114), ((uint8_t *)&t115)));
                if (!t116) {
                    goto gm_lb7;
                }
                gm_t9qkh0rsooc8d t117;
                GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
                gm_t8588ma2cr9d7 t118;
                GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t118 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t118 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t118 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)72ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t118 + 4), t117);
                gm_l5 = t118;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb7:;
            {
                gm_b16_8 t119 = gm_l1;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_skpepkrdit47b));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(10));
                uint8_t t121 = (gm_eq0iqiubfm7e(((uint8_t *)&t119), ((uint8_t *)&t120)));
                if (!t121) {
                    goto gm_lb8;
                }
                gm_t9qkh0rsooc8d t122;
                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)2ULL));
                gm_t8588ma2cr9d7 t123;
                GM_ST(uint8_t, (uint8_t *)&t123 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t123 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t123 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t123 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t123 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)72ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t123 + 4), t122);
                gm_l5 = t123;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb8:;
            {
                gm_b16_8 t124 = gm_l1;
                gm_b16_8 t125;
                GM_ST(void *, (uint8_t *)&t125, (void *)(gm_sb7lq2a8rdpq3));
                GM_ST(uintptr_t, (uint8_t *)&t125 + 8, (uintptr_t)(9));
                uint8_t t126 = (gm_eq0iqiubfm7e(((uint8_t *)&t124), ((uint8_t *)&t125)));
                if (!t126) {
                    goto gm_lb9;
                }
                gm_t9qkh0rsooc8d t127;
                GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)3ULL));
                gm_t8588ma2cr9d7 t128;
                GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t128 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t128 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t128 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)72ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t128 + 4), t127);
                gm_l5 = t128;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb9:;
            {
                gm_b16_8 t129 = gm_l1;
                gm_b16_8 t130;
                GM_ST(void *, (uint8_t *)&t130, (void *)(gm_sr8de1o4do8v1));
                GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(10));
                uint8_t t131 = (gm_eq0iqiubfm7e(((uint8_t *)&t129), ((uint8_t *)&t130)));
                if (!t131) {
                    goto gm_lb10;
                }
                gm_t9qkh0rsooc8d t132;
                GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)4ULL));
                gm_t8588ma2cr9d7 t133;
                GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t133 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t133 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t133 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t133 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)72ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t133 + 4), t132);
                gm_l5 = t133;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb10:;
            {
                gm_b16_8 t134 = gm_l1;
                gm_b16_8 t135;
                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_sda02md5lagkh));
                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(10));
                uint8_t t136 = (gm_eq0iqiubfm7e(((uint8_t *)&t134), ((uint8_t *)&t135)));
                if (!t136) {
                    goto gm_lb11;
                }
                gm_t9qkh0rsooc8d t137;
                GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)5ULL));
                gm_t8588ma2cr9d7 t138;
                GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t138 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t138 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t138 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)72ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t138 + 4), t137);
                gm_l5 = t138;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb11:;
            {
                gm_b16_8 t139 = gm_l1;
                gm_b16_8 t140;
                GM_ST(void *, (uint8_t *)&t140, (void *)(gm_s6dmfj45vc0q0));
                GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(10));
                uint8_t t141 = (gm_eq0iqiubfm7e(((uint8_t *)&t139), ((uint8_t *)&t140)));
                if (!t141) {
                    goto gm_lb12;
                }
                gm_t9qkh0rsooc8d t142;
                GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)6ULL));
                gm_t8588ma2cr9d7 t143;
                GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                GM_ST(uint8_t, (uint8_t *)&t143 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t143 + 6, 0);
                GM_ST(uint32_t, (uint8_t *)&t143 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)72ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t143 + 4), t142);
                gm_l5 = t143;
                gm_l6 = ((uint64_t)1ULL);
                goto gm_lb1;
            }
gm_lb12:;
            {
                gm_b16_8 t144 = gm_l1;
                gm_b16_8 t145;
                GM_ST(void *, (uint8_t *)&t145, (void *)(gm_sdd9sds4mgn8p));
                GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(5));
                uint8_t t146 = (gm_eq0iqiubfm7e(((uint8_t *)&t144), ((uint8_t *)&t145)));
                if (!t146) {
                    goto gm_lb13;
                }
                gm_l8 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb13:;
            {
                gm_b16_8 t147 = gm_l1;
                gm_b16_8 t148;
                GM_ST(void *, (uint8_t *)&t148, (void *)(gm_skmr2rgcse4gr));
                GM_ST(uintptr_t, (uint8_t *)&t148 + 8, (uintptr_t)(13));
                uint8_t t149 = (gm_eq0iqiubfm7e(((uint8_t *)&t147), ((uint8_t *)&t148)));
                if (!t149) {
                    goto gm_lb14;
                }
                gm_t8588ma2cr9d7 t150;
                GM_ST(uint8_t, (uint8_t *)&t150 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t150 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t150 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t150 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)74ULL));
                gm_l5 = t150;
                gm_l7 = ((uint64_t)0ULL);
                gm_l8 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb14:;
            {
                gm_t8588ma2cr9d7 t151;
                GM_ST(uint8_t, (uint8_t *)&t151 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t151 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t151 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t151 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t151 + 0), ((uint8_t)75ULL));
                gm_l5 = t151;
                gm_l6 = ((uint64_t)1ULL);
                gm_l7 = ((uint64_t)0ULL);
                goto gm_lb1;
            }
gm_lb15:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 225, 5);
        }
gm_lb1:;
    }
    {
        gm_t8588ma2cr9d7 t152 = gm_l5;
        uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&t152) + 0));
        uint8_t t154 = (uint8_t)(!(t153 == ((uint8_t)73ULL)));
        gm_t8588ma2cr9d7 t155;
        GM_ST(uint8_t, (uint8_t *)&t155 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t155 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t155 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t155 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)73ULL));
        gm_l9 = t154;
        uint8_t t156 = gm_l9;
        if (t156) {
            gm_l46 = ((uint64_t)1ULL);
        } else {
            gm_l46 = ((uint64_t)0ULL);
        }
        uint64_t t157 = gm_l46;
        uint64_t t158 = gm_l6;
        uint64_t r159; bool o160 = __builtin_add_overflow(t157, t158, &r159);
        if (o160) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 284, 23);
        uint64_t t161 = r159;
        uint64_t t162 = gm_l7;
        uint64_t r163; bool o164 = __builtin_add_overflow(t161, t162, &r163);
        if (o164) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 284, 23);
        uint64_t t165 = r163;
        gm_l10 = t165;
        gm_trqfvmjtt4sij t166;
        gm_f_list_vp1djv1((void *)&t166, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t166;
        gm_l13 = ((uint64_t)0ULL);
        uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l12 = t167;
        {
            for (;;) {
                uint64_t t168 = gm_l13;
                uint64_t t169 = gm_l12;
                uint8_t t170 = (t168 < t169);
                if (!t170) {
                    goto gm_lb16;
                }
                {
                    {
                        {
                            uint64_t t171 = gm_l13;
                            gm_l14 = t171;
                            {
                                {
                                    {
                                        void * t172 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                        uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                        uint64_t t174 = gm_l14;
                                        uint8_t t175 = GM_LD(uint8_t, ((((uint8_t *)t172) + (uintptr_t)t174 * 152) + 0));
                                        uint8_t t176 = (uint8_t)(t175 == ((uint8_t)0ULL));
                                        if (!t176) {
                                            goto gm_lb22;
                                        }
                                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)t172) + (uintptr_t)t174 * 152) + 8), 96);
                                    }
                                    {
                                        void * t177 = (void *)((uint8_t *)&F.l11);
                                        gm_b0_1 t178 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t177, &(*(gm_tjvju1g01nmsh *)((uint8_t *)&F.l15)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb21;
                                }
gm_lb22:;
                            }
gm_lb21:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 286, 5);
                    }
gm_lb19:;
                }
gm_lb18:;
                uint64_t t179 = gm_l13;
                uint64_t r180; bool o181 = __builtin_add_overflow(t179, ((uint64_t)1ULL), &r180);
                uint64_t t182 = r180;
                gm_l13 = t182;
            }
        }
gm_lb16:;
        uint64_t t183 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint64_t t184 = gm_l10;
        uint8_t t185 = (!(t183 == t184));
        if (t185) {
            gm_l47 = ((uint8_t)1);
        } else {
            uint64_t t186 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
            uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t188 = (!(t186 == t187));
            gm_l47 = t188;
        }
        uint8_t t189 = gm_l47;
        if (t189) {
            void * t190 = gm_l0;
            gm_tl874t2atnlh3 t191 = gm_l3;
            gm_b16_8 t192 = gm_l1;
            uint64_t t193 = gm_l10;
            gm_t3877pk7lv748 t194;
            GM_ST(gm_b16_8, ((uint8_t *)&t194 + 0), t192);
            GM_ST(uint64_t, ((uint8_t *)&t194 + 16), t193);
            gm_b16_8 t195 = gm_f_format_it2vapt((void *)NULL, cx, NULL, &t194);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&t195));
            gm_b0_1 t197 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t190, t191, t196);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t198 = gm_l0;
            void * t199 = GM_LD(void *, ((uint8_t *)t198));
            gm_tl874t2atnlh3 t200 = gm_l3;
            void * t201 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t199, t200);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t201;
            goto gm_fret;
        }
    }
    {
        void * t202 = gm_l0;
        gm_t88rcucg1b7uk t203 = gm_f_memory_order_ty_gfen1h0((void *)NULL, cx, NULL, t202);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t203;
        gm_trqfvmjtt4sij t204;
        gm_f_list_vp1djv1_2((void *)&t204, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t204;
        void * t205 = gm_l4;
        gm_t88rcucg1b7uk t206 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t205);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t206;
        gm_t8588ma2cr9d7 t207 = gm_l5;
        uint8_t t208 = GM_LD(uint8_t, (((uint8_t *)&t207) + 0));
        uint8_t t209 = (uint8_t)((t208 == ((uint8_t)74ULL)));
        gm_t8588ma2cr9d7 t210;
        GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t210 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)74ULL));
        if (t209) {
            gm_l48 = ((uint8_t)1);
        } else {
            gm_t8588ma2cr9d7 t211 = gm_l5;
            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&t211) + 0));
            uint8_t t213 = (uint8_t)((t212 == ((uint8_t)75ULL)));
            gm_t8588ma2cr9d7 t214;
            GM_ST(uint8_t, (uint8_t *)&t214 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t214 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t214 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t214 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)75ULL));
            gm_l48 = t213;
        }
        uint8_t t215 = gm_l48;
        gm_l19 = t215;
        uint8_t t216 = gm_l9;
        if (t216) {
            {
                void * t217 = gm_l0;
                void * t218 = GM_LD(void *, ((uint8_t *)&F.l11));
                uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t219)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t219, gm_srcruugaa9g5kd5, 298, 23);
                void * t220 = (void *)(((uint8_t *)t218) + (uintptr_t)((uint64_t)0ULL) * 96);
                gm_tkn42u7na3t81 t221;
                memset(&t221, 0, sizeof t221);
                void * t222 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t217, t220, t221);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l20 = t222;
                void * t223 = gm_l0;
                void * t224 = gm_l20;
                gm_t88rcucg1b7uk t225 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t224));
                void * t226 = gm_l20;
                gm_tl874t2atnlh3 t227 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t226) + 72));
                gm_t88rcucg1b7uk t228 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t223, t225, t227);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l21 = t228;
                void * t229 = gm_l4;
                gm_t88rcucg1b7uk t230 = gm_l21;
                gm_f_kind_jcnt4hm((void *)&gm_l49, t229, GM_CONV(gm_csguankko4lmhd, t230));
                {
                    {
                        uint8_t t231 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 0));
                        uint8_t t232 = (uint8_t)(t231 == ((uint8_t)8ULL));
                        if (!t232) {
                            goto gm_lb24;
                        }
                        uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 8));
                        gm_l22 = t233;
                        gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l49) + 8) + 4));
                        gm_l23 = t234;
                        {
                            {
                                uint8_t t235 = gm_l8;
                                if (!t235) {
                                    goto gm_lb26;
                                }
                                uint8_t t236 = gm_l22;
                                if (!t236) {
                                    goto gm_lb26;
                                }
                                void * t237 = gm_l0;
                                void * t238 = GM_LD(void *, ((uint8_t *)&F.l11));
                                uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t239, gm_srcruugaa9g5kd5, 305, 30);
                                gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t238) + (uintptr_t)((uint64_t)0ULL) * 96) + 80));
                                gm_b16_8 t241 = gm_l1;
                                void * t242 = gm_l0;
                                gm_t88rcucg1b7uk t243 = gm_l21;
                                gm_b16_8 t244 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t242, t243);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t245;
                                GM_ST(gm_b16_8, ((uint8_t *)&t245 + 0), t241);
                                GM_ST(gm_b16_8, ((uint8_t *)&t245 + 16), t244);
                                gm_b16_8 t246 = gm_f_format_gv8amah((void *)NULL, cx, NULL, &t245);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&t246));
                                gm_b0_1 t248 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t237, t240, t247);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb25;
                            }
gm_lb26:;
                        }
gm_lb25:;
                        gm_t88rcucg1b7uk t249 = gm_l23;
                        gm_l18 = t249;
                        goto gm_lb23;
                    }
gm_lb24:;
                    {
                        uint8_t t250 = GM_LD(uint8_t, (((uint8_t *)&gm_l49) + 0));
                        uint8_t t251 = (uint8_t)(t250 == ((uint8_t)26ULL));
                        if (!t251) {
                            goto gm_lb27;
                        }
                        void * t252 = gm_l0;
                        void * t253 = GM_LD(void *, ((uint8_t *)t252));
                        gm_tl874t2atnlh3 t254 = gm_l3;
                        void * t255 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t253, t254);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t255;
                        goto gm_fret;
                    }
gm_lb27:;
                    {
                        void * t256 = gm_l0;
                        void * t257 = GM_LD(void *, ((uint8_t *)&F.l11));
                        uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t258)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t258, gm_srcruugaa9g5kd5, 311, 26);
                        gm_tl874t2atnlh3 t259 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t257) + (uintptr_t)((uint64_t)0ULL) * 96) + 80));
                        gm_b16_8 t260 = gm_l1;
                        void * t261 = gm_l0;
                        gm_t88rcucg1b7uk t262 = gm_l21;
                        gm_b16_8 t263 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t261, t262);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6j6smj7qoctu t264;
                        GM_ST(gm_b16_8, ((uint8_t *)&t264 + 0), t260);
                        GM_ST(gm_b16_8, ((uint8_t *)&t264 + 16), t263);
                        gm_b16_8 t265 = gm_f_format_aa62g71((void *)NULL, cx, NULL, &t264);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                        gm_b0_1 t267 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t256, t259, t266);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t268 = gm_l0;
                        void * t269 = GM_LD(void *, ((uint8_t *)t268));
                        gm_tl874t2atnlh3 t270 = gm_l3;
                        void * t271 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t269, t270);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t271;
                        goto gm_fret;
                    }
gm_lb28:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 302, 9);
                }
gm_lb23:;
            }
            {
                void * t272 = gm_l4;
                gm_t88rcucg1b7uk t273 = gm_l18;
                gm_f_kind_jcnt4hm((void *)&F.l24, t272, GM_CONV(gm_csguankko4lmhd, t273));
                {
                    {
                        uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                        uint8_t t275 = (uint8_t)(t274 == ((uint8_t)0ULL));
                        if (!t275) {
                            goto gm_lb30;
                        }
                        uint16_t t276 = GM_LD(uint16_t, ((((uint8_t *)&F.l24) + 8) + 2));
                        uint8_t t277 = ((t276 == ((uint16_t)8ULL)));
                        if (!t277) {
                            goto gm_lb30;
                        }
                        gm_l55 = ((uint8_t)1);
                        goto gm_lb29;
                    }
gm_lb30:;
                    {
                        gm_l55 = ((uint8_t)0);
                        goto gm_lb29;
                    }
gm_lb31:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 316, 17);
                }
gm_lb29:;
                uint8_t t278 = gm_l55;
                if (t278) {
                    gm_l54 = ((uint8_t)1);
                } else {
                    {
                        {
                            uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                            uint8_t t280 = (uint8_t)(t279 == ((uint8_t)0ULL));
                            if (!t280) {
                                goto gm_lb33;
                            }
                            uint16_t t281 = GM_LD(uint16_t, ((((uint8_t *)&F.l24) + 8) + 2));
                            uint8_t t282 = ((t281 == ((uint16_t)16ULL)));
                            if (!t282) {
                                goto gm_lb33;
                            }
                            gm_l56 = ((uint8_t)1);
                            goto gm_lb32;
                        }
gm_lb33:;
                        {
                            gm_l56 = ((uint8_t)0);
                            goto gm_lb32;
                        }
gm_lb34:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 316, 37);
                    }
gm_lb32:;
                    uint8_t t283 = gm_l56;
                    gm_l54 = t283;
                }
                uint8_t t284 = gm_l54;
                if (t284) {
                    gm_l53 = ((uint8_t)1);
                } else {
                    {
                        {
                            uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                            uint8_t t286 = (uint8_t)(t285 == ((uint8_t)0ULL));
                            if (!t286) {
                                goto gm_lb36;
                            }
                            uint16_t t287 = GM_LD(uint16_t, ((((uint8_t *)&F.l24) + 8) + 2));
                            uint8_t t288 = ((t287 == ((uint16_t)32ULL)));
                            if (!t288) {
                                goto gm_lb36;
                            }
                            gm_l57 = ((uint8_t)1);
                            goto gm_lb35;
                        }
gm_lb36:;
                        {
                            gm_l57 = ((uint8_t)0);
                            goto gm_lb35;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 316, 58);
                    }
gm_lb35:;
                    uint8_t t289 = gm_l57;
                    gm_l53 = t289;
                }
                uint8_t t290 = gm_l53;
                if (t290) {
                    gm_l52 = ((uint8_t)1);
                } else {
                    {
                        {
                            uint8_t t291 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                            uint8_t t292 = (uint8_t)(t291 == ((uint8_t)0ULL));
                            if (!t292) {
                                goto gm_lb39;
                            }
                            uint16_t t293 = GM_LD(uint16_t, ((((uint8_t *)&F.l24) + 8) + 2));
                            uint8_t t294 = ((t293 == ((uint16_t)64ULL)));
                            if (!t294) {
                                goto gm_lb39;
                            }
                            gm_l58 = ((uint8_t)1);
                            goto gm_lb38;
                        }
gm_lb39:;
                        {
                            gm_l58 = ((uint8_t)0);
                            goto gm_lb38;
                        }
gm_lb40:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 316, 79);
                    }
gm_lb38:;
                    uint8_t t295 = gm_l58;
                    gm_l52 = t295;
                }
            }
            {
                uint8_t t296 = gm_l52;
                if (t296) {
                    gm_l51 = ((uint8_t)1);
                } else {
                    uint8_t t297 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                    uint8_t t298 = (uint8_t)((t297 == ((uint8_t)1ULL)));
                    gm_t53at80pfdus3 t299 = GM_LD(gm_t53at80pfdus3, ((uint8_t *)&F.l24));
                    gm_t53at80pfdus3 t300;
                    memset(&t300, 0, sizeof t300);
                    GM_ST(uint8_t, ((uint8_t *)&t300 + 0), ((uint8_t)1ULL));
                    gm_l51 = t298;
                }
                uint8_t t301 = gm_l51;
                if (t301) {
                    gm_l50 = ((uint8_t)1);
                } else {
                    uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                    uint8_t t303 = (uint8_t)((t302 == ((uint8_t)2ULL)));
                    gm_t53at80pfdus3 t304 = GM_LD(gm_t53at80pfdus3, ((uint8_t *)&F.l24));
                    gm_t53at80pfdus3 t305;
                    memset(&t305, 0, sizeof t305);
                    GM_ST(uint8_t, ((uint8_t *)&t305 + 0), ((uint8_t)2ULL));
                    gm_l50 = t303;
                }
                uint8_t t306 = gm_l50;
                gm_l25 = t306;
                {
                    {
                        uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                        uint8_t t308 = (uint8_t)(t307 == ((uint8_t)8ULL));
                        if (!t308) {
                            goto gm_lb42;
                        }
                        gm_l26 = ((uint8_t)1);
                        goto gm_lb41;
                    }
gm_lb42:;
                    {
                        uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                        uint8_t t310 = (uint8_t)(t309 == ((uint8_t)9ULL));
                        if (!t310) {
                            goto gm_lb43;
                        }
                        gm_l26 = ((uint8_t)1);
                        goto gm_lb41;
                    }
gm_lb43:;
                    {
                        uint8_t t311 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                        uint8_t t312 = (uint8_t)(t311 == ((uint8_t)7ULL));
                        if (!t312) {
                            goto gm_lb44;
                        }
                        gm_l26 = ((uint8_t)1);
                        goto gm_lb41;
                    }
gm_lb44:;
                    {
                        gm_l26 = ((uint8_t)0);
                        goto gm_lb41;
                    }
gm_lb45:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 317, 16);
                }
gm_lb41:;
                {
                    {
                        uint8_t t313 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                        uint8_t t314 = (uint8_t)(t313 == ((uint8_t)13ULL));
                        if (!t314) {
                            goto gm_lb47;
                        }
                        gm_t88rcucg1b7uk t315 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l24) + 8));
                        gm_l27 = t315;
                        void * t316 = gm_l0;
                        void * t317 = GM_LD(void *, ((uint8_t *)t316));
                        gm_t88rcucg1b7uk t318 = gm_l27;
                        uint8_t t319 = gm_f_is_nullable_pointer_nkie06s(t317, GM_CONV(gm_csguankko4lmhd, t318));
                        if (t319) {
                            gm_l26 = ((uint8_t)1);
                        }
                        goto gm_lb46;
                    }
gm_lb47:;
                }
gm_lb46:;
                {
                    {
                        uint8_t t320 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t321 = (uint8_t)(t320 == ((uint8_t)72ULL));
                        if (!t321) {
                            goto gm_lb49;
                        }
                        uint8_t t322 = gm_l25;
                        gm_l28 = t322;
                        goto gm_lb48;
                    }
gm_lb49:;
                    {
                        uint8_t t323 = gm_l19;
                        if (t323) {
                            uint8_t t324 = gm_l25;
                            if (t324) {
                                gm_l62 = ((uint8_t)1);
                            } else {
                                uint8_t t325 = gm_l26;
                                gm_l62 = t325;
                            }
                            uint8_t t326 = gm_l62;
                            if (t326) {
                                gm_l61 = ((uint8_t)1);
                            } else {
                                {
                                    {
                                        uint8_t t327 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                        uint8_t t328 = (uint8_t)(t327 == ((uint8_t)3ULL));
                                        if (!t328) {
                                            goto gm_lb52;
                                        }
                                        gm_l63 = ((uint8_t)1);
                                        goto gm_lb51;
                                    }
gm_lb52:;
                                    {
                                        gm_l63 = ((uint8_t)0);
                                        goto gm_lb51;
                                    }
gm_lb53:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 323, 46);
                                }
gm_lb51:;
                                uint8_t t329 = gm_l63;
                                gm_l61 = t329;
                            }
                            uint8_t t330 = gm_l61;
                            if (t330) {
                                gm_l60 = ((uint8_t)1);
                            } else {
                                void * t331 = gm_l0;
                                void * t332 = GM_LD(void *, ((uint8_t *)t331));
                                gm_t88rcucg1b7uk t333 = gm_l18;
                                gm_tkn42u7na3t81 t334 = gm_f_bits_struct_ty_l1kjtap(t332, GM_CONV(gm_csguankko4lmhd, t333));
                                gm_l65 = t334;
                                {
                                    {
                                        uint8_t t335 = (uint8_t)((((uint8_t *)&gm_l65))[4] != 0);
                                        if (t335) {
                                            goto gm_lb55;
                                        }
                                        gm_l64 = ((uint8_t)0);
                                        goto gm_lb54;
                                    }
gm_lb55:;
                                    {
                                        gm_l64 = ((uint8_t)1);
                                        goto gm_lb54;
                                    }
gm_lb56:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 323, 65);
                                }
gm_lb54:;
                                uint8_t t336 = gm_l64;
                                gm_l60 = t336;
                            }
                            uint8_t t337 = gm_l60;
                            gm_l59 = t337;
                        } else {
                            uint8_t t338 = gm_l25;
                            if (t338) {
                                gm_l67 = ((uint8_t)1);
                            } else {
                                uint8_t t339 = gm_l26;
                                gm_l67 = t339;
                            }
                            uint8_t t340 = gm_l67;
                            if (t340) {
                                gm_l66 = ((uint8_t)1);
                            } else {
                                uint8_t t341 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                uint8_t t342 = (uint8_t)((t341 == ((uint8_t)4ULL)));
                                gm_t53at80pfdus3 t343 = GM_LD(gm_t53at80pfdus3, ((uint8_t *)&F.l24));
                                gm_t53at80pfdus3 t344;
                                memset(&t344, 0, sizeof t344);
                                GM_ST(uint8_t, ((uint8_t *)&t344 + 0), ((uint8_t)4ULL));
                                gm_l66 = t342;
                            }
                            uint8_t t345 = gm_l66;
                            gm_l59 = t345;
                        }
                        uint8_t t346 = gm_l59;
                        gm_l28 = t346;
                        goto gm_lb48;
                    }
gm_lb50:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 321, 15);
                }
gm_lb48:;
            }
            {
                uint8_t t347 = gm_l28;
                uint8_t t348 = (uint8_t)!t347;
                if (t348) {
                    void * t349 = gm_l0;
                    void * t350 = GM_LD(void *, ((uint8_t *)&F.l11));
                    uint64_t t351 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t351)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t351, gm_srcruugaa9g5kd5, 326, 22);
                    gm_tl874t2atnlh3 t352 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t350) + (uintptr_t)((uint64_t)0ULL) * 96) + 80));
                    gm_b16_8 t353 = gm_l1;
                    void * t354 = gm_l0;
                    gm_t88rcucg1b7uk t355 = gm_l18;
                    gm_b16_8 t356 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t354, t355);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t357;
                    GM_ST(gm_b16_8, ((uint8_t *)&t357 + 0), t353);
                    GM_ST(gm_b16_8, ((uint8_t *)&t357 + 16), t356);
                    gm_b16_8 t358 = gm_f_format_6hk79kh((void *)NULL, cx, NULL, &t357);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)&t358));
                    gm_b0_1 t360 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t349, t352, t359);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t361 = (void *)((uint8_t *)&F.l17);
                void * t362 = gm_l20;
                gm_b0_1 t363 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t361, &(*(gm_th7vjdre624ls *)((uint8_t *)t362)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t364 = gm_l19;
                if (t364) {
                    void * t365 = gm_l0;
                    void * t366 = GM_LD(void *, ((uint8_t *)t365));
                    gm_tnpifv20irnph t367 = gm_f_sys_set_pqe8mto((void *)NULL, cx, NULL, t366);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t367;
                    void * t368 = gm_l0;
                    void * t369 = (void *)((uint8_t *)&gm_l29);
                    gm_tl874t2atnlh3 t370 = gm_l3;
                    gm_b0_1 t371 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t368, t369, t370);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
        }
    }
    {
        uint8_t t372 = gm_l9;
        if (t372) {
            gm_l30 = ((uint64_t)1ULL);
        } else {
            gm_l30 = ((uint64_t)0ULL);
        }
        gm_l32 = ((uint64_t)0ULL);
        uint64_t t373 = gm_l6;
        gm_l31 = t373;
        {
            for (;;) {
                uint64_t t374 = gm_l32;
                uint64_t t375 = gm_l31;
                uint8_t t376 = (t374 < t375);
                if (!t376) {
                    goto gm_lb57;
                }
                {
                    {
                        {
                            uint64_t t377 = gm_l32;
                            gm_l33 = t377;
                            void * t378 = gm_l0;
                            void * t379 = GM_LD(void *, ((uint8_t *)&F.l11));
                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                            uint64_t t381 = gm_l30;
                            uint64_t t382 = gm_l33;
                            uint64_t r383; bool o384 = __builtin_add_overflow(t381, t382, &r383);
                            if (o384) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 336, 29);
                            uint64_t t385 = r383;
                            if ((uintptr_t)t385 >= (uintptr_t)(t380)) gm_trap_index((uintptr_t)t385, t380, gm_srcruugaa9g5kd5, 336, 23);
                            void * t386 = (void *)(((uint8_t *)t379) + (uintptr_t)t385 * 96);
                            gm_t88rcucg1b7uk t387 = gm_l18;
                            gm_tkn42u7na3t81 t388;
                            GM_ST(uint8_t, (uint8_t *)&t388 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t388 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t388), t387);
                            ((uint8_t *)&t388)[4] = 1;
                            void * t389 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t378, t386, t388);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l34 = t389;
                            void * t390 = (void *)((uint8_t *)&F.l17);
                            void * t391 = gm_l0;
                            void * t392 = gm_l34;
                            gm_t88rcucg1b7uk t393 = gm_l18;
                            void * t394 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t391, t392, t393);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t395 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t390, &(*(gm_th7vjdre624ls *)((uint8_t *)t394)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb60;
                        }
gm_lb61:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 335, 5);
                    }
gm_lb60:;
                }
gm_lb59:;
                uint64_t t396 = gm_l32;
                uint64_t r397; bool o398 = __builtin_add_overflow(t396, ((uint64_t)1ULL), &r397);
                uint64_t t399 = r397;
                gm_l32 = t399;
            }
        }
gm_lb57:;
        gm_l36 = ((uint64_t)0ULL);
        uint64_t t400 = gm_l7;
        gm_l35 = t400;
        {
            for (;;) {
                uint64_t t401 = gm_l36;
                uint64_t t402 = gm_l35;
                uint8_t t403 = (t401 < t402);
                if (!t403) {
                    goto gm_lb62;
                }
                {
                    {
                        {
                            uint64_t t404 = gm_l36;
                            gm_l37 = t404;
                            void * t405 = GM_LD(void *, ((uint8_t *)&F.l11));
                            uint64_t t406 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                            uint64_t t407 = gm_l30;
                            uint64_t t408 = gm_l6;
                            uint64_t r409; bool o410 = __builtin_add_overflow(t407, t408, &r409);
                            if (o410) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 340, 21);
                            uint64_t t411 = r409;
                            uint64_t t412 = gm_l37;
                            uint64_t r413; bool o414 = __builtin_add_overflow(t411, t412, &r413);
                            if (o414) gm_trap("integer overflow in `+`", gm_srcruugaa9g5kd5, 340, 21);
                            uint64_t t415 = r413;
                            if ((uintptr_t)t415 >= (uintptr_t)(t406)) gm_trap_index((uintptr_t)t415, t406, gm_srcruugaa9g5kd5, 340, 15);
                            void * t416 = (void *)(((uint8_t *)t405) + (uintptr_t)t415 * 96);
                            gm_l38 = t416;
                            void * t417 = gm_l0;
                            void * t418 = gm_l38;
                            gm_t88rcucg1b7uk t419 = gm_l16;
                            gm_tkn42u7na3t81 t420;
                            GM_ST(uint8_t, (uint8_t *)&t420 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t420 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t420), t419);
                            ((uint8_t *)&t420)[4] = 1;
                            void * t421 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t417, t418, t420);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l39 = t421;
                            void * t422 = gm_l0;
                            void * t423 = gm_l39;
                            gm_t88rcucg1b7uk t424 = gm_l16;
                            void * t425 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t422, t423, t424);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l39 = t425;
                            {
                                {
                                    void * t426 = gm_l39;
                                    uint8_t t427 = GM_LD(uint8_t, ((((uint8_t *)t426) + 8) + 0));
                                    uint8_t t428 = (uint8_t)(t427 == ((uint8_t)37ULL));
                                    if (!t428) {
                                        goto gm_lb68;
                                    }
                                    gm_ttggq7ng4kp3p t429 = GM_LD(gm_ttggq7ng4kp3p, ((((uint8_t *)t426) + 8) + 8));
                                    gm_l40 = t429;
                                    {
                                        {
                                            uint8_t t430 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l40) + 8)) != 0);
                                            if (t430) {
                                                goto gm_lb70;
                                            }
                                            gm_l68 = ((uint8_t)1);
                                            goto gm_lb69;
                                        }
gm_lb70:;
                                        {
                                            gm_l68 = ((uint8_t)0);
                                            goto gm_lb69;
                                        }
gm_lb71:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 345, 16);
                                    }
gm_lb69:;
                                    uint8_t t431 = gm_l68;
                                    if (t431) {
                                        {
                                            {
                                                {
                                                    void * t432 = gm_l0;
                                                    void * t433 = GM_LD(void *, ((uint8_t *)t432));
                                                    gm_t88rcucg1b7uk t434 = gm_l16;
                                                    gm_f_union_variants_a7khaqp((void *)&gm_l69, t433, GM_CONV(gm_csguankko4lmhd, t434));
                                                }
                                                uint8_t t435 = (uint8_t)((((uint8_t *)&gm_l69))[24] != 0);
                                                if (!t435) {
                                                    goto gm_lb73;
                                                }
                                                {
                                                    memmove(((uint8_t *)&gm_l41), ((uint8_t *)&gm_l69), 24);
                                                }
                                                void * t436 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                uint32_t t438 = GM_LD(uint32_t, ((uint8_t *)&gm_l40));
                                                if ((uintptr_t)t438 >= (uintptr_t)(t437)) gm_trap_index((uintptr_t)t438, t437, gm_srcruugaa9g5kd5, 347, 30);
                                                gm_b16_8 t439 = GM_LD(gm_b16_8, (((uint8_t *)t436) + (uintptr_t)t438 * 72));
                                                gm_l42 = t439;
                                                {
                                                    {
                                                        uint8_t t440 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                        uint8_t t441 = (uint8_t)(t440 == ((uint8_t)68ULL));
                                                        if (!t441) {
                                                            goto gm_lb75;
                                                        }
                                                        gm_b16_8 t442 = gm_l42;
                                                        gm_b16_8 t443;
                                                        GM_ST(void *, (uint8_t *)&t443, (void *)(gm_sssursgo48qb3));
                                                        GM_ST(uintptr_t, (uint8_t *)&t443 + 8, (uintptr_t)(7));
                                                        gm_b16_8 t444;
                                                        GM_ST(void *, (uint8_t *)&t444, (void *)(gm_suia0naoru7mp));
                                                        GM_ST(uintptr_t, (uint8_t *)&t444 + 8, (uintptr_t)(6));
                                                        gm_t6j6smj7qoctu t445;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t445 + 0), t443);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t445 + 16), t444);
                                                        uint8_t t446 = 0;
                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t445) + 0, ((uint8_t *)&t442))) t446 = 1;
                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t445) + 16, ((uint8_t *)&t442))) t446 = 1;
                                                        uint8_t t447 = (uint8_t)(t446);
                                                        gm_l43 = t447;
                                                        goto gm_lb74;
                                                    }
gm_lb75:;
                                                    {
                                                        uint8_t t448 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                        uint8_t t449 = (uint8_t)(t448 == ((uint8_t)71ULL));
                                                        if (!t449) {
                                                            goto gm_lb76;
                                                        }
                                                        uint64_t t450 = gm_l37;
                                                        uint8_t t451 = ((t450 == ((uint64_t)1ULL)));
                                                        if (t451) {
                                                            gm_b16_8 t452 = gm_l42;
                                                            gm_b16_8 t453;
                                                            GM_ST(void *, (uint8_t *)&t453, (void *)(gm_sssursgo48qb3));
                                                            GM_ST(uintptr_t, (uint8_t *)&t453 + 8, (uintptr_t)(7));
                                                            gm_b16_8 t454;
                                                            GM_ST(void *, (uint8_t *)&t454, (void *)(gm_suia0naoru7mp));
                                                            GM_ST(uintptr_t, (uint8_t *)&t454 + 8, (uintptr_t)(6));
                                                            gm_t6j6smj7qoctu t455;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t455 + 0), t453);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t455 + 16), t454);
                                                            uint8_t t456 = 0;
                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t455) + 0, ((uint8_t *)&t452))) t456 = 1;
                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t455) + 16, ((uint8_t *)&t452))) t456 = 1;
                                                            uint8_t t457 = (uint8_t)(t456);
                                                            gm_l70 = t457;
                                                        } else {
                                                            gm_l70 = ((uint8_t)0);
                                                        }
                                                        uint8_t t458 = gm_l70;
                                                        gm_l43 = t458;
                                                        goto gm_lb74;
                                                    }
gm_lb76:;
                                                    {
                                                        uint8_t t459 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                        uint8_t t460 = (uint8_t)(t459 == ((uint8_t)69ULL));
                                                        if (!t460) {
                                                            goto gm_lb77;
                                                        }
                                                        gm_b16_8 t461 = gm_l42;
                                                        gm_b16_8 t462;
                                                        GM_ST(void *, (uint8_t *)&t462, (void *)(gm_sm2tcicavq8d5));
                                                        GM_ST(uintptr_t, (uint8_t *)&t462 + 8, (uintptr_t)(7));
                                                        gm_b16_8 t463;
                                                        GM_ST(void *, (uint8_t *)&t463, (void *)(gm_suia0naoru7mp));
                                                        GM_ST(uintptr_t, (uint8_t *)&t463 + 8, (uintptr_t)(6));
                                                        gm_t6j6smj7qoctu t464;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t464 + 0), t462);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t464 + 16), t463);
                                                        uint8_t t465 = 0;
                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t464) + 0, ((uint8_t *)&t461))) t465 = 1;
                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t464) + 16, ((uint8_t *)&t461))) t465 = 1;
                                                        uint8_t t466 = (uint8_t)(t465);
                                                        gm_l43 = t466;
                                                        goto gm_lb74;
                                                    }
gm_lb77:;
                                                    {
                                                        gm_l43 = ((uint8_t)0);
                                                        goto gm_lb74;
                                                    }
gm_lb78:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 348, 28);
                                                }
gm_lb74:;
                                                uint8_t t467 = gm_l43;
                                                if (t467) {
                                                    gm_t8588ma2cr9d7 t468 = gm_l5;
                                                    uint8_t t469 = GM_LD(uint8_t, (((uint8_t *)&t468) + 0));
                                                    uint8_t t470 = (uint8_t)((t469 == ((uint8_t)71ULL)));
                                                    gm_t8588ma2cr9d7 t471;
                                                    GM_ST(uint8_t, (uint8_t *)&t471 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t471 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t471 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t471 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t471 + 0), ((uint8_t)71ULL));
                                                    if (t470) {
                                                        gm_b16_8 t472;
                                                        GM_ST(void *, (uint8_t *)&t472, (void *)(gm_sbtpqmkmtr4s9));
                                                        GM_ST(uintptr_t, (uint8_t *)&t472 + 8, (uintptr_t)(37));
                                                        gm_l44 = t472;
                                                    } else {
                                                        gm_b16_8 t473;
                                                        GM_ST(void *, (uint8_t *)&t473, (void *)(gm_sl802incsej58));
                                                        GM_ST(uintptr_t, (uint8_t *)&t473 + 8, (uintptr_t)(18));
                                                        gm_l44 = t473;
                                                    }
                                                    void * t474 = gm_l0;
                                                    void * t475 = gm_l38;
                                                    gm_tl874t2atnlh3 t476 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t475) + 80));
                                                    gm_b16_8 t477 = gm_l42;
                                                    gm_b16_8 t478 = gm_l44;
                                                    gm_t6j6smj7qoctu t479;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t479 + 0), t477);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t479 + 16), t478);
                                                    gm_b16_8 t480 = gm_f_format_sphfl1m((void *)NULL, cx, NULL, &t479);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t481 = GM_LD(gm_b16_8, ((uint8_t *)&t480));
                                                    gm_b0_1 t482 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t474, t476, t481);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb72;
                                            }
gm_lb73:;
                                        }
gm_lb72:;
                                    }
                                    goto gm_lb67;
                                }
gm_lb68:;
                            }
gm_lb67:;
                            void * t483 = (void *)((uint8_t *)&F.l17);
                            void * t484 = gm_l39;
                            gm_b0_1 t485 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t483, &(*(gm_th7vjdre624ls *)((uint8_t *)t484)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb65;
                        }
gm_lb66:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 339, 5);
                    }
gm_lb65:;
                }
gm_lb64:;
                uint64_t t486 = gm_l36;
                uint64_t r487; bool o488 = __builtin_add_overflow(t486, ((uint64_t)1ULL), &r487);
                uint64_t t489 = r487;
                gm_l36 = t489;
            }
        }
gm_lb62:;
    }
    {
        {
            {
                {
                    {
                        uint8_t t490 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t491 = (uint8_t)(t490 == ((uint8_t)68ULL));
                        if (!t491) {
                            goto gm_lb82;
                        }
                        goto gm_lb81;
                    }
gm_lb82:;
                    {
                        uint8_t t492 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t493 = (uint8_t)(t492 == ((uint8_t)70ULL));
                        if (!t493) {
                            goto gm_lb83;
                        }
                        goto gm_lb81;
                    }
gm_lb83:;
                    {
                        uint8_t t494 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t495 = (uint8_t)(t494 == ((uint8_t)72ULL));
                        if (!t495) {
                            goto gm_lb84;
                        }
                        goto gm_lb81;
                    }
gm_lb84:;
                    {
                        uint8_t t496 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t497 = (uint8_t)(t496 == ((uint8_t)74ULL));
                        if (!t497) {
                            goto gm_lb85;
                        }
                        goto gm_lb81;
                    }
gm_lb85:;
                    goto gm_lb80;
                }
gm_lb81:;
                gm_t88rcucg1b7uk t498 = gm_l18;
                gm_l45 = t498;
                goto gm_lb79;
            }
gm_lb80:;
            {
                uint8_t t499 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                uint8_t t500 = (uint8_t)(t499 == ((uint8_t)71ULL));
                if (!t500) {
                    goto gm_lb86;
                }
                void * t501 = gm_l4;
                gm_t88rcucg1b7uk t502 = gm_l18;
                gm_t88rcucg1b7uk t503 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t501, t502);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l45 = t503;
                goto gm_lb79;
            }
gm_lb86:;
            {
                void * t504 = gm_l4;
                gm_t88rcucg1b7uk t505 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t504);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l45 = t505;
                goto gm_lb79;
            }
gm_lb87:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 363, 11);
        }
gm_lb79:;
        gm_t88rcucg1b7uk t506 = gm_l45;
        gm_t8588ma2cr9d7 t507 = gm_l5;
        gm_b16_8 t508 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
        gm_t9q8lhljes74c t509;
        GM_ST(uint32_t, (uint8_t *)&t509 + 12, 0);
        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t509 + 0), t507);
        GM_ST(gm_b16_8, ((uint8_t *)&t509 + 16), t508);
        gm_tl874t2atnlh3 t510 = gm_l3;
        gm_tmun1frmr8p8u t511;
        GM_ST(uint8_t, (uint8_t *)&t511 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t511 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t511 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t511 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t511 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t511 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t511 + 0), ((uint8_t)32ULL));
        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t511 + 8), t509);
        void * t512 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t506, &t511, t510);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t512;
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
inline __attribute__((aligned(4))) void gm_f_coerced_args_csd6vvs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_coerced_args_csd6vvs F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* tys */
    gm_b16_8 gm_l2; /* args */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    void * gm_l8; /* v */
    GM_STACK_CHECK(&F, 340u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_vp1djv1_2((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t9;
    }
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l4 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = gm_l4;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l5;
                        gm_l6 = t14;
                        uint64_t t15 = gm_l6;
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t17 = (t15 >= t16);
                        if (t17) {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    void * t18 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t20 = gm_l6;
                                    uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t18) + (uintptr_t)t20 * 152) + 0));
                                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                                    if (!t22) {
                                        goto gm_lb7;
                                    }
                                    memmove(((uint8_t *)&F.l7), ((((uint8_t *)t18) + (uintptr_t)t20 * 152) + 8), 96);
                                }
                                void * t23 = gm_l0;
                                void * t24 = (void *)((uint8_t *)&F.l7);
                                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t27 = gm_l6;
                                gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t25) + (uintptr_t)t27 * 4));
                                gm_tkn42u7na3t81 t29;
                                GM_ST(uint8_t, (uint8_t *)&t29 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t29 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t29), t28);
                                ((uint8_t *)&t29)[4] = 1;
                                void * t30 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t23, t24, t29);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l8 = t30;
                                {
                                    void * t31 = (void *)((uint8_t *)&F.l3);
                                    void * t32 = gm_l0;
                                    void * t33 = gm_l8;
                                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t36 = gm_l6;
                                    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                                    void * t38 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t32, t33, t37);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t39 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t31, &(*(gm_th7vjdre624ls *)((uint8_t *)t38)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 629, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l5;
            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
            uint64_t t43 = r41;
            gm_l5 = t43;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t44);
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
inline __attribute__((aligned(4))) void gm_f_const_str_here_o6es0l2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_const_str_here_o6es0l2 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    void * gm_l2; /* v */
    gm_b16_8 gm_l3; /* b */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    void * t7 = gm_l0;
    void * t8 = gm_l1;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_t88rcucg1b7uk t12 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    void * t14 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t7, t8, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    {
        {
            void * t15 = gm_l2;
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)4ULL));
            if (!t17) {
                goto gm_lb2;
            }
            gm_b16_8 t18 = GM_LD(gm_b16_8, ((((uint8_t *)t15) + 8) + 8));
            gm_l3 = t18;
            gm_b16_8 t19 = gm_l3;
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 0), ((uint8_t)0ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t19);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    void * t23 = gm_l2;
    gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
    uint8_t t25 = gm_f_is_error_8k27gd1(t22, GM_CONV(gm_csguankko4lmhd, t24));
    if (t25) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t26 = gm_l2;
        {
            {
                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)13ULL));
                if (!t28) {
                    goto gm_lb4;
                }
                gm_l5 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l5 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 783, 35);
        }
gm_lb3:;
        uint8_t t29 = gm_l5;
        gm_l4 = t29;
    }
    uint8_t t30 = gm_l4;
    if (t30) {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 0), ((uint8_t)1ULL));
        goto gm_fdone;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 0), ((uint8_t)2ULL));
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
__attribute__((aligned(4))) void * gm_f_copy_intrinsic_927eg0q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_copy_intrinsic_927eg0q F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    void * gm_l6; /* dv */
    gm_t88rcucg1b7uk gm_l7; /* elem */
    gm_t88rcucg1b7uk gm_l8; /* st */
    void * gm_l9; /* sv */
    GM_STACK_CHECK(&F, 677u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l11;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_l3 = t8;
    {
        {
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t10 = ((t9 == ((uint64_t)2ULL)));
            if (!t10) {
                goto gm_lb2;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_srcruugaa9g5kd5, 679, 44);
                uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
                if (!t14) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l4), ((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t16, gm_srcruugaa9g5kd5, 679, 79);
                uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)((uint64_t)1ULL) * 152) + 0));
                uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
                if (!t18) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t15) + (uintptr_t)((uint64_t)1ULL) * 152) + 8), 96);
            }
            void * t19 = gm_l0;
            void * t20 = (void *)((uint8_t *)&F.l4);
            gm_tkn42u7na3t81 t21;
            memset(&t21, 0, sizeof t21);
            void * t22 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t19, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t22;
            {
                {
                    {
                        void * t23 = gm_l3;
                        void * t24 = gm_l0;
                        void * t25 = (void *)(((uint8_t *)t24) + 96);
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, ((uint8_t *)t26));
                        void * t28 = gm_l6;
                        gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
                        gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t25, t27, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&gm_l11, t23, GM_CONV(gm_csguankko4lmhd, t30));
                    }
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)10ULL));
                    if (!t32) {
                        goto gm_lb4;
                    }
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t34 = ((t33 == ((uint8_t)0)));
                    if (!t34) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l11) + 8) + 4));
                    gm_l7 = t35;
                    void * t36 = gm_l3;
                    gm_t88rcucg1b7uk t37 = gm_l7;
                    gm_t88rcucg1b7uk t38 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t36, ((uint8_t)1), t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t38;
                    void * t39 = gm_l0;
                    void * t40 = gm_l0;
                    void * t41 = (void *)((uint8_t *)&F.l5);
                    gm_t88rcucg1b7uk t42 = gm_l8;
                    gm_tkn42u7na3t81 t43;
                    GM_ST(uint8_t, (uint8_t *)&t43 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t43 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t43), t42);
                    ((uint8_t *)&t43)[4] = 1;
                    void * t44 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t40, t41, t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t45 = gm_l8;
                    void * t46 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t39, t44, t45);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t46;
                    {
                        gm_trqfvmjtt4sij t47;
                        gm_f_list_vp1djv1_2((void *)&t47, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t47;
                    }
                    {
                        void * t48 = (void *)((uint8_t *)&F.l10);
                        void * t49 = gm_l6;
                        gm_b0_1 t50 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t48, &(*(gm_th7vjdre624ls *)((uint8_t *)t49)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t51 = (void *)((uint8_t *)&F.l10);
                        void * t52 = gm_l9;
                        gm_b0_1 t53 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t51, &(*(gm_th7vjdre624ls *)((uint8_t *)t52)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t54 = gm_l3;
                        gm_t88rcucg1b7uk t55 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                        gm_t8588ma2cr9d7 t57;
                        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)83ULL));
                        gm_t9q8lhljes74c t58;
                        GM_ST(uint32_t, (uint8_t *)&t58 + 12, 0);
                        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t58 + 0), t57);
                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t56);
                        gm_tl874t2atnlh3 t59 = gm_l2;
                        gm_tmun1frmr8p8u t60;
                        GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t60 + 8), t58);
                        void * t61 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t55, &t60, t59);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t61;
                        goto gm_fret;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t62 = gm_l0;
    gm_tl874t2atnlh3 t63 = gm_l2;
    gm_b16_8 t64;
    GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sljdfefkkeqgn));
    GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(89));
    gm_b0_1 t65 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t62, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t66 = gm_l0;
    void * t67 = GM_LD(void *, ((uint8_t *)t66));
    gm_tl874t2atnlh3 t68 = gm_l2;
    void * t69 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t69;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_hash_intrinsic_ondgght(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_hash_intrinsic_ondgght F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    void * gm_l6; /* x */
    gm_t88rcucg1b7uk gm_l7; /* xt */
    uint8_t gm_l8; /* allowed */
    gm_t88rcucg1b7uk gm_l9; /* u64_ty */
    void * gm_l10; /* seed */
    GM_STACK_CHECK(&F, 781u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_l3 = t8;
    {
        {
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t10 = ((t9 == ((uint64_t)2ULL)));
            if (!t10) {
                goto gm_lb2;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_srcruugaa9g5kd5, 374, 45);
                uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
                if (!t14) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l4), ((((uint8_t *)t11) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t16, gm_srcruugaa9g5kd5, 374, 81);
                uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)((uint64_t)1ULL) * 152) + 0));
                uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
                if (!t18) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t15) + (uintptr_t)((uint64_t)1ULL) * 152) + 8), 96);
            }
            void * t19 = gm_l0;
            void * t20 = (void *)((uint8_t *)&F.l4);
            gm_tkn42u7na3t81 t21;
            memset(&t21, 0, sizeof t21);
            void * t22 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t19, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t22;
            void * t23 = gm_l0;
            void * t24 = gm_l6;
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sn7k3frnltojm));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(7));
            void * t26 = gm_f_soa_columns_tuple_ns477md((void *)NULL, cx, NULL, t23, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t26;
            void * t27 = gm_l0;
            void * t28 = (void *)(((uint8_t *)t27) + 96);
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            void * t31 = gm_l6;
            gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t31));
            gm_t88rcucg1b7uk t33 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t28, t30, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t33;
            void * t34 = gm_l0;
            gm_t88rcucg1b7uk t35 = gm_l7;
            uint8_t t36 = gm_f_eq_allowed_d841u9b((void *)NULL, cx, NULL, t34, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t36;
            {
                {
                    void * t37 = gm_l3;
                    gm_t88rcucg1b7uk t38 = gm_l7;
                    uint8_t t39 = gm_f_has_infer_3o82a0b(t37, GM_CONV(gm_csguankko4lmhd, t38));
                    uint8_t t40 = (uint8_t)!t39;
                    if (!t40) {
                        goto gm_lb4;
                    }
                    void * t41 = gm_l3;
                    gm_t88rcucg1b7uk t42 = gm_l7;
                    uint8_t t43 = gm_f_is_error_8k27gd1(t41, GM_CONV(gm_csguankko4lmhd, t42));
                    uint8_t t44 = (uint8_t)!t43;
                    if (!t44) {
                        goto gm_lb4;
                    }
                    uint8_t t45 = gm_l8;
                    uint8_t t46 = (uint8_t)!t45;
                    if (!t46) {
                        goto gm_lb4;
                    }
                    void * t47 = gm_l0;
                    gm_tl874t2atnlh3 t48 = gm_l2;
                    void * t49 = gm_l0;
                    gm_t88rcucg1b7uk t50 = gm_l7;
                    gm_b16_8 t51 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t49, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t52;
                    GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t51);
                    gm_b16_8 t53 = gm_f_format_ci5hb2n((void *)NULL, cx, NULL, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
                    gm_b0_1 t55 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t47, t48, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            void * t56 = gm_l3;
            gm_t88rcucg1b7uk t57 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t56, ((uint8_t)0), ((uint16_t)64ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t57;
            void * t58 = gm_l0;
            void * t59 = (void *)((uint8_t *)&F.l5);
            gm_t88rcucg1b7uk t60 = gm_l9;
            gm_tkn42u7na3t81 t61;
            GM_ST(uint8_t, (uint8_t *)&t61 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t61 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t61), t60);
            ((uint8_t *)&t61)[4] = 1;
            void * t62 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t58, t59, t61);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t62;
            void * t63 = gm_l0;
            void * t64 = gm_l10;
            gm_t88rcucg1b7uk t65 = gm_l9;
            void * t66 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t63, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t66;
            {
                gm_trqfvmjtt4sij t67;
                gm_f_list_vp1djv1_2((void *)&t67, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l11 = t67;
            }
            {
                void * t68 = (void *)((uint8_t *)&F.l11);
                void * t69 = gm_l6;
                gm_b0_1 t70 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t68, &(*(gm_th7vjdre624ls *)((uint8_t *)t69)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t71 = (void *)((uint8_t *)&F.l11);
                void * t72 = gm_l10;
                gm_b0_1 t73 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t71, &(*(gm_th7vjdre624ls *)((uint8_t *)t72)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_t88rcucg1b7uk t74 = gm_l9;
                gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_t8588ma2cr9d7 t76;
                GM_ST(uint8_t, (uint8_t *)&t76 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t76 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)66ULL));
                gm_t9q8lhljes74c t77;
                GM_ST(uint32_t, (uint8_t *)&t77 + 12, 0);
                GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t77 + 0), t76);
                GM_ST(gm_b16_8, ((uint8_t *)&t77 + 16), t75);
                gm_tl874t2atnlh3 t78 = gm_l2;
                gm_tmun1frmr8p8u t79;
                GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t79 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t79 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t79 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t79 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t79 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)32ULL));
                GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t79 + 8), t77);
                void * t80 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t74, &t79, t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t80;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t81 = gm_l0;
    gm_tl874t2atnlh3 t82 = gm_l2;
    gm_b16_8 t83;
    GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sk9qhfibomcn3));
    GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(47));
    gm_b0_1 t84 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t81, t82, t83);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t85 = gm_l0;
    void * t86 = GM_LD(void *, ((uint8_t *)t85));
    gm_tl874t2atnlh3 t87 = gm_l2;
    void * t88 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t86, t87);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_heap_intrinsic_rbu92n5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_heap_intrinsic_rbu92n5 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* usize_ty */
    gm_t88rcucg1b7uk gm_l6; /* bytes */
    gm_b16_8 gm_l7; /* params */
    gm_t8588ma2cr9d7 gm_l8; /* op */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    gm_t88rcucg1b7uk gm_l10; /* raw */
    gm_t88rcucg1b7uk gm_l11; /* u32_ty */
    gm_tkfae4jn3ufjc gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t88rcucg1b7uk gm_l16; /* t */
    gm_t3f48nlotlk49 gm_l18; /* <tmp> */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_t88rcucg1b7uk gm_l21; /* t */
    gm_b16_8 gm_l22; /* vals */
    GM_STACK_CHECK(&F, 1492u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t8588ma2cr9d7 gm_l23;
    gm_th2lqbo77pvsc gm_l24;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l4 = t22;
    void * t23 = gm_l4;
    gm_t88rcucg1b7uk t24 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t24;
    {
        void * t25 = gm_l4;
        void * t26 = gm_l4;
        gm_t88rcucg1b7uk t27 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t26, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbngattl1fo51 t28;
        GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t28 + 4), t27);
        gm_t53at80pfdus3 t29;
        memset(&t29, 0, sizeof t29);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)9ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t29 + 8), t28);
        gm_t88rcucg1b7uk t30 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t25, &t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t30;
    }
    gm_b16_8 t31 = gm_f_empty_slice_rcd2jln();
    gm_l7 = t31;
    gm_t8588ma2cr9d7 t32;
    GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t32 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t32 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)79ULL));
    gm_l8 = t32;
    void * t33 = gm_l4;
    gm_t88rcucg1b7uk t34 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t34;
    {
        {
            {
                {
                    gm_b16_8 t35 = gm_l1;
                    gm_b16_8 t36;
                    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sus2pjl36h2nd));
                    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(9));
                    uint8_t t37 = (gm_eq0iqiubfm7e(((uint8_t *)&t35), ((uint8_t *)&t36)));
                    if (!t37) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t38 = gm_l1;
                    gm_b16_8 t39;
                    GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sd0rfmo1vm5au));
                    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(11));
                    uint8_t t40 = (gm_eq0iqiubfm7e(((uint8_t *)&t38), ((uint8_t *)&t39)));
                    if (!t40) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            {
                void * t41 = gm_l4;
                gm_t53at80pfdus3 t42;
                memset(&t42, 0, sizeof t42);
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)7ULL));
                gm_t88rcucg1b7uk t43 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t41, &t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t43;
            }
            void * t44 = gm_l4;
            gm_t88rcucg1b7uk t45 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t44, ((uint8_t)0), ((uint16_t)32ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t45;
            {
                gm_trqfvmjtt4sij t46;
                gm_f_list_nof7vfj((void *)&t46, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t46;
            }
            {
                gm_t88rcucg1b7uk t47 = gm_l6;
                gm_t88rcucg1b7uk t48 = gm_l10;
                gm_t88rcucg1b7uk t49 = gm_l10;
                void * t50 = gm_l4;
                gm_t88rcucg1b7uk t51 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t52 = gm_l11;
                gm_t88rcucg1b7uk t53 = gm_l11;
                gm_tkfae4jn3ufjc t54;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 0), t47);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 4), t48);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 8), t49);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 12), t51);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 16), t52);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 20), t53);
                gm_l13 = t54;
            }
            void * t55 = (void *)((uint8_t *)&gm_l13);
            uint64_t t56 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(((uint8_t *)t55 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(t56));
            gm_l14 = t57;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t58 = gm_l15;
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb6;
                    }
                    {
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t63 = gm_l15;
                        {
                            {
                                gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t61) + (uintptr_t)t63 * 4));
                                gm_l16 = t64;
                                void * t65 = (void *)((uint8_t *)&F.l12);
                                gm_t88rcucg1b7uk t66 = gm_l16;
                                gm_b0_1 t67 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 652, 13);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t68 = gm_l15;
                    uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
                    uint64_t t71 = r69;
                    gm_l15 = t71;
                }
            }
gm_lb6:;
            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_l7 = t72;
            gm_b16_8 t73 = gm_l1;
            gm_b16_8 t74;
            GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sus2pjl36h2nd));
            GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(9));
            uint8_t t75 = (gm_eq0iqiubfm7e(((uint8_t *)&t73), ((uint8_t *)&t74)));
            if (t75) {
                gm_t8588ma2cr9d7 t76;
                GM_ST(uint8_t, (uint8_t *)&t76 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t76 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)81ULL));
                gm_l23 = t76;
            } else {
                gm_t8588ma2cr9d7 t77;
                GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t77 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)82ULL));
                gm_l23 = t77;
            }
            gm_t8588ma2cr9d7 t78 = gm_l23;
            gm_l8 = t78;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t79 = gm_l1;
            gm_b16_8 t80;
            GM_ST(void *, (uint8_t *)&t80, (void *)(gm_s6h791v5191sh));
            GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(10));
            uint8_t t81 = (gm_eq0iqiubfm7e(((uint8_t *)&t79), ((uint8_t *)&t80)));
            if (!t81) {
                goto gm_lb11;
            }
            gm_t88rcucg1b7uk t82 = gm_l5;
            gm_t88rcucg1b7uk t83 = gm_l5;
            gm_b16_8 t84 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t82, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t84;
            gm_t8588ma2cr9d7 t85;
            GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t85 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)78ULL));
            gm_l8 = t85;
            void * t86 = gm_l4;
            gm_t88rcucg1b7uk t87 = gm_l6;
            gm_t88rcucg1b7uk t88 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t86, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t88;
            goto gm_lb1;
        }
gm_lb11:;
        {
            gm_b16_8 t89 = gm_l1;
            gm_b16_8 t90;
            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_slbnluika7poc));
            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(10));
            uint8_t t91 = (gm_eq0iqiubfm7e(((uint8_t *)&t89), ((uint8_t *)&t90)));
            if (!t91) {
                goto gm_lb12;
            }
            gm_trqfvmjtt4sij t92;
            gm_f_list_nof7vfj((void *)&t92, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l17 = t92;
            gm_t88rcucg1b7uk t93 = gm_l6;
            gm_t88rcucg1b7uk t94 = gm_l5;
            gm_t88rcucg1b7uk t95 = gm_l5;
            gm_t88rcucg1b7uk t96 = gm_l5;
            gm_t3f48nlotlk49 t97;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t97 + 0), t93);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t97 + 4), t94);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t97 + 8), t95);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t97 + 12), t96);
            gm_l18 = t97;
            void * t98 = (void *)((uint8_t *)&gm_l18);
            uint64_t t99 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t100;
            GM_ST(void *, (uint8_t *)&t100, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(t99));
            gm_l19 = t100;
            gm_l20 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t101 = gm_l20;
                    uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint8_t t103 = (t101 < t102);
                    if (!t103) {
                        goto gm_lb13;
                    }
                    {
                        void * t104 = GM_LD(void *, ((uint8_t *)&gm_l19));
                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                        uint64_t t106 = gm_l20;
                        {
                            {
                                gm_t88rcucg1b7uk t107 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t104) + (uintptr_t)t106 * 4));
                                gm_l21 = t107;
                                void * t108 = (void *)((uint8_t *)&F.l17);
                                gm_t88rcucg1b7uk t109 = gm_l21;
                                gm_b0_1 t110 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t108, t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 663, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t111 = gm_l20;
                    uint64_t r112; bool o113 = __builtin_add_overflow(t111, ((uint64_t)1ULL), &r112);
                    uint64_t t114 = r112;
                    gm_l20 = t114;
                }
            }
gm_lb13:;
            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
            gm_l7 = t115;
            gm_t8588ma2cr9d7 t116;
            GM_ST(uint8_t, (uint8_t *)&t116 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t116 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t116 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t116 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)80ULL));
            gm_l8 = t116;
            void * t117 = gm_l4;
            gm_t88rcucg1b7uk t118 = gm_l6;
            gm_t88rcucg1b7uk t119 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t117, t118);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t119;
            goto gm_lb1;
        }
gm_lb12:;
        {
            gm_t88rcucg1b7uk t120 = gm_l6;
            gm_t88rcucg1b7uk t121 = gm_l5;
            gm_t88rcucg1b7uk t122 = gm_l5;
            gm_b16_8 t123 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t120, t121, t122);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t123;
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 647, 5);
    }
gm_lb1:;
    {
        void * t124 = gm_l0;
        gm_b16_8 t125 = gm_l7;
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
        gm_b16_8 t127 = gm_l2;
        gm_f_coerced_args_csd6vvs((void *)&gm_l24, (void *)NULL, cx, NULL, t124, t126, t127);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
    if (t128) {
        gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
        gm_l22 = t129;
    } else {
        void * t130 = gm_l0;
        void * t131 = GM_LD(void *, ((uint8_t *)t130));
        gm_tl874t2atnlh3 t132 = gm_l3;
        void * t133 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t131, t132);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t133;
        goto gm_fret;
    }
    {
        gm_t88rcucg1b7uk t134 = gm_l9;
        gm_t8588ma2cr9d7 t135 = gm_l8;
        gm_b16_8 t136 = gm_l22;
        gm_t9q8lhljes74c t137;
        GM_ST(uint32_t, (uint8_t *)&t137 + 12, 0);
        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t137 + 0), t135);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 16), t136);
        gm_tl874t2atnlh3 t138 = gm_l3;
        gm_tmun1frmr8p8u t139;
        GM_ST(uint8_t, (uint8_t *)&t139 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t139 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t139 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t139 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t139 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t139 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)32ULL));
        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t139 + 8), t137);
        void * t140 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t134, &t139, t138);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t140;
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
inline __attribute__((aligned(4))) void gm_f_int_limit_nncqn56(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2) {
    struct gm_fr_int_limit_nncqn56 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* max */
    uint8_t gm_l3; /* signed */
    uint64_t gm_l4; /* bits */
    uint8_t gm_l5; /* sg */
    uint16_t gm_l6; /* b */
    uint64_t gm_l7; /* magnitude */
    GM_STACK_CHECK(&F, 628u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l8;
    gm_l3 = ((uint8_t)0);
    gm_l4 = ((uint64_t)0ULL);
    {
        void * t7 = gm_l0;
        void * t8 = (void *)(((uint8_t *)t7) + 8);
        gm_t88rcucg1b7uk t9 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l8, t8, GM_CONV(gm_csguankko4lmhd, t9));
    }
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 8));
            gm_l5 = t12;
            uint16_t t13 = GM_LD(uint16_t, ((((uint8_t *)&gm_l8) + 8) + 2));
            gm_l6 = t13;
            uint8_t t14 = gm_l5;
            gm_l3 = t14;
            uint16_t t15 = gm_l6;
            uint64_t t16 = (uint64_t)t15;
            gm_l4 = t16;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
            if (!t18) {
                goto gm_lb3;
            }
            void * t19 = gm_l0;
            void * t20 = GM_LD(void *, ((uint8_t *)t19));
            void * t21 = (void *)(((uint8_t *)t20) + 88);
            uint32_t t22 = gm_f_ptr_bits_glps5i7(t21);
            uint64_t t23 = (uint64_t)t22;
            gm_l4 = t23;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
            if (!t25) {
                goto gm_lb4;
            }
            gm_l3 = ((uint8_t)1);
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, ((uint8_t *)t26));
            void * t28 = (void *)(((uint8_t *)t27) + 88);
            uint32_t t29 = gm_f_ptr_bits_glps5i7(t28);
            uint64_t t30 = (uint64_t)t29;
            gm_l4 = t30;
            goto gm_lb1;
        }
gm_lb4:;
        {
            memset(&(*(gm_thrdpodrs8pgt *)gm_out), 0, sizeof (*(gm_thrdpodrs8pgt *)gm_out));
            goto gm_fdone;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 888, 5);
    }
gm_lb1:;
    uint64_t t31 = gm_l4;
    uint8_t t32 = gm_l3;
    uint64_t t33 = (uint64_t)(int64_t)t32;
    uint64_t r34; bool o35 = __builtin_sub_overflow(t31, t33, &r34);
    if (o35) gm_trap("integer overflow in `-`", gm_srcruugaa9g5kd5, 900, 18);
    uint64_t t36 = r34;
    gm_l7 = t36;
    uint8_t t37 = gm_l2;
    if (t37) {
        gm_tbci5ospk5nnn t38;
        gm_f_one_08qg1op((void *)&t38, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t39 = gm_l7;
        gm_tbci5ospk5nnn t40;
        gm_f_shl_qqecl81((void *)&t40, (void *)NULL, cx, NULL, &t38, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbci5ospk5nnn t41;
        gm_f_one_08qg1op((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbci5ospk5nnn t42;
        gm_f_sub_pktm5cr((void *)&t42, (void *)NULL, cx, NULL, &t40, &t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 52, 0);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out)), t42);
        ((uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out))[48] = 1;
        goto gm_fdone;
    }
    uint8_t t43 = gm_l3;
    if (t43) {
        gm_tbci5ospk5nnn t44;
        gm_f_one_08qg1op((void *)&t44, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t45 = gm_l7;
        gm_tbci5ospk5nnn t46;
        gm_f_shl_qqecl81((void *)&t46, (void *)NULL, cx, NULL, &t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbci5ospk5nnn t47;
        gm_f_neg_agd5c5k((void *)&t47, (void *)NULL, cx, NULL, &t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 52, 0);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out)), t47);
        ((uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out))[48] = 1;
        goto gm_fdone;
    }
    {
        gm_tbci5ospk5nnn t48;
        gm_f_zero_s25l990((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out) + 52, 0);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out)), t48);
        ((uint8_t *)&(*(gm_thrdpodrs8pgt *)gm_out))[48] = 1;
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_intrinsic_type_arg_r5v6eil(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint64_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_intrinsic_type_arg_r5v6eil F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    uint64_t gm_l3; /* i */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t88rcucg1b7uk gm_l6; /* t */
    GM_STACK_CHECK(&F, 300u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tkn42u7na3t81 gm_l7;
    {
        {
            uint64_t t4 = gm_l3;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t6 = (t4 < t5);
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint64_t t9 = gm_l3;
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t7) + (uintptr_t)t9 * 152) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t7) + (uintptr_t)t9 * 152) + 8), 96);
            void * t12 = gm_l0;
            void * t13 = (void *)((uint8_t *)&F.l5);
            gm_t88rcucg1b7uk t14 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t14;
            void * t15 = gm_l0;
            void * t16 = GM_LD(void *, ((uint8_t *)t15));
            void * t17 = (void *)(((uint8_t *)t16) + 8);
            gm_t88rcucg1b7uk t18 = gm_l6;
            uint8_t t19 = gm_f_is_error_8k27gd1(t17, GM_CONV(gm_csguankko4lmhd, t18));
            if (t19) {
                gm_tkn42u7na3t81 t20;
                memset(&t20, 0, sizeof t20);
                gm_l7 = t20;
            } else {
                gm_t88rcucg1b7uk t21 = gm_l6;
                gm_tkn42u7na3t81 t22;
                GM_ST(uint8_t, (uint8_t *)&t22 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t22 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t22), t21);
                ((uint8_t *)&t22)[4] = 1;
                gm_l7 = t22;
            }
            gm_tkn42u7na3t81 t23 = gm_l7;
            F.ret = t23;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t24 = gm_l0;
    gm_tl874t2atnlh3 t25 = gm_l4;
    gm_b16_8 t26 = gm_l1;
    gm_tnpifv20irnph t27;
    GM_ST(gm_b16_8, ((uint8_t *)&t27 + 0), t26);
    gm_b16_8 t28 = gm_f_format_5lk0c41((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    gm_b0_1 t30 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t24, t25, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tkn42u7na3t81 t31;
    memset(&t31, 0, sizeof t31);
    F.ret = t31;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_intrinsic_usmsf3f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_intrinsic_usmsf3f F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* n */
    uint8_t gm_l5; /* in_prelude */
    gm_tjbmaq4d1oucg gm_l6; /* sig */
    void * gm_l8; /* v */
    gm_t88rcucg1b7uk gm_l9; /* t */
    gm_t88rcucg1b7uk gm_l11; /* bool_ty */
    void * gm_l12; /* v */
    uint8_t gm_l13; /* internal */
    GM_STACK_CHECK(&F, 5349u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    uint8_t gm_l14;
    gm_t33n0l69h606q gm_l15;
    void * gm_l16;
    gm_tkn42u7na3t81 gm_l17;
    void * gm_l18;
    void * gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    gm_t33n0l69h606q gm_l22;
    {
        uint8_t t73 = (uint8_t)(((((uint8_t *)a1) + 32))[16] != 0);
        if (t73) {
            gm_b16_8 t74 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 32));
            gm_l3 = t74;
        } else {
            gm_b16_8 t75 = gm_f_empty_slice_fa4sjvq();
            gm_l3 = t75;
        }
        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_l4 = t76;
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        void * t79 = GM_LD(void *, ((uint8_t *)t78));
        void * t80 = GM_LD(void *, (((uint8_t *)t79) + 200));
        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t79) + 200) + 8));
        void * t82 = gm_l0;
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 8));
        if ((uintptr_t)t83 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t83, t81, gm_srcruugaa9g5kd5, 9, 19);
        uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t80) + (uintptr_t)t83 * 184) + 112));
        gm_l5 = t84;
        {
            {
                uint8_t t85 = gm_l5;
                if (!t85) {
                    goto gm_lb2;
                }
                gm_b16_8 t86 = gm_l4;
                gm_b16_8 t87;
                GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sus2pjl36h2nd));
                GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(9));
                gm_b16_8 t88;
                GM_ST(void *, (uint8_t *)&t88, (void *)(gm_sd0rfmo1vm5au));
                GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(11));
                gm_b16_8 t89;
                GM_ST(void *, (uint8_t *)&t89, (void *)(gm_s6h791v5191sh));
                GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(10));
                gm_b16_8 t90;
                GM_ST(void *, (uint8_t *)&t90, (void *)(gm_smohsnbvmf059));
                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(9));
                gm_b16_8 t91;
                GM_ST(void *, (uint8_t *)&t91, (void *)(gm_slbnluika7poc));
                GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(10));
                gm_tud7oovfvnf43 t92;
                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t87);
                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 16), t88);
                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 32), t89);
                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 48), t90);
                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 64), t91);
                uint8_t t93 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t92) + 0, ((uint8_t *)&t86))) t93 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t92) + 16, ((uint8_t *)&t86))) t93 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t92) + 32, ((uint8_t *)&t86))) t93 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t92) + 48, ((uint8_t *)&t86))) t93 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t92) + 64, ((uint8_t *)&t86))) t93 = 1;
                uint8_t t94 = (uint8_t)(t93);
                if (!t94) {
                    goto gm_lb2;
                }
                void * t95 = gm_l0;
                gm_b16_8 t96 = gm_l4;
                gm_b16_8 t97 = gm_l3;
                gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
                gm_tl874t2atnlh3 t99 = gm_l2;
                void * t100 = gm_f_heap_intrinsic_rbu92n5((void *)NULL, cx, NULL, t95, t96, t98, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t100;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                uint8_t t101 = gm_l5;
                if (!t101) {
                    goto gm_lb4;
                }
                gm_b16_8 t102 = gm_l4;
                gm_b16_8 t103;
                GM_ST(void *, (uint8_t *)&t103, (void *)(gm_sqtojn396s09d));
                GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(10));
                uint8_t t104 = (gm_eq0iqiubfm7e(((uint8_t *)&t102), ((uint8_t *)&t103)));
                if (!t104) {
                    goto gm_lb4;
                }
                void * t105 = gm_l0;
                gm_b16_8 t106 = gm_l3;
                gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                gm_tl874t2atnlh3 t108 = gm_l2;
                void * t109 = gm_f_copy_intrinsic_927eg0q((void *)NULL, cx, NULL, t105, t107, t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t109;
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
        uint8_t t110 = gm_l5;
        if (t110) {
            gm_l14 = ((uint8_t)1);
        } else {
            void * t111 = gm_l0;
            void * t112 = GM_LD(void *, ((uint8_t *)t111));
            void * t113 = GM_LD(void *, ((uint8_t *)t112));
            void * t114 = GM_LD(void *, (((uint8_t *)t113) + 200));
            uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 200) + 8));
            void * t116 = gm_l0;
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)t116) + 8));
            if ((uintptr_t)t117 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t117, t115, gm_srcruugaa9g5kd5, 13, 22);
            uint8_t t118 = GM_LD(uint8_t, ((((uint8_t *)t114) + (uintptr_t)t117 * 184) + 113));
            gm_l14 = t118;
        }
    }
    {
        uint8_t t119 = gm_l14;
        if (t119) {
            {
                {
                    {
                        void * t120 = gm_l0;
                        void * t121 = GM_LD(void *, ((uint8_t *)t120));
                        void * t122 = (void *)(((uint8_t *)t121) + 8);
                        gm_b16_8 t123 = gm_l4;
                        gm_f_sys_sig_281pr5s((void *)&gm_l15, (void *)NULL, cx, NULL, t122, t123);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t124 = (uint8_t)((((uint8_t *)&gm_l15))[32] != 0);
                    if (!t124) {
                        goto gm_lb6;
                    }
                    {
                        memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l15), 32);
                    }
                    {
                        void * t125 = gm_l0;
                        gm_b16_8 t126 = gm_l4;
                        gm_b16_8 t127 = gm_l3;
                        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                        gm_tl874t2atnlh3 t129 = gm_l2;
                        void * t130 = gm_f_sys_intrinsic_abk2fag((void *)NULL, cx, NULL, t125, t126, &(*(gm_tjbmaq4d1oucg *)((uint8_t *)&gm_l6)), t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t130;
                        goto gm_fret;
                    }
                }
gm_lb6:;
            }
gm_lb5:;
        }
        {
            {
                {
                    {
                        {
                            gm_b16_8 t131 = gm_l4;
                            gm_b16_8 t132;
                            GM_ST(void *, (uint8_t *)&t132, (void *)(gm_saean4ms0g52k));
                            GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(7));
                            uint8_t t133 = (gm_eq0iqiubfm7e(((uint8_t *)&t131), ((uint8_t *)&t132)));
                            if (!t133) {
                                goto gm_lb10;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            gm_b16_8 t134 = gm_l4;
                            gm_b16_8 t135;
                            GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s197lbpp098pv));
                            GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(8));
                            uint8_t t136 = (gm_eq0iqiubfm7e(((uint8_t *)&t134), ((uint8_t *)&t135)));
                            if (!t136) {
                                goto gm_lb11;
                            }
                            goto gm_lb9;
                        }
gm_lb11:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    void * t137 = gm_l0;
                    gm_b16_8 t138 = gm_l4;
                    gm_b16_8 t139 = gm_l3;
                    gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                    gm_tl874t2atnlh3 t141 = gm_l2;
                    void * t142 = gm_f_layout_intrinsic_2fccc2b((void *)NULL, cx, NULL, t137, t138, t140, t141);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t142;
                    goto gm_fret;
                }
gm_lb8:;
                {
                    {
                        {
                            gm_b16_8 t143 = gm_l4;
                            gm_b16_8 t144;
                            GM_ST(void *, (uint8_t *)&t144, (void *)(gm_suqko6d4btmqa));
                            GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(9));
                            uint8_t t145 = (gm_eq0iqiubfm7e(((uint8_t *)&t143), ((uint8_t *)&t144)));
                            if (!t145) {
                                goto gm_lb14;
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_b16_8 t146 = gm_l4;
                            gm_b16_8 t147;
                            GM_ST(void *, (uint8_t *)&t147, (void *)(gm_s8vr59fbqtsbn));
                            GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(9));
                            uint8_t t148 = (gm_eq0iqiubfm7e(((uint8_t *)&t146), ((uint8_t *)&t147)));
                            if (!t148) {
                                goto gm_lb15;
                            }
                            goto gm_lb13;
                        }
gm_lb15:;
                        goto gm_lb12;
                    }
gm_lb13:;
                    void * t149 = gm_l0;
                    gm_b16_8 t150 = gm_l4;
                    gm_b16_8 t151 = gm_l3;
                    gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
                    gm_tl874t2atnlh3 t153 = gm_l2;
                    void * t154 = gm_f_limit_intrinsic_iv84b1j((void *)NULL, cx, NULL, t149, t150, t152, t153);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t154;
                    goto gm_fret;
                }
gm_lb12:;
                {
                    gm_b16_8 t155 = gm_l4;
                    gm_b16_8 t156;
                    GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sa9e77lq9q04p));
                    GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(15));
                    uint8_t t157 = (gm_eq0iqiubfm7e(((uint8_t *)&t155), ((uint8_t *)&t156)));
                    if (!t157) {
                        goto gm_lb16;
                    }
                    void * t158 = gm_l0;
                    gm_tl874t2atnlh3 t159 = gm_l2;
                    gm_b16_8 t160;
                    GM_ST(void *, (uint8_t *)&t160, (void *)(gm_s511vp5vjnnnk));
                    GM_ST(uintptr_t, (uint8_t *)&t160 + 8, (uintptr_t)(67));
                    gm_b0_1 t161 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t158, t159, t160);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t162 = gm_l0;
                    void * t163 = GM_LD(void *, ((uint8_t *)t162));
                    gm_tl874t2atnlh3 t164 = gm_l2;
                    void * t165 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t163, t164);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t165;
                    goto gm_fret;
                }
gm_lb16:;
                {
                    gm_b16_8 t166 = gm_l4;
                    gm_b16_8 t167;
                    GM_ST(void *, (uint8_t *)&t167, (void *)(gm_s2j1m46v0uc4p));
                    GM_ST(uintptr_t, (uint8_t *)&t167 + 8, (uintptr_t)(9));
                    uint8_t t168 = (gm_eq0iqiubfm7e(((uint8_t *)&t166), ((uint8_t *)&t167)));
                    if (!t168) {
                        goto gm_lb17;
                    }
                    {
                        {
                            uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint8_t t170 = ((t169 == ((uint64_t)1ULL)));
                            if (!t170) {
                                goto gm_lb19;
                            }
                            {
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t172, gm_srcruugaa9g5kd5, 26, 52);
                                uint8_t t173 = GM_LD(uint8_t, ((((uint8_t *)t171) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                                uint8_t t174 = (uint8_t)(t173 == ((uint8_t)0ULL));
                                if (!t174) {
                                    goto gm_lb19;
                                }
                                memmove(((uint8_t *)&F.l7), ((((uint8_t *)t171) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                            }
                            void * t175 = gm_l0;
                            void * t176 = (void *)((uint8_t *)&F.l7);
                            gm_tkn42u7na3t81 t177;
                            memset(&t177, 0, sizeof t177);
                            void * t178 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t175, t176, t177);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = t178;
                            {
                                void * t179 = gm_l8;
                                gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t179));
                                void * t181 = gm_l8;
                                gm_t8588ma2cr9d7 t182;
                                GM_ST(uint8_t, (uint8_t *)&t182 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t182 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t182 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t182 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)36ULL));
                                gm_b16_8 t183 = gm_f_one_expr_q6kn0hn((void *)NULL, cx, NULL, t181);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t9q8lhljes74c t184;
                                GM_ST(uint32_t, (uint8_t *)&t184 + 12, 0);
                                GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t184 + 0), t182);
                                GM_ST(gm_b16_8, ((uint8_t *)&t184 + 16), t183);
                                gm_tl874t2atnlh3 t185 = gm_l2;
                                gm_tmun1frmr8p8u t186;
                                GM_ST(uint8_t, (uint8_t *)&t186 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t186 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t186 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t186 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t186 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t186 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)32ULL));
                                GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t186 + 8), t184);
                                void * t187 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t180, &t186, t185);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t187;
                                goto gm_fret;
                            }
                        }
gm_lb19:;
                    }
gm_lb18:;
                    void * t188 = gm_l0;
                    gm_tl874t2atnlh3 t189 = gm_l2;
                    gm_b16_8 t190;
                    GM_ST(void *, (uint8_t *)&t190, (void *)(gm_s8oln6mi5b5qr));
                    GM_ST(uintptr_t, (uint8_t *)&t190 + 8, (uintptr_t)(45));
                    gm_b0_1 t191 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t188, t189, t190);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t192 = gm_l0;
                    void * t193 = GM_LD(void *, ((uint8_t *)t192));
                    gm_tl874t2atnlh3 t194 = gm_l2;
                    void * t195 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t193, t194);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t195;
                    goto gm_fret;
                }
gm_lb17:;
            }
            {
                {
                    {
                        {
                            gm_b16_8 t196 = gm_l4;
                            gm_b16_8 t197;
                            GM_ST(void *, (uint8_t *)&t197, (void *)(gm_s398novfl4jrd));
                            GM_ST(uintptr_t, (uint8_t *)&t197 + 8, (uintptr_t)(4));
                            uint8_t t198 = (gm_eq0iqiubfm7e(((uint8_t *)&t196), ((uint8_t *)&t197)));
                            if (!t198) {
                                goto gm_lb22;
                            }
                            goto gm_lb21;
                        }
gm_lb22:;
                        {
                            gm_b16_8 t199 = gm_l4;
                            gm_b16_8 t200;
                            GM_ST(void *, (uint8_t *)&t200, (void *)(gm_sasg9nroe4gk1));
                            GM_ST(uintptr_t, (uint8_t *)&t200 + 8, (uintptr_t)(3));
                            uint8_t t201 = (gm_eq0iqiubfm7e(((uint8_t *)&t199), ((uint8_t *)&t200)));
                            if (!t201) {
                                goto gm_lb23;
                            }
                            goto gm_lb21;
                        }
gm_lb23:;
                        {
                            gm_b16_8 t202 = gm_l4;
                            gm_b16_8 t203;
                            GM_ST(void *, (uint8_t *)&t203, (void *)(gm_sm1kt2tr7m23b));
                            GM_ST(uintptr_t, (uint8_t *)&t203 + 8, (uintptr_t)(3));
                            uint8_t t204 = (gm_eq0iqiubfm7e(((uint8_t *)&t202), ((uint8_t *)&t203)));
                            if (!t204) {
                                goto gm_lb24;
                            }
                            goto gm_lb21;
                        }
gm_lb24:;
                        {
                            gm_b16_8 t205 = gm_l4;
                            gm_b16_8 t206;
                            GM_ST(void *, (uint8_t *)&t206, (void *)(gm_s1mud7cvvuuon));
                            GM_ST(uintptr_t, (uint8_t *)&t206 + 8, (uintptr_t)(3));
                            uint8_t t207 = (gm_eq0iqiubfm7e(((uint8_t *)&t205), ((uint8_t *)&t206)));
                            if (!t207) {
                                goto gm_lb25;
                            }
                            goto gm_lb21;
                        }
gm_lb25:;
                        {
                            gm_b16_8 t208 = gm_l4;
                            gm_b16_8 t209;
                            GM_ST(void *, (uint8_t *)&t209, (void *)(gm_srk226j8lb4rq));
                            GM_ST(uintptr_t, (uint8_t *)&t209 + 8, (uintptr_t)(8));
                            uint8_t t210 = (gm_eq0iqiubfm7e(((uint8_t *)&t208), ((uint8_t *)&t209)));
                            if (!t210) {
                                goto gm_lb26;
                            }
                            goto gm_lb21;
                        }
gm_lb26:;
                        {
                            gm_b16_8 t211 = gm_l4;
                            gm_b16_8 t212;
                            GM_ST(void *, (uint8_t *)&t212, (void *)(gm_st4r3sao0kja5));
                            GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(5));
                            uint8_t t213 = (gm_eq0iqiubfm7e(((uint8_t *)&t211), ((uint8_t *)&t212)));
                            if (!t213) {
                                goto gm_lb27;
                            }
                            goto gm_lb21;
                        }
gm_lb27:;
                        {
                            gm_b16_8 t214 = gm_l4;
                            gm_b16_8 t215;
                            GM_ST(void *, (uint8_t *)&t215, (void *)(gm_skgcaidqnnhjr));
                            GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(10));
                            uint8_t t216 = (gm_eq0iqiubfm7e(((uint8_t *)&t214), ((uint8_t *)&t215)));
                            if (!t216) {
                                goto gm_lb28;
                            }
                            goto gm_lb21;
                        }
gm_lb28:;
                        {
                            gm_b16_8 t217 = gm_l4;
                            gm_b16_8 t218;
                            GM_ST(void *, (uint8_t *)&t218, (void *)(gm_skj7cpsc7j6g9));
                            GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(4));
                            uint8_t t219 = (gm_eq0iqiubfm7e(((uint8_t *)&t217), ((uint8_t *)&t218)));
                            if (!t219) {
                                goto gm_lb29;
                            }
                            goto gm_lb21;
                        }
gm_lb29:;
                        {
                            gm_b16_8 t220 = gm_l4;
                            gm_b16_8 t221;
                            GM_ST(void *, (uint8_t *)&t221, (void *)(gm_sd2iiq8cuaks3));
                            GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(4));
                            uint8_t t222 = (gm_eq0iqiubfm7e(((uint8_t *)&t220), ((uint8_t *)&t221)));
                            if (!t222) {
                                goto gm_lb30;
                            }
                            goto gm_lb21;
                        }
gm_lb30:;
                        goto gm_lb20;
                    }
gm_lb21:;
                    void * t223 = gm_l0;
                    gm_b16_8 t224 = gm_l4;
                    gm_b16_8 t225 = gm_l3;
                    gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                    gm_tl874t2atnlh3 t227 = gm_l2;
                    void * t228 = gm_f_numeric_intrinsic_35ku5ld((void *)NULL, cx, NULL, t223, t224, t226, t227);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t228;
                    goto gm_fret;
                }
gm_lb20:;
            }
            {
                {
                    gm_b16_8 t229 = gm_l4;
                    gm_b16_8 t230;
                    GM_ST(void *, (uint8_t *)&t230, (void *)(gm_s6qihcjfe8481));
                    GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(9));
                    uint8_t t231 = (gm_eq0iqiubfm7e(((uint8_t *)&t229), ((uint8_t *)&t230)));
                    if (!t231) {
                        goto gm_lb31;
                    }
                    void * t232 = gm_l0;
                    gm_b16_8 t233 = gm_l4;
                    gm_b16_8 t234 = gm_l3;
                    gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)&t234));
                    gm_tl874t2atnlh3 t236 = gm_l2;
                    gm_tkn42u7na3t81 t237 = gm_f_intrinsic_type_arg_r5v6eil((void *)NULL, cx, NULL, t232, t233, t235, ((uint64_t)0ULL), t236);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t237;
                    uint8_t t238 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
                    if (t238) {
                        gm_t88rcucg1b7uk t239 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                        gm_l9 = t239;
                    } else {
                        void * t240 = gm_l0;
                        void * t241 = GM_LD(void *, ((uint8_t *)t240));
                        gm_tl874t2atnlh3 t242 = gm_l2;
                        void * t243 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t241, t242);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t243;
                        goto gm_fret;
                    }
                    void * t244 = gm_l0;
                    void * t245 = GM_LD(void *, ((uint8_t *)t244));
                    void * t246 = (void *)(((uint8_t *)t245) + 8);
                    gm_t88rcucg1b7uk t247 = gm_l9;
                    uint8_t t248 = gm_f_has_param_u9t0efs(t246, GM_CONV(gm_csguankko4lmhd, t247));
                    if (t248) {
                        void * t249 = gm_l0;
                        void * t250 = GM_LD(void *, ((uint8_t *)t249));
                        void * t251 = (void *)(((uint8_t *)t250) + 8);
                        gm_t88rcucg1b7uk t252 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t251);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t253 = gm_l9;
                        gm_tl874t2atnlh3 t254 = gm_l2;
                        gm_tmun1frmr8p8u t255;
                        memset(&t255, 0, sizeof t255);
                        GM_ST(uint8_t, ((uint8_t *)&t255 + 0), ((uint8_t)11ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t255 + 8), t253);
                        void * t256 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t252, &t255, t254);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t256;
                        goto gm_fret;
                    }
                    void * t257 = gm_l0;
                    void * t258 = GM_LD(void *, ((uint8_t *)t257));
                    void * t259 = (void *)(((uint8_t *)t258) + 8);
                    gm_t88rcucg1b7uk t260 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t259);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t261 = gm_l0;
                    gm_t88rcucg1b7uk t262 = gm_l9;
                    gm_b16_8 t263 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t261, t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t264 = gm_l2;
                    gm_tmun1frmr8p8u t265;
                    memset(&t265, 0, sizeof t265);
                    GM_ST(uint8_t, ((uint8_t *)&t265 + 0), ((uint8_t)4ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t265 + 8), t263);
                    void * t266 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t260, &t265, t264);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t266;
                    goto gm_fret;
                }
gm_lb31:;
                {
                    {
                        {
                            gm_b16_8 t267 = gm_l4;
                            gm_b16_8 t268;
                            GM_ST(void *, (uint8_t *)&t268, (void *)(gm_sr9uf1l734d81));
                            GM_ST(uintptr_t, (uint8_t *)&t268 + 8, (uintptr_t)(11));
                            uint8_t t269 = (gm_eq0iqiubfm7e(((uint8_t *)&t267), ((uint8_t *)&t268)));
                            if (!t269) {
                                goto gm_lb34;
                            }
                            goto gm_lb33;
                        }
gm_lb34:;
                        {
                            gm_b16_8 t270 = gm_l4;
                            gm_b16_8 t271;
                            GM_ST(void *, (uint8_t *)&t271, (void *)(gm_s49hc37hqf8v6));
                            GM_ST(uintptr_t, (uint8_t *)&t271 + 8, (uintptr_t)(12));
                            uint8_t t272 = (gm_eq0iqiubfm7e(((uint8_t *)&t270), ((uint8_t *)&t271)));
                            if (!t272) {
                                goto gm_lb35;
                            }
                            goto gm_lb33;
                        }
gm_lb35:;
                        {
                            gm_b16_8 t273 = gm_l4;
                            gm_b16_8 t274;
                            GM_ST(void *, (uint8_t *)&t274, (void *)(gm_su58q188fvc2a));
                            GM_ST(uintptr_t, (uint8_t *)&t274 + 8, (uintptr_t)(11));
                            uint8_t t275 = (gm_eq0iqiubfm7e(((uint8_t *)&t273), ((uint8_t *)&t274)));
                            if (!t275) {
                                goto gm_lb36;
                            }
                            goto gm_lb33;
                        }
gm_lb36:;
                        {
                            gm_b16_8 t276 = gm_l4;
                            gm_b16_8 t277;
                            GM_ST(void *, (uint8_t *)&t277, (void *)(gm_sgh4cf979ohjn));
                            GM_ST(uintptr_t, (uint8_t *)&t277 + 8, (uintptr_t)(10));
                            uint8_t t278 = (gm_eq0iqiubfm7e(((uint8_t *)&t276), ((uint8_t *)&t277)));
                            if (!t278) {
                                goto gm_lb37;
                            }
                            goto gm_lb33;
                        }
gm_lb37:;
                        {
                            gm_b16_8 t279 = gm_l4;
                            gm_b16_8 t280;
                            GM_ST(void *, (uint8_t *)&t280, (void *)(gm_s719fakvceli5));
                            GM_ST(uintptr_t, (uint8_t *)&t280 + 8, (uintptr_t)(10));
                            uint8_t t281 = (gm_eq0iqiubfm7e(((uint8_t *)&t279), ((uint8_t *)&t280)));
                            if (!t281) {
                                goto gm_lb38;
                            }
                            goto gm_lb33;
                        }
gm_lb38:;
                        {
                            gm_b16_8 t282 = gm_l4;
                            gm_b16_8 t283;
                            GM_ST(void *, (uint8_t *)&t283, (void *)(gm_so28toh6qcgon));
                            GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(10));
                            uint8_t t284 = (gm_eq0iqiubfm7e(((uint8_t *)&t282), ((uint8_t *)&t283)));
                            if (!t284) {
                                goto gm_lb39;
                            }
                            goto gm_lb33;
                        }
gm_lb39:;
                        {
                            gm_b16_8 t285 = gm_l4;
                            gm_b16_8 t286;
                            GM_ST(void *, (uint8_t *)&t286, (void *)(gm_skpepkrdit47b));
                            GM_ST(uintptr_t, (uint8_t *)&t286 + 8, (uintptr_t)(10));
                            uint8_t t287 = (gm_eq0iqiubfm7e(((uint8_t *)&t285), ((uint8_t *)&t286)));
                            if (!t287) {
                                goto gm_lb40;
                            }
                            goto gm_lb33;
                        }
gm_lb40:;
                        {
                            gm_b16_8 t288 = gm_l4;
                            gm_b16_8 t289;
                            GM_ST(void *, (uint8_t *)&t289, (void *)(gm_sb7lq2a8rdpq3));
                            GM_ST(uintptr_t, (uint8_t *)&t289 + 8, (uintptr_t)(9));
                            uint8_t t290 = (gm_eq0iqiubfm7e(((uint8_t *)&t288), ((uint8_t *)&t289)));
                            if (!t290) {
                                goto gm_lb41;
                            }
                            goto gm_lb33;
                        }
gm_lb41:;
                        {
                            gm_b16_8 t291 = gm_l4;
                            gm_b16_8 t292;
                            GM_ST(void *, (uint8_t *)&t292, (void *)(gm_sr8de1o4do8v1));
                            GM_ST(uintptr_t, (uint8_t *)&t292 + 8, (uintptr_t)(10));
                            uint8_t t293 = (gm_eq0iqiubfm7e(((uint8_t *)&t291), ((uint8_t *)&t292)));
                            if (!t293) {
                                goto gm_lb42;
                            }
                            goto gm_lb33;
                        }
gm_lb42:;
                        {
                            gm_b16_8 t294 = gm_l4;
                            gm_b16_8 t295;
                            GM_ST(void *, (uint8_t *)&t295, (void *)(gm_sda02md5lagkh));
                            GM_ST(uintptr_t, (uint8_t *)&t295 + 8, (uintptr_t)(10));
                            uint8_t t296 = (gm_eq0iqiubfm7e(((uint8_t *)&t294), ((uint8_t *)&t295)));
                            if (!t296) {
                                goto gm_lb43;
                            }
                            goto gm_lb33;
                        }
gm_lb43:;
                        {
                            gm_b16_8 t297 = gm_l4;
                            gm_b16_8 t298;
                            GM_ST(void *, (uint8_t *)&t298, (void *)(gm_s6dmfj45vc0q0));
                            GM_ST(uintptr_t, (uint8_t *)&t298 + 8, (uintptr_t)(10));
                            uint8_t t299 = (gm_eq0iqiubfm7e(((uint8_t *)&t297), ((uint8_t *)&t298)));
                            if (!t299) {
                                goto gm_lb44;
                            }
                            goto gm_lb33;
                        }
gm_lb44:;
                        {
                            gm_b16_8 t300 = gm_l4;
                            gm_b16_8 t301;
                            GM_ST(void *, (uint8_t *)&t301, (void *)(gm_sdd9sds4mgn8p));
                            GM_ST(uintptr_t, (uint8_t *)&t301 + 8, (uintptr_t)(5));
                            uint8_t t302 = (gm_eq0iqiubfm7e(((uint8_t *)&t300), ((uint8_t *)&t301)));
                            if (!t302) {
                                goto gm_lb45;
                            }
                            goto gm_lb33;
                        }
gm_lb45:;
                        {
                            gm_b16_8 t303 = gm_l4;
                            gm_b16_8 t304;
                            GM_ST(void *, (uint8_t *)&t304, (void *)(gm_skmr2rgcse4gr));
                            GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(13));
                            uint8_t t305 = (gm_eq0iqiubfm7e(((uint8_t *)&t303), ((uint8_t *)&t304)));
                            if (!t305) {
                                goto gm_lb46;
                            }
                            goto gm_lb33;
                        }
gm_lb46:;
                        {
                            gm_b16_8 t306 = gm_l4;
                            gm_b16_8 t307;
                            GM_ST(void *, (uint8_t *)&t307, (void *)(gm_s9cb55ipdnrli));
                            GM_ST(uintptr_t, (uint8_t *)&t307 + 8, (uintptr_t)(14));
                            uint8_t t308 = (gm_eq0iqiubfm7e(((uint8_t *)&t306), ((uint8_t *)&t307)));
                            if (!t308) {
                                goto gm_lb47;
                            }
                            goto gm_lb33;
                        }
gm_lb47:;
                        goto gm_lb32;
                    }
gm_lb33:;
                    void * t309 = gm_l0;
                    gm_b16_8 t310 = gm_l4;
                    gm_b16_8 t311 = gm_l3;
                    gm_b16_8 t312 = GM_LD(gm_b16_8, ((uint8_t *)&t311));
                    gm_tl874t2atnlh3 t313 = gm_l2;
                    void * t314 = gm_f_atomic_intrinsic_3043q6b((void *)NULL, cx, NULL, t309, t310, t312, t313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t314;
                    goto gm_fret;
                }
gm_lb32:;
            }
            {
                {
                    gm_b16_8 t315 = gm_l4;
                    gm_b16_8 t316;
                    GM_ST(void *, (uint8_t *)&t316, (void *)(gm_s0tfhmgv1pal7));
                    GM_ST(uintptr_t, (uint8_t *)&t316 + 8, (uintptr_t)(8));
                    uint8_t t317 = (gm_eq0iqiubfm7e(((uint8_t *)&t315), ((uint8_t *)&t316)));
                    if (!t317) {
                        goto gm_lb48;
                    }
                    void * t318 = gm_l0;
                    gm_tl874t2atnlh3 t319 = gm_l2;
                    void * t320 = gm_f_source_location_nc1oola((void *)NULL, cx, NULL, t318, t319);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t320;
                    goto gm_fret;
                }
gm_lb48:;
                {
                    gm_b16_8 t321 = gm_l4;
                    gm_b16_8 t322;
                    GM_ST(void *, (uint8_t *)&t322, (void *)(gm_s52ntohgadejq));
                    GM_ST(uintptr_t, (uint8_t *)&t322 + 8, (uintptr_t)(11));
                    uint8_t t323 = (gm_eq0iqiubfm7e(((uint8_t *)&t321), ((uint8_t *)&t322)));
                    if (!t323) {
                        goto gm_lb49;
                    }
                    {
                        void * t324 = gm_l0;
                        void * t325 = GM_LD(void *, ((uint8_t *)t324));
                        void * t326 = (void *)(((uint8_t *)t325) + 8);
                        gm_t88rcucg1b7uk t327 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t326);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t8588ma2cr9d7 t328;
                        GM_ST(uint8_t, (uint8_t *)&t328 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t328 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t328 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t328 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)67ULL));
                        gm_b16_8 t329 = gm_f_empty_slice_g3tddrb_2();
                        gm_t9q8lhljes74c t330;
                        GM_ST(uint32_t, (uint8_t *)&t330 + 12, 0);
                        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t330 + 0), t328);
                        GM_ST(gm_b16_8, ((uint8_t *)&t330 + 16), t329);
                        gm_tl874t2atnlh3 t331 = gm_l2;
                        gm_tmun1frmr8p8u t332;
                        GM_ST(uint8_t, (uint8_t *)&t332 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t332 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t332 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t332 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t332 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t332 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t332 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t332 + 8), t330);
                        void * t333 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t327, &t332, t331);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t333;
                        goto gm_fret;
                    }
                }
gm_lb49:;
                {
                    {
                        {
                            gm_b16_8 t334 = gm_l4;
                            gm_b16_8 t335;
                            GM_ST(void *, (uint8_t *)&t335, (void *)(gm_s3bli9pbcj81a));
                            GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(11));
                            uint8_t t336 = (gm_eq0iqiubfm7e(((uint8_t *)&t334), ((uint8_t *)&t335)));
                            if (!t336) {
                                goto gm_lb52;
                            }
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            gm_b16_8 t337 = gm_l4;
                            gm_b16_8 t338;
                            GM_ST(void *, (uint8_t *)&t338, (void *)(gm_sgo9an2jqt4mr));
                            GM_ST(uintptr_t, (uint8_t *)&t338 + 8, (uintptr_t)(12));
                            uint8_t t339 = (gm_eq0iqiubfm7e(((uint8_t *)&t337), ((uint8_t *)&t338)));
                            if (!t339) {
                                goto gm_lb53;
                            }
                            goto gm_lb51;
                        }
gm_lb53:;
                        goto gm_lb50;
                    }
gm_lb51:;
                    {
                        {
                            uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint8_t t341 = ((t340 == ((uint64_t)1ULL)));
                            if (!t341) {
                                goto gm_lb55;
                            }
                            void * t342 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t343, gm_srcruugaa9g5kd5, 44, 52);
                            uint8_t t344 = GM_LD(uint8_t, ((((uint8_t *)t342) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                            uint8_t t345 = (uint8_t)(t344 == ((uint8_t)0ULL));
                            if (!t345) {
                                goto gm_lb55;
                            }
                            memmove(((uint8_t *)&F.l10), ((((uint8_t *)t342) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                            void * t346 = gm_l0;
                            void * t347 = GM_LD(void *, ((uint8_t *)t346));
                            void * t348 = (void *)(((uint8_t *)t347) + 8);
                            gm_t88rcucg1b7uk t349 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t348);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l11 = t349;
                            void * t350 = gm_l0;
                            void * t351 = (void *)((uint8_t *)&F.l10);
                            gm_t88rcucg1b7uk t352 = gm_l11;
                            gm_tkn42u7na3t81 t353;
                            GM_ST(uint8_t, (uint8_t *)&t353 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t353 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t353), t352);
                            ((uint8_t *)&t353)[4] = 1;
                            void * t354 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t350, t351, t353);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l12 = t354;
                            void * t355 = gm_l0;
                            void * t356 = gm_l12;
                            gm_t88rcucg1b7uk t357 = gm_l11;
                            void * t358 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t355, t356, t357);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t358;
                            goto gm_fret;
                        }
gm_lb55:;
                    }
gm_lb54:;
                    void * t359 = gm_l0;
                    gm_tl874t2atnlh3 t360 = gm_l2;
                    gm_b16_8 t361 = gm_l4;
                    gm_tnpifv20irnph t362;
                    GM_ST(gm_b16_8, ((uint8_t *)&t362 + 0), t361);
                    gm_b16_8 t363 = gm_f_format_etfk1pg((void *)NULL, cx, NULL, t362);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&t363));
                    gm_b0_1 t365 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t359, t360, t364);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t366 = gm_l0;
                    void * t367 = GM_LD(void *, ((uint8_t *)t366));
                    gm_tl874t2atnlh3 t368 = gm_l2;
                    void * t369 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t367, t368);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t369;
                    goto gm_fret;
                }
gm_lb50:;
            }
            {
                {
                    gm_b16_8 t370 = gm_l4;
                    gm_b16_8 t371;
                    GM_ST(void *, (uint8_t *)&t371, (void *)(gm_snikjq3vkoue5));
                    GM_ST(uintptr_t, (uint8_t *)&t371 + 8, (uintptr_t)(13));
                    uint8_t t372 = (gm_eq0iqiubfm7e(((uint8_t *)&t370), ((uint8_t *)&t371)));
                    if (!t372) {
                        goto gm_lb56;
                    }
                    void * t373 = gm_l0;
                    void * t374 = GM_LD(void *, ((uint8_t *)t373));
                    void * t375 = gm_l0;
                    uint64_t t376 = GM_LD(uint64_t, (((uint8_t *)t375) + 8));
                    gm_b16_8 t377 = gm_l3;
                    gm_b16_8 t378 = GM_LD(gm_b16_8, ((uint8_t *)&t377));
                    gm_tl874t2atnlh3 t379 = gm_l2;
                    void * t380 = gm_f_static_assert_k8dt551((void *)NULL, cx, NULL, t374, t376, t378, t379);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t380;
                    uint8_t t381 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                    if (t381) {
                        void * t382 = GM_LD(void *, ((uint8_t *)&gm_l19));
                        gm_l18 = t382;
                    } else {
                        void * t383 = gm_l0;
                        void * t384 = GM_LD(void *, ((uint8_t *)t383));
                        gm_tl874t2atnlh3 t385 = gm_l2;
                        void * t386 = gm_f_unit_ohk62mc((void *)NULL, cx, NULL, t384, t385);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l18 = t386;
                    }
                    void * t387 = gm_l18;
                    F.ret = t387;
                    goto gm_fret;
                }
gm_lb56:;
                {
                    gm_b16_8 t388 = gm_l4;
                    gm_b16_8 t389;
                    GM_ST(void *, (uint8_t *)&t389, (void *)(gm_sisvmc7d4huip));
                    GM_ST(uintptr_t, (uint8_t *)&t389 + 8, (uintptr_t)(13));
                    uint8_t t390 = (gm_eq0iqiubfm7e(((uint8_t *)&t388), ((uint8_t *)&t389)));
                    if (!t390) {
                        goto gm_lb57;
                    }
                    void * t391 = gm_l0;
                    void * t392 = GM_LD(void *, ((uint8_t *)t391));
                    void * t393 = gm_l0;
                    uint64_t t394 = GM_LD(uint64_t, (((uint8_t *)t393) + 8));
                    gm_b16_8 t395 = gm_l3;
                    gm_b16_8 t396 = GM_LD(gm_b16_8, ((uint8_t *)&t395));
                    gm_tl874t2atnlh3 t397 = gm_l2;
                    gm_b0_1 t398 = gm_f_compile_error_qlau792((void *)NULL, cx, NULL, t392, t394, t396, t397);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t399 = gm_l0;
                    void * t400 = GM_LD(void *, ((uint8_t *)t399));
                    gm_tl874t2atnlh3 t401 = gm_l2;
                    void * t402 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t400, t401);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t402;
                    goto gm_fret;
                }
gm_lb57:;
                {
                    gm_b16_8 t403 = gm_l4;
                    gm_b16_8 t404;
                    GM_ST(void *, (uint8_t *)&t404, (void *)(gm_s520nu4qcaerc));
                    GM_ST(uintptr_t, (uint8_t *)&t404 + 8, (uintptr_t)(5));
                    uint8_t t405 = (gm_eq0iqiubfm7e(((uint8_t *)&t403), ((uint8_t *)&t404)));
                    if (!t405) {
                        goto gm_lb58;
                    }
                    void * t406 = gm_l0;
                    gm_b16_8 t407 = gm_l3;
                    gm_b16_8 t408 = GM_LD(gm_b16_8, ((uint8_t *)&t407));
                    gm_tl874t2atnlh3 t409 = gm_l2;
                    void * t410 = gm_f_fiber_intrinsic_os7v2ur((void *)NULL, cx, NULL, t406, t408, t409);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t410;
                    goto gm_fret;
                }
gm_lb58:;
                {
                    gm_b16_8 t411 = gm_l4;
                    gm_b16_8 t412;
                    GM_ST(void *, (uint8_t *)&t412, (void *)(gm_sh7j5igqqg1id));
                    GM_ST(uintptr_t, (uint8_t *)&t412 + 8, (uintptr_t)(9));
                    uint8_t t413 = (gm_eq0iqiubfm7e(((uint8_t *)&t411), ((uint8_t *)&t412)));
                    if (!t413) {
                        goto gm_lb59;
                    }
                    {
                        void * t414 = gm_l0;
                        void * t415 = GM_LD(void *, ((uint8_t *)t414));
                        void * t416 = (void *)(((uint8_t *)t415) + 8);
                        gm_t88rcucg1b7uk t417 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t416);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbci5ospk5nnn t418;
                        gm_f_from_u64_ud13q5v((void *)&t418, (void *)NULL, cx, NULL, ((uint64_t)16384ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t419 = gm_l2;
                        gm_tmun1frmr8p8u t420;
                        GM_ST(uint8_t, (uint8_t *)&t420 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t420 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t420 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t420 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t420 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t420 + 8), t418);
                        void * t421 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t417, &t420, t419);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t421;
                        goto gm_fret;
                    }
                }
gm_lb59:;
            }
            {
                {
                    gm_b16_8 t422 = gm_l4;
                    gm_b16_8 t423;
                    GM_ST(void *, (uint8_t *)&t423, (void *)(gm_sfht1gt5dn60n));
                    GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(10));
                    uint8_t t424 = (gm_eq0iqiubfm7e(((uint8_t *)&t422), ((uint8_t *)&t423)));
                    if (!t424) {
                        goto gm_lb60;
                    }
                    void * t425 = gm_l0;
                    gm_b16_8 t426 = gm_l3;
                    gm_b16_8 t427 = GM_LD(gm_b16_8, ((uint8_t *)&t426));
                    gm_tl874t2atnlh3 t428 = gm_l2;
                    void * t429 = gm_f_stack_size_intrinsic_vvuksus((void *)NULL, cx, NULL, t425, t427, t428);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t429;
                    goto gm_fret;
                }
gm_lb60:;
                {
                    gm_b16_8 t430 = gm_l4;
                    gm_b16_8 t431;
                    GM_ST(void *, (uint8_t *)&t431, (void *)(gm_shcmihp6nmad0));
                    GM_ST(uintptr_t, (uint8_t *)&t431 + 8, (uintptr_t)(9));
                    uint8_t t432 = (gm_eq0iqiubfm7e(((uint8_t *)&t430), ((uint8_t *)&t431)));
                    if (!t432) {
                        goto gm_lb61;
                    }
                    void * t433 = gm_l0;
                    gm_b16_8 t434 = gm_l4;
                    gm_b16_8 t435 = gm_l3;
                    gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&t435));
                    gm_tl874t2atnlh3 t437 = gm_l2;
                    void * t438 = gm_f_offset_of_intrinsic_un7ah9l((void *)NULL, cx, NULL, t433, t434, t436, t437);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t438;
                    goto gm_fret;
                }
gm_lb61:;
                {
                    gm_b16_8 t439 = gm_l4;
                    gm_b16_8 t440;
                    GM_ST(void *, (uint8_t *)&t440, (void *)(gm_spiad2tkfoc9s));
                    GM_ST(uintptr_t, (uint8_t *)&t440 + 8, (uintptr_t)(3));
                    uint8_t t441 = (gm_eq0iqiubfm7e(((uint8_t *)&t439), ((uint8_t *)&t440)));
                    if (!t441) {
                        goto gm_lb62;
                    }
                    void * t442 = gm_l0;
                    gm_b16_8 t443 = gm_l3;
                    gm_b16_8 t444 = GM_LD(gm_b16_8, ((uint8_t *)&t443));
                    gm_tl874t2atnlh3 t445 = gm_l2;
                    void * t446 = gm_f_asm_intrinsic_k1iq647((void *)NULL, cx, NULL, t442, t444, t445);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t446;
                    goto gm_fret;
                }
gm_lb62:;
                {
                    gm_b16_8 t447 = gm_l4;
                    gm_b16_8 t448;
                    GM_ST(void *, (uint8_t *)&t448, (void *)(gm_sm7hp6cgh4jle));
                    GM_ST(uintptr_t, (uint8_t *)&t448 + 8, (uintptr_t)(5));
                    uint8_t t449 = (gm_eq0iqiubfm7e(((uint8_t *)&t447), ((uint8_t *)&t448)));
                    if (!t449) {
                        goto gm_lb63;
                    }
                    void * t450 = gm_l0;
                    gm_b16_8 t451 = gm_l3;
                    gm_b16_8 t452 = GM_LD(gm_b16_8, ((uint8_t *)&t451));
                    gm_tl874t2atnlh3 t453 = gm_l2;
                    void * t454 = gm_f_write_intrinsic_7k2toqe((void *)NULL, cx, NULL, t450, t452, t453);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t454;
                    goto gm_fret;
                }
gm_lb63:;
                {
                    gm_b16_8 t455 = gm_l4;
                    gm_b16_8 t456;
                    GM_ST(void *, (uint8_t *)&t456, (void *)(gm_s9iu5gsqog7uc));
                    GM_ST(uintptr_t, (uint8_t *)&t456 + 8, (uintptr_t)(4));
                    uint8_t t457 = (gm_eq0iqiubfm7e(((uint8_t *)&t455), ((uint8_t *)&t456)));
                    if (!t457) {
                        goto gm_lb64;
                    }
                    void * t458 = gm_l0;
                    gm_b16_8 t459 = gm_l3;
                    gm_b16_8 t460 = GM_LD(gm_b16_8, ((uint8_t *)&t459));
                    gm_tl874t2atnlh3 t461 = gm_l2;
                    void * t462 = gm_f_hash_intrinsic_ondgght((void *)NULL, cx, NULL, t458, t460, t461);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t462;
                    goto gm_fret;
                }
gm_lb64:;
                {
                    gm_b16_8 t463 = gm_l4;
                    gm_b16_8 t464;
                    GM_ST(void *, (uint8_t *)&t464, (void *)(gm_s3lovgpoph0mh));
                    GM_ST(uintptr_t, (uint8_t *)&t464 + 8, (uintptr_t)(8));
                    uint8_t t465 = (gm_eq0iqiubfm7e(((uint8_t *)&t463), ((uint8_t *)&t464)));
                    if (!t465) {
                        goto gm_lb65;
                    }
                    void * t466 = gm_l0;
                    gm_b16_8 t467 = gm_l3;
                    gm_b16_8 t468 = GM_LD(gm_b16_8, ((uint8_t *)&t467));
                    gm_tl874t2atnlh3 t469 = gm_l2;
                    void * t470 = gm_f_prefetch_intrinsic_ndfa4ud((void *)NULL, cx, NULL, t466, t468, t469);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t470;
                    goto gm_fret;
                }
gm_lb65:;
            }
            {
                {
                    gm_b16_8 t471 = gm_l4;
                    gm_b16_8 t472;
                    GM_ST(void *, (uint8_t *)&t472, (void *)(gm_smhve5pq35drr));
                    GM_ST(uintptr_t, (uint8_t *)&t472 + 8, (uintptr_t)(8));
                    uint8_t t473 = (gm_eq0iqiubfm7e(((uint8_t *)&t471), ((uint8_t *)&t472)));
                    if (!t473) {
                        goto gm_lb66;
                    }
                    void * t474 = gm_l0;
                    gm_b16_8 t475 = gm_l4;
                    gm_b16_8 t476 = gm_l3;
                    gm_b16_8 t477 = GM_LD(gm_b16_8, ((uint8_t *)&t476));
                    gm_tl874t2atnlh3 t478 = gm_l2;
                    void * t479 = gm_f_variants_intrinsic_er3n73m((void *)NULL, cx, NULL, t474, t475, t477, t478);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t479;
                    goto gm_fret;
                }
gm_lb66:;
                {
                    gm_b16_8 t480 = gm_l4;
                    gm_b16_8 t481;
                    GM_ST(void *, (uint8_t *)&t481, (void *)(gm_st6ksn77egld4));
                    GM_ST(uintptr_t, (uint8_t *)&t481 + 8, (uintptr_t)(12));
                    uint8_t t482 = (gm_eq0iqiubfm7e(((uint8_t *)&t480), ((uint8_t *)&t481)));
                    if (!t482) {
                        goto gm_lb67;
                    }
                    void * t483 = gm_l0;
                    gm_b16_8 t484 = gm_l3;
                    gm_b16_8 t485 = GM_LD(gm_b16_8, ((uint8_t *)&t484));
                    gm_tl874t2atnlh3 t486 = gm_l2;
                    void * t487 = gm_f_variant_name_intrinsic_29ejnoe((void *)NULL, cx, NULL, t483, t485, t486);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t487;
                    goto gm_fret;
                }
gm_lb67:;
                {
                    gm_b16_8 t488 = gm_l4;
                    gm_b16_8 t489;
                    GM_ST(void *, (uint8_t *)&t489, (void *)(gm_sus2pjl36h2nd));
                    GM_ST(uintptr_t, (uint8_t *)&t489 + 8, (uintptr_t)(9));
                    gm_b16_8 t490;
                    GM_ST(void *, (uint8_t *)&t490, (void *)(gm_sd0rfmo1vm5au));
                    GM_ST(uintptr_t, (uint8_t *)&t490 + 8, (uintptr_t)(11));
                    gm_b16_8 t491;
                    GM_ST(void *, (uint8_t *)&t491, (void *)(gm_s6h791v5191sh));
                    GM_ST(uintptr_t, (uint8_t *)&t491 + 8, (uintptr_t)(10));
                    gm_b16_8 t492;
                    GM_ST(void *, (uint8_t *)&t492, (void *)(gm_smohsnbvmf059));
                    GM_ST(uintptr_t, (uint8_t *)&t492 + 8, (uintptr_t)(9));
                    gm_b16_8 t493;
                    GM_ST(void *, (uint8_t *)&t493, (void *)(gm_slbnluika7poc));
                    GM_ST(uintptr_t, (uint8_t *)&t493 + 8, (uintptr_t)(10));
                    gm_b16_8 t494;
                    GM_ST(void *, (uint8_t *)&t494, (void *)(gm_sqtojn396s09d));
                    GM_ST(uintptr_t, (uint8_t *)&t494 + 8, (uintptr_t)(10));
                    gm_tif3elqk01bdl t495;
                    GM_ST(gm_b16_8, ((uint8_t *)&t495 + 0), t489);
                    GM_ST(gm_b16_8, ((uint8_t *)&t495 + 16), t490);
                    GM_ST(gm_b16_8, ((uint8_t *)&t495 + 32), t491);
                    GM_ST(gm_b16_8, ((uint8_t *)&t495 + 48), t492);
                    GM_ST(gm_b16_8, ((uint8_t *)&t495 + 64), t493);
                    GM_ST(gm_b16_8, ((uint8_t *)&t495 + 80), t494);
                    uint8_t t496 = 0;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t495) + 0, ((uint8_t *)&t488))) t496 = 1;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t495) + 16, ((uint8_t *)&t488))) t496 = 1;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t495) + 32, ((uint8_t *)&t488))) t496 = 1;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t495) + 48, ((uint8_t *)&t488))) t496 = 1;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t495) + 64, ((uint8_t *)&t488))) t496 = 1;
                    if (gm_eq0iqiubfm7e(((uint8_t *)&t495) + 80, ((uint8_t *)&t488))) t496 = 1;
                    uint8_t t497 = (uint8_t)(t496);
                    if (t497) {
                        gm_l20 = ((uint8_t)1);
                    } else {
                        void * t498 = gm_l0;
                        void * t499 = GM_LD(void *, ((uint8_t *)t498));
                        void * t500 = (void *)(((uint8_t *)t499) + 8);
                        gm_b16_8 t501 = gm_l4;
                        gm_f_sys_sig_281pr5s((void *)&gm_l22, (void *)NULL, cx, NULL, t500, t501);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                uint8_t t502 = (uint8_t)((((uint8_t *)&gm_l22))[32] != 0);
                                if (t502) {
                                    goto gm_lb70;
                                }
                                gm_l21 = ((uint8_t)0);
                                goto gm_lb69;
                            }
gm_lb70:;
                            {
                                gm_l21 = ((uint8_t)1);
                                goto gm_lb69;
                            }
gm_lb71:;
                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 68, 117);
                        }
gm_lb69:;
                        uint8_t t503 = gm_l21;
                        gm_l20 = t503;
                    }
                    uint8_t t504 = gm_l20;
                    gm_l13 = t504;
                    uint8_t t505 = gm_l13;
                    if (t505) {
                        void * t506 = gm_l0;
                        gm_tl874t2atnlh3 t507 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
                        gm_b16_8 t508 = gm_l4;
                        gm_tnpifv20irnph t509;
                        GM_ST(gm_b16_8, ((uint8_t *)&t509 + 0), t508);
                        gm_b16_8 t510 = gm_f_format_79vtsvt((void *)NULL, cx, NULL, t509);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t511 = GM_LD(gm_b16_8, ((uint8_t *)&t510));
                        gm_b0_1 t512 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t506, t507, t511);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t513 = gm_l0;
                        gm_tl874t2atnlh3 t514 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
                        gm_b16_8 t515 = gm_l4;
                        gm_tnpifv20irnph t516;
                        GM_ST(gm_b16_8, ((uint8_t *)&t516 + 0), t515);
                        gm_b16_8 t517 = gm_f_format_4beh42v((void *)NULL, cx, NULL, t516);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t518 = GM_LD(gm_b16_8, ((uint8_t *)&t517));
                        gm_b0_1 t519 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t513, t514, t518);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t520 = gm_l0;
                    void * t521 = GM_LD(void *, ((uint8_t *)t520));
                    gm_tl874t2atnlh3 t522 = gm_l2;
                    void * t523 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t521, t522);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t523;
                    goto gm_fret;
                }
gm_lb68:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 16, 5);
            }
        }
gm_lb7:;
    }
    {
        void * t524 = gm_l16;
        F.ret = t524;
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
__attribute__((aligned(4))) void * gm_f_layout_intrinsic_2fccc2b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_layout_intrinsic_2fccc2b F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_tbccvikg6b96e gm_l5; /* l */
    uint64_t gm_l6; /* v */
    GM_STACK_CHECK(&F, 983u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l7;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_tl874t2atnlh3 t5 = gm_l3;
    gm_tkn42u7na3t81 t6 = gm_f_intrinsic_type_arg_r5v6eil((void *)NULL, cx, NULL, t2, t3, t4, ((uint64_t)0ULL), t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t6;
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
    if (t7) {
        gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l7));
        gm_l4 = t8;
    } else {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        gm_tl874t2atnlh3 t11 = gm_l3;
        void * t12 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t12;
        goto gm_fret;
    }
    {
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = (void *)(((uint8_t *)t14) + 8);
        gm_t88rcucg1b7uk t16 = gm_l4;
        gm_t53at80pfdus3 t17;
        gm_f_kind_jcnt4hm((void *)&t17, t15, GM_CONV(gm_csguankko4lmhd, t16));
        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&t17) + 0));
        uint8_t t19 = (uint8_t)((t18 == ((uint8_t)5ULL)));
        gm_t53at80pfdus3 t20;
        memset(&t20, 0, sizeof t20);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)5ULL));
        if (t19) {
            void * t21 = gm_l0;
            gm_tl874t2atnlh3 t22 = gm_l3;
            gm_b16_8 t23 = gm_l1;
            gm_tnpifv20irnph t24;
            GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
            gm_b16_8 t25 = gm_f_format_506scju((void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            gm_b0_1 t27 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t21, t22, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, ((uint8_t *)t28));
            gm_tl874t2atnlh3 t30 = gm_l3;
            void * t31 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t31;
            goto gm_fret;
        }
    }
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, ((uint8_t *)t32));
    void * t34 = (void *)(((uint8_t *)t33) + 8);
    gm_t88rcucg1b7uk t35 = gm_l4;
    uint8_t t36 = gm_f_has_param_u9t0efs(t34, GM_CONV(gm_csguankko4lmhd, t35));
    if (t36) {
        void * t37 = gm_l0;
        void * t38 = GM_LD(void *, ((uint8_t *)t37));
        void * t39 = (void *)(((uint8_t *)t38) + 8);
        gm_t88rcucg1b7uk t40 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t41 = gm_l4;
        gm_b16_8 t42 = gm_l1;
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s197lbpp098pv));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(8));
        uint8_t t44 = (gm_eq0iqiubfm7e(((uint8_t *)&t42), ((uint8_t *)&t43)));
        gm_tkn42u7na3t81 t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t45 + 0), t41);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 4), t44);
        gm_tl874t2atnlh3 t46 = gm_l3;
        gm_tmun1frmr8p8u t47;
        memset(&t47, 0, sizeof t47);
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)9ULL));
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t47 + 8), t45);
        void * t48 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t40, &t47, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t48;
        goto gm_fret;
    }
    void * t49 = gm_l0;
    gm_b16_8 t50 = gm_l1;
    gm_t88rcucg1b7uk t51 = gm_l4;
    gm_tl874t2atnlh3 t52 = gm_l3;
    uint8_t t53 = gm_f_layout_pending_6448s71((void *)NULL, cx, NULL, t49, t50, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t53) {
        void * t54 = gm_l0;
        void * t55 = GM_LD(void *, ((uint8_t *)t54));
        gm_tl874t2atnlh3 t56 = gm_l3;
        void * t57 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t57;
        goto gm_fret;
    }
    {
        void * t58 = gm_l0;
        void * t59 = GM_LD(void *, ((uint8_t *)t58));
        gm_t88rcucg1b7uk t60 = gm_l4;
        gm_f_layout_a5ovnrm((void *)&gm_l5, (void *)NULL, cx, NULL, t59, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t61 = gm_l1;
    gm_b16_8 t62;
    GM_ST(void *, (uint8_t *)&t62, (void *)(gm_saean4ms0g52k));
    GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(7));
    uint8_t t63 = (gm_eq0iqiubfm7e(((uint8_t *)&t61), ((uint8_t *)&t62)));
    if (t63) {
        uint64_t t64 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        gm_l6 = t64;
    } else {
        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        gm_l6 = t65;
    }
    {
        void * t66 = gm_l0;
        void * t67 = GM_LD(void *, ((uint8_t *)t66));
        void * t68 = (void *)(((uint8_t *)t67) + 8);
        gm_t88rcucg1b7uk t69 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t70 = gm_l6;
        gm_tbci5ospk5nnn t71;
        gm_f_from_u64_ud13q5v((void *)&t71, (void *)NULL, cx, NULL, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t72 = gm_l3;
        gm_tmun1frmr8p8u t73;
        GM_ST(uint8_t, (uint8_t *)&t73 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t73 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t73 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t73 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t73 + 8), t71);
        void * t74 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t69, &t73, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t74;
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
inline __attribute__((aligned(4))) uint8_t gm_f_layout_pending_6448s71(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_layout_pending_6448s71 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* id */
    GM_STACK_CHECK(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l5;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_t9805qtonbsag t5 = gm_f_pending_layout_ikknuv1(t3, GM_CONV(gm_csguankko4lmhd, t4));
    gm_l5 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t6) {
        uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l4 = t7;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t8 = gm_l0;
    gm_tl874t2atnlh3 t9 = gm_l3;
    gm_b16_8 t10 = gm_l1;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    uint32_t t14 = gm_l4;
    gm_b16_8 t15 = gm_f_adt_name_h7mjik7(t13, t14);
    gm_t6j6smj7qoctu t16;
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 0), t10);
    GM_ST(gm_b16_8, ((uint8_t *)&t16 + 16), t15);
    gm_b16_8 t17 = gm_f_format_2q04ubc((void *)NULL, cx, NULL, &t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&t17));
    gm_b0_1 t19 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t8, t9, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_limit_intrinsic_iv84b1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_limit_intrinsic_iv84b1j F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* t */
    void * gm_l5; /* tys */
    uint32_t gm_l6; /* p */
    gm_tl874t2atnlh3 gm_l8; /* a */
    gm_b16_8 gm_l9; /* text */
    GM_STACK_CHECK(&F, 1466u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l10;
    gm_t53at80pfdus3 gm_l11;
    gm_thrdpodrs8pgt gm_l12;
    uint8_t gm_l13;
    gm_t53at80pfdus3 gm_l14;
    void * t9 = gm_l0;
    gm_b16_8 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_tl874t2atnlh3 t12 = gm_l3;
    gm_tkn42u7na3t81 t13 = gm_f_intrinsic_type_arg_r5v6eil((void *)NULL, cx, NULL, t9, t10, t11, ((uint64_t)0ULL), t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t13;
    uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
    if (t14) {
        gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l10));
        gm_l4 = t15;
    } else {
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, ((uint8_t *)t16));
        gm_tl874t2atnlh3 t18 = gm_l3;
        void * t19 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t19;
        goto gm_fret;
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l5 = t22;
    {
        {
            {
                void * t23 = gm_l5;
                gm_t88rcucg1b7uk t24 = gm_l4;
                gm_f_kind_jcnt4hm((void *)&gm_l11, t23, GM_CONV(gm_csguankko4lmhd, t24));
            }
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)19ULL));
            if (!t26) {
                goto gm_lb2;
            }
            uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
            gm_l6 = t27;
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, ((uint8_t *)t28));
            uint32_t t30 = gm_l6;
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)3ULL));
            uint8_t t32 = gm_f_param_has_2r09oc7(t29, t30, t31);
            uint8_t t33 = (uint8_t)!t32;
            if (t33) {
                void * t34 = gm_l0;
                gm_tl874t2atnlh3 t35 = gm_l3;
                gm_b16_8 t36 = gm_l1;
                void * t37 = gm_l0;
                gm_t88rcucg1b7uk t38 = gm_l4;
                gm_b16_8 t39 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t37, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t40 = gm_l0;
                gm_t88rcucg1b7uk t41 = gm_l4;
                gm_b16_8 t42 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t40, t41);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tfeab279c16rr t43;
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 0), t36);
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t39);
                GM_ST(gm_b16_8, ((uint8_t *)&t43 + 32), t42);
                gm_b16_8 t44 = gm_f_format_u86is8s((void *)NULL, cx, NULL, &t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                gm_b0_1 t46 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t34, t35, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t47 = gm_l0;
                void * t48 = GM_LD(void *, ((uint8_t *)t47));
                gm_tl874t2atnlh3 t49 = gm_l3;
                void * t50 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t48, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t50;
                goto gm_fret;
            }
            {
                gm_t88rcucg1b7uk t51 = gm_l4;
                gm_t88rcucg1b7uk t52 = gm_l4;
                gm_b16_8 t53 = gm_l1;
                gm_b16_8 t54;
                GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s8vr59fbqtsbn));
                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(9));
                uint8_t t55 = (gm_eq0iqiubfm7e(((uint8_t *)&t53), ((uint8_t *)&t54)));
                gm_tkn42u7na3t81 t56;
                GM_ST(uint8_t, (uint8_t *)&t56 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t56 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t56 + 0), t52);
                GM_ST(uint8_t, ((uint8_t *)&t56 + 4), t55);
                gm_tl874t2atnlh3 t57 = gm_l3;
                gm_tmun1frmr8p8u t58;
                memset(&t58, 0, sizeof t58);
                GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)10ULL));
                GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t58 + 8), t56);
                void * t59 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t51, &t58, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t59;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t60 = gm_l0;
        void * t61 = GM_LD(void *, ((uint8_t *)t60));
        gm_t88rcucg1b7uk t62 = gm_l4;
        gm_b16_8 t63 = gm_l1;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_s8vr59fbqtsbn));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(9));
        uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
        gm_f_int_limit_nncqn56((void *)&gm_l12, (void *)NULL, cx, NULL, t61, t62, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l12))[48] != 0);
    if (t66) {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)&gm_l12), 48);
    } else {
        void * t67 = gm_l0;
        gm_tl874t2atnlh3 t68 = gm_l3;
        gm_b16_8 t69 = gm_l1;
        void * t70 = gm_l0;
        gm_t88rcucg1b7uk t71 = gm_l4;
        gm_b16_8 t72 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t70, t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t73;
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t69);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t72);
        gm_b16_8 t74 = gm_f_format_3mo2tb7((void *)NULL, cx, NULL, &t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
        gm_b0_1 t76 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t67, t68, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        gm_tl874t2atnlh3 t79 = gm_l3;
        void * t80 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t78, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t80;
        goto gm_fret;
    }
    {
        {
            {
                void * t81 = gm_l5;
                gm_t88rcucg1b7uk t82 = gm_l4;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t81, GM_CONV(gm_csguankko4lmhd, t82));
            }
            {
                {
                    uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)0ULL));
                    if (!t84) {
                        goto gm_lb6;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb5;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 127, 8);
            }
gm_lb5:;
            uint8_t t85 = gm_l13;
            if (!t85) {
                goto gm_lb4;
            }
            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t87 = ((t86 == ((uint64_t)1ULL)));
            if (!t87) {
                goto gm_lb4;
            }
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t89, gm_srcruugaa9g5kd5, 128, 14);
            gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t88) + (uintptr_t)((uint64_t)0ULL) * 152) + 136));
            gm_l8 = t90;
            void * t91 = gm_l0;
            void * t92 = GM_LD(void *, ((uint8_t *)t91));
            void * t93 = GM_LD(void *, ((uint8_t *)t92));
            void * t94 = GM_LD(void *, ((uint8_t *)t93));
            uint32_t t95 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
            void * t96 = gm_f_file_o15fqku(t94, t95);
            void * t97 = GM_LD(void *, (((uint8_t *)t96) + 16));
            uint64_t t98 = GM_LD(uint64_t, ((((uint8_t *)t96) + 16) + 8));
            uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 8));
            uint64_t t101 = (uintptr_t)t99;
            uint64_t t102 = (uintptr_t)t100;
            if (t101 > t102 || t102 > (uintptr_t)t98) gm_trap_slice(t101, t102, t98, gm_srcruugaa9g5kd5, 129, 17);
            uint64_t t103 = ((uintptr_t)t100) - (uintptr_t)t99;
            gm_b16_8 t104;
            GM_ST(void *, (uint8_t *)&t104, (void *)(((uint8_t *)t97 + (uintptr_t)t99 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(t103));
            gm_l9 = t104;
            {
                void * t105 = gm_l0;
                gm_tl874t2atnlh3 t106 = gm_l3;
                gm_b16_8 t107 = gm_l9;
                void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t110 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t111 = (uintptr_t)((uint64_t)3ULL);
                if (t110 > t111 || t111 > (uintptr_t)t109) gm_trap_slice(t110, t111, t109, gm_srcruugaa9g5kd5, 130, 52);
                uint64_t t112 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t113;
                GM_ST(void *, (uint8_t *)&t113, (void *)(((uint8_t *)t108 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(t112));
                gm_t6j6smj7qoctu t114;
                GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t107);
                GM_ST(gm_b16_8, ((uint8_t *)&t114 + 16), t113);
                gm_b16_8 t115 = gm_f_format_ahgk48j((void *)NULL, cx, NULL, &t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                gm_b0_1 t117 = gm_f_migrate_l0jtj2l((void *)NULL, cx, NULL, t105, t106, t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        gm_t88rcucg1b7uk t118 = gm_l4;
        gm_tbci5ospk5nnn t119 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l7));
        gm_tl874t2atnlh3 t120 = gm_l3;
        gm_tmun1frmr8p8u t121;
        GM_ST(uint8_t, (uint8_t *)&t121 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t121 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t121 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t121 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t121 + 8), t119);
        void * t122 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t118, &t121, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t122;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_memory_order_ty_gfen1h0(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_memory_order_ty_gfen1h0 F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* prelude */
    uint64_t gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 388u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l4;
    gm_tp38dar543rag gm_l5;
    {
        {
            void * t8 = gm_l0;
            void * t9 = GM_LD(void *, ((uint8_t *)t8));
            void * t10 = GM_LD(void *, ((uint8_t *)t9));
            uint8_t t11 = (uint8_t)(((((uint8_t *)t10) + 320))[8] != 0);
            if (!t11) {
                goto gm_lb2;
            }
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t10) + 320));
            gm_l1 = t12;
            {
                {
                    void * t13 = gm_l0;
                    void * t14 = GM_LD(void *, ((uint8_t *)t13));
                    void * t15 = GM_LD(void *, ((uint8_t *)t14));
                    uint64_t t16 = gm_l1;
                    gm_b16_8 t17;
                    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_saimr6ebj0d4t));
                    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(11));
                    gm_tf5srh4mp4b3i t18 = gm_f_lookup_59juqoo(t15, t16, t17);
                    gm_l4 = t18;
                    uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
                    if (!t19) {
                        goto gm_lb4;
                    }
                    uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
                    gm_l2 = t20;
                    {
                        {
                            void * t21 = gm_l0;
                            void * t22 = GM_LD(void *, ((uint8_t *)t21));
                            uint64_t t23 = gm_l2;
                            gm_f_resolve_decl_pus042v((void *)&gm_l5, (void *)NULL, cx, NULL, t22, t23);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)0ULL));
                            if (!t25) {
                                goto gm_lb6;
                            }
                            gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                            gm_l3 = t26;
                            gm_t88rcucg1b7uk t27 = gm_l3;
                            F.ret = t27;
                            goto gm_fret;
                        }
gm_lb6:;
                    }
gm_lb5:;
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
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, ((uint8_t *)t28));
    void * t30 = (void *)(((uint8_t *)t29) + 8);
    gm_t53at80pfdus3 t31;
    memset(&t31, 0, sizeof t31);
    GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)26ULL));
    gm_t88rcucg1b7uk t32 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t30, &t31);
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
__attribute__((aligned(4))) void * gm_f_numeric_intrinsic_35ku5ld(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_numeric_intrinsic_35ku5ld F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* n */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    uint8_t gm_l5; /* rotate */
    uint64_t gm_l6; /* arity */
    uint8_t gm_l7; /* positional */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_tkn42u7na3t81 gm_l16; /* expect */
    void * gm_l17; /* v */
    gm_t88rcucg1b7uk gm_l18; /* t */
    uint8_t gm_l19; /* float */
    gm_t88rcucg1b7uk gm_l20; /* t0 */
    gm_t88rcucg1b7uk gm_l21; /* fallback */
    gm_t88rcucg1b7uk gm_l22; /* t */
    uint8_t gm_l23; /* ok */
    gm_b16_8 gm_l24; /* want */
    gm_t88rcucg1b7uk gm_l25; /* u32_ty */
    gm_t8588ma2cr9d7 gm_l26; /* op */
    gm_t88rcucg1b7uk gm_l27; /* ty */
    uint16_t gm_l28; /* bits */
    uint8_t gm_l29; /* whole */
    GM_STACK_CHECK(&F, 2312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    gm_tkn42u7na3t81 gm_l33;
    uint8_t gm_l34;
    gm_taari1s0m51a7 gm_l35;
    uint8_t gm_l36;
    gm_t53at80pfdus3 gm_l37;
    gm_t53at80pfdus3 gm_l38;
    {
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, ((uint8_t *)t42));
        void * t44 = (void *)(((uint8_t *)t43) + 8);
        gm_l4 = t44;
        gm_b16_8 t45 = gm_l1;
        gm_b16_8 t46;
        GM_ST(void *, (uint8_t *)&t46, (void *)(gm_skj7cpsc7j6g9));
        GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(4));
        gm_b16_8 t47;
        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sd2iiq8cuaks3));
        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t48;
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 0), t46);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 16), t47);
        uint8_t t49 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t48) + 0, ((uint8_t *)&t45))) t49 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t48) + 16, ((uint8_t *)&t45))) t49 = 1;
        uint8_t t50 = (uint8_t)(t49);
        gm_l5 = t50;
        gm_b16_8 t51 = gm_l1;
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_sasg9nroe4gk1));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(3));
        uint8_t t53 = (gm_eq0iqiubfm7e(((uint8_t *)&t51), ((uint8_t *)&t52)));
        if (t53) {
            gm_l6 = ((uint64_t)3ULL);
        } else {
            uint8_t t54 = gm_l5;
            if (t54) {
                gm_l30 = ((uint64_t)2ULL);
            } else {
                gm_l30 = ((uint64_t)1ULL);
            }
            uint64_t t55 = gm_l30;
            gm_l6 = t55;
        }
        gm_l7 = ((uint8_t)1);
        gm_b16_8 t56 = gm_l2;
        gm_l8 = t56;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t57 = gm_l9;
                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t59 = (t57 < t58);
                if (!t59) {
                    goto gm_lb1;
                }
                {
                    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l8));
                    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint64_t t62 = gm_l9;
                    {
                        {
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t60) + (uintptr_t)t62 * 152), 152);
                            {
                                {
                                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)0ULL));
                                    if (!t64) {
                                        goto gm_lb7;
                                    }
                                    gm_l31 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l31 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 142, 12);
                            }
gm_lb6:;
                            uint8_t t65 = gm_l31;
                            if (t65) {
                                gm_l7 = ((uint8_t)0);
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 141, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t66 = gm_l9;
                uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
                uint64_t t69 = r67;
                gm_l9 = t69;
            }
        }
gm_lb1:;
        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t71 = gm_l6;
        uint8_t t72 = (!(t70 == t71));
        if (t72) {
            gm_l32 = ((uint8_t)1);
        } else {
            uint8_t t73 = gm_l7;
            uint8_t t74 = (uint8_t)!t73;
            gm_l32 = t74;
        }
    }
    {
        uint8_t t75 = gm_l32;
        if (t75) {
            void * t76 = gm_l0;
            gm_tl874t2atnlh3 t77 = gm_l3;
            gm_b16_8 t78 = gm_l1;
            uint64_t t79 = gm_l6;
            gm_t3877pk7lv748 t80;
            GM_ST(gm_b16_8, ((uint8_t *)&t80 + 0), t78);
            GM_ST(uint64_t, ((uint8_t *)&t80 + 16), t79);
            gm_b16_8 t81 = gm_f_format_c6vg145((void *)NULL, cx, NULL, &t80);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
            gm_b0_1 t83 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t76, t77, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t84 = gm_l0;
            void * t85 = GM_LD(void *, ((uint8_t *)t84));
            gm_tl874t2atnlh3 t86 = gm_l3;
            void * t87 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t87;
            goto gm_fret;
        }
        gm_trqfvmjtt4sij t88;
        gm_f_list_vp1djv1_2((void *)&t88, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t88;
        gm_b16_8 t89 = gm_l2;
        gm_l12 = t89;
        gm_l13 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t90 = gm_l13;
                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint8_t t92 = (t90 < t91);
                if (!t92) {
                    goto gm_lb9;
                }
                {
                    void * t93 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint64_t t95 = gm_l13;
                    {
                        {
                            memmove(((uint8_t *)&F.l14), (((uint8_t *)t93) + (uintptr_t)t95 * 152), 152);
                            {
                                {
                                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)0ULL));
                                    if (!t97) {
                                        goto gm_lb15;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l15), (((uint8_t *)&F.l14) + 8), 96);
                                    }
                                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                    uint8_t t99 = ((t98 == ((uint64_t)0ULL)));
                                    if (t99) {
                                        gm_tkn42u7na3t81 t100;
                                        memset(&t100, 0, sizeof t100);
                                        gm_l16 = t100;
                                    } else {
                                        uint8_t t101 = gm_l5;
                                        if (t101) {
                                            void * t102 = gm_l4;
                                            gm_t88rcucg1b7uk t103 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t102, ((uint8_t)0), ((uint16_t)32ULL));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tkn42u7na3t81 t104;
                                            GM_ST(uint8_t, (uint8_t *)&t104 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t104 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t104), t103);
                                            ((uint8_t *)&t104)[4] = 1;
                                            gm_l33 = t104;
                                        } else {
                                            void * t105 = GM_LD(void *, ((uint8_t *)&F.l11));
                                            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t106, gm_srcruugaa9g5kd5, 152, 94);
                                            gm_t88rcucg1b7uk t107 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t105) + (uintptr_t)((uint64_t)0ULL) * 88));
                                            gm_tkn42u7na3t81 t108;
                                            GM_ST(uint8_t, (uint8_t *)&t108 + 5, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t108 + 6, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t108), t107);
                                            ((uint8_t *)&t108)[4] = 1;
                                            gm_l33 = t108;
                                        }
                                        gm_tkn42u7na3t81 t109 = gm_l33;
                                        gm_l16 = t109;
                                    }
                                    void * t110 = gm_l0;
                                    void * t111 = (void *)((uint8_t *)&F.l15);
                                    gm_tkn42u7na3t81 t112 = gm_l16;
                                    void * t113 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t110, t111, t112);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t113;
                                    {
                                        {
                                            uint8_t t114 = (uint8_t)((((uint8_t *)&gm_l16))[4] != 0);
                                            if (!t114) {
                                                goto gm_lb17;
                                            }
                                            gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l16));
                                            gm_l18 = t115;
                                            void * t116 = gm_l0;
                                            void * t117 = gm_l17;
                                            gm_t88rcucg1b7uk t118 = gm_l18;
                                            void * t119 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t116, t117, t118);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l17 = t119;
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    {
                                        void * t120 = (void *)((uint8_t *)&F.l11);
                                        void * t121 = gm_l17;
                                        gm_b0_1 t122 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t120, &(*(gm_th7vjdre624ls *)((uint8_t *)t121)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                void * t123 = gm_l0;
                                void * t124 = GM_LD(void *, ((uint8_t *)t123));
                                gm_tl874t2atnlh3 t125 = gm_l3;
                                void * t126 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t124, t125);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t126;
                                goto gm_fret;
                            }
gm_lb14:;
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 149, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t127 = gm_l13;
                uint64_t r128; bool o129 = __builtin_add_overflow(t127, ((uint64_t)1ULL), &r128);
                uint64_t t130 = r128;
                gm_l13 = t130;
            }
        }
gm_lb9:;
    }
    {
        gm_b16_8 t131 = gm_l1;
        gm_b16_8 t132;
        GM_ST(void *, (uint8_t *)&t132, (void *)(gm_s398novfl4jrd));
        GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(4));
        gm_b16_8 t133;
        GM_ST(void *, (uint8_t *)&t133, (void *)(gm_sasg9nroe4gk1));
        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(3));
        gm_t6j6smj7qoctu t134;
        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
        uint8_t t135 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t134) + 0, ((uint8_t *)&t131))) t135 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t134) + 16, ((uint8_t *)&t131))) t135 = 1;
        uint8_t t136 = (uint8_t)(t135);
        gm_l19 = t136;
        void * t137 = gm_l0;
        void * t138 = (void *)(((uint8_t *)t137) + 96);
        void * t139 = gm_l0;
        void * t140 = GM_LD(void *, ((uint8_t *)t139));
        void * t141 = GM_LD(void *, ((uint8_t *)&F.l11));
        uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t142)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t142, gm_srcruugaa9g5kd5, 159, 34);
        gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t141) + (uintptr_t)((uint64_t)0ULL) * 88));
        gm_t88rcucg1b7uk t144 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t138, t140, t143);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l20 = t144;
        void * t145 = gm_l0;
        void * t146 = (void *)(((uint8_t *)t145) + 96);
        void * t147 = gm_l4;
        gm_t88rcucg1b7uk t148 = gm_l20;
        gm_taari1s0m51a7 t149 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t146, t147, t148);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l35 = t149;
        {
            {
                uint8_t t150 = (uint8_t)((((uint8_t *)&gm_l35))[1] != 0);
                if (t150) {
                    goto gm_lb19;
                }
                gm_l34 = ((uint8_t)0);
                goto gm_lb18;
            }
gm_lb19:;
            {
                gm_l34 = ((uint8_t)1);
                goto gm_lb18;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 160, 8);
        }
gm_lb18:;
        uint8_t t151 = gm_l34;
        if (t151) {
            uint8_t t152 = gm_l19;
            if (t152) {
                void * t153 = gm_l4;
                gm_t53at80pfdus3 t154;
                memset(&t154, 0, sizeof t154);
                GM_ST(uint8_t, ((uint8_t *)&t154 + 0), ((uint8_t)3ULL));
                GM_ST(uint16_t, ((uint8_t *)&t154 + 8), ((uint16_t)64ULL));
                gm_t88rcucg1b7uk t155 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t153, &t154);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l21 = t155;
            } else {
                void * t156 = gm_l4;
                gm_t88rcucg1b7uk t157 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t156, ((uint8_t)1), ((uint16_t)32ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l21 = t157;
            }
            void * t158 = gm_l0;
            void * t159 = (void *)(((uint8_t *)t158) + 96);
            void * t160 = gm_l4;
            gm_t88rcucg1b7uk t161 = gm_l20;
            gm_t88rcucg1b7uk t162 = gm_l21;
            gm_t9qkh0rsooc8d t163 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t159, t160, t161, t162);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t164 = gm_l0;
        void * t165 = (void *)(((uint8_t *)t164) + 96);
        void * t166 = gm_l0;
        void * t167 = GM_LD(void *, ((uint8_t *)t166));
        void * t168 = GM_LD(void *, ((uint8_t *)&F.l11));
        uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t169)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t169, gm_srcruugaa9g5kd5, 164, 33);
        gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t168) + (uintptr_t)((uint64_t)0ULL) * 88));
        gm_t88rcucg1b7uk t171 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t165, t167, t170);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t171;
        uint8_t t172 = gm_l19;
        if (t172) {
            void * t173 = gm_l4;
            gm_t88rcucg1b7uk t174 = gm_l22;
            gm_f_kind_jcnt4hm((void *)&gm_l37, t173, GM_CONV(gm_csguankko4lmhd, t174));
            {
                {
                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l37) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)3ULL));
                    if (!t176) {
                        goto gm_lb22;
                    }
                    gm_l36 = ((uint8_t)1);
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    gm_l36 = ((uint8_t)0);
                    goto gm_lb21;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 165, 22);
            }
gm_lb21:;
            uint8_t t177 = gm_l36;
            gm_l23 = t177;
        } else {
            void * t178 = gm_l4;
            gm_t88rcucg1b7uk t179 = gm_l22;
            uint8_t t180 = gm_f_is_integer_8d4f9ek(t178, GM_CONV(gm_csguankko4lmhd, t179));
            gm_l23 = t180;
        }
    }
    {
        uint8_t t181 = gm_l23;
        uint8_t t182 = (uint8_t)!t181;
        if (t182) {
            void * t183 = gm_l4;
            gm_t88rcucg1b7uk t184 = gm_l22;
            uint8_t t185 = gm_f_is_error_8k27gd1(t183, GM_CONV(gm_csguankko4lmhd, t184));
            uint8_t t186 = (uint8_t)!t185;
            if (t186) {
                uint8_t t187 = gm_l19;
                if (t187) {
                    gm_b16_8 t188;
                    GM_ST(void *, (uint8_t *)&t188, (void *)(gm_sq89uknu8mulu));
                    GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(7));
                    gm_l24 = t188;
                } else {
                    gm_b16_8 t189;
                    GM_ST(void *, (uint8_t *)&t189, (void *)(gm_siflgunfq3r7b));
                    GM_ST(uintptr_t, (uint8_t *)&t189 + 8, (uintptr_t)(10));
                    gm_l24 = t189;
                }
                void * t190 = gm_l0;
                gm_tl874t2atnlh3 t191 = gm_l3;
                gm_b16_8 t192 = gm_l1;
                gm_b16_8 t193 = gm_l24;
                void * t194 = gm_l0;
                gm_t88rcucg1b7uk t195 = gm_l22;
                gm_b16_8 t196 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t194, t195);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tfeab279c16rr t197;
                GM_ST(gm_b16_8, ((uint8_t *)&t197 + 0), t192);
                GM_ST(gm_b16_8, ((uint8_t *)&t197 + 16), t193);
                GM_ST(gm_b16_8, ((uint8_t *)&t197 + 32), t196);
                gm_b16_8 t198 = gm_f_format_rqvn133((void *)NULL, cx, NULL, &t197);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&t198));
                gm_b0_1 t200 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t190, t191, t199);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t201 = gm_l0;
            void * t202 = GM_LD(void *, ((uint8_t *)t201));
            gm_tl874t2atnlh3 t203 = gm_l3;
            void * t204 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t202, t203);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t204;
            goto gm_fret;
        }
        void * t205 = gm_l4;
        gm_t88rcucg1b7uk t206 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t205, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l25 = t206;
        gm_t8588ma2cr9d7 t207;
        GM_ST(uint8_t, (uint8_t *)&t207 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t207 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t207 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t207 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)35ULL));
        gm_l26 = t207;
        gm_t88rcucg1b7uk t208 = gm_l22;
        gm_l27 = t208;
        {
            {
                gm_b16_8 t209 = gm_l1;
                gm_b16_8 t210;
                GM_ST(void *, (uint8_t *)&t210, (void *)(gm_s398novfl4jrd));
                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(4));
                uint8_t t211 = (gm_eq0iqiubfm7e(((uint8_t *)&t209), ((uint8_t *)&t210)));
                if (!t211) {
                    goto gm_lb25;
                }
                gm_t8588ma2cr9d7 t212;
                GM_ST(uint8_t, (uint8_t *)&t212 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t212 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t212 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t212 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t212 + 0), ((uint8_t)27ULL));
                gm_l26 = t212;
                goto gm_lb24;
            }
gm_lb25:;
            {
                gm_b16_8 t213 = gm_l1;
                gm_b16_8 t214;
                GM_ST(void *, (uint8_t *)&t214, (void *)(gm_sasg9nroe4gk1));
                GM_ST(uintptr_t, (uint8_t *)&t214 + 8, (uintptr_t)(3));
                uint8_t t215 = (gm_eq0iqiubfm7e(((uint8_t *)&t213), ((uint8_t *)&t214)));
                if (!t215) {
                    goto gm_lb26;
                }
                gm_t8588ma2cr9d7 t216;
                GM_ST(uint8_t, (uint8_t *)&t216 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t216 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t216 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t216 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t216 + 0), ((uint8_t)28ULL));
                gm_l26 = t216;
                goto gm_lb24;
            }
gm_lb26:;
            {
                gm_b16_8 t217 = gm_l1;
                gm_b16_8 t218;
                GM_ST(void *, (uint8_t *)&t218, (void *)(gm_sm1kt2tr7m23b));
                GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(3));
                uint8_t t219 = (gm_eq0iqiubfm7e(((uint8_t *)&t217), ((uint8_t *)&t218)));
                if (!t219) {
                    goto gm_lb27;
                }
                gm_t8588ma2cr9d7 t220;
                GM_ST(uint8_t, (uint8_t *)&t220 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t220 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t220 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t220 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t220 + 0), ((uint8_t)29ULL));
                gm_l26 = t220;
                gm_t88rcucg1b7uk t221 = gm_l25;
                gm_l27 = t221;
                goto gm_lb24;
            }
gm_lb27:;
            {
                gm_b16_8 t222 = gm_l1;
                gm_b16_8 t223;
                GM_ST(void *, (uint8_t *)&t223, (void *)(gm_s1mud7cvvuuon));
                GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(3));
                uint8_t t224 = (gm_eq0iqiubfm7e(((uint8_t *)&t222), ((uint8_t *)&t223)));
                if (!t224) {
                    goto gm_lb28;
                }
                gm_t8588ma2cr9d7 t225;
                GM_ST(uint8_t, (uint8_t *)&t225 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t225 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t225 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t225 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)30ULL));
                gm_l26 = t225;
                gm_t88rcucg1b7uk t226 = gm_l25;
                gm_l27 = t226;
                goto gm_lb24;
            }
gm_lb28:;
            {
                gm_b16_8 t227 = gm_l1;
                gm_b16_8 t228;
                GM_ST(void *, (uint8_t *)&t228, (void *)(gm_srk226j8lb4rq));
                GM_ST(uintptr_t, (uint8_t *)&t228 + 8, (uintptr_t)(8));
                uint8_t t229 = (gm_eq0iqiubfm7e(((uint8_t *)&t227), ((uint8_t *)&t228)));
                if (!t229) {
                    goto gm_lb29;
                }
                gm_t8588ma2cr9d7 t230;
                GM_ST(uint8_t, (uint8_t *)&t230 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t230 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t230 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t230 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)31ULL));
                gm_l26 = t230;
                gm_t88rcucg1b7uk t231 = gm_l25;
                gm_l27 = t231;
                goto gm_lb24;
            }
gm_lb29:;
            {
                gm_b16_8 t232 = gm_l1;
                gm_b16_8 t233;
                GM_ST(void *, (uint8_t *)&t233, (void *)(gm_st4r3sao0kja5));
                GM_ST(uintptr_t, (uint8_t *)&t233 + 8, (uintptr_t)(5));
                uint8_t t234 = (gm_eq0iqiubfm7e(((uint8_t *)&t232), ((uint8_t *)&t233)));
                if (!t234) {
                    goto gm_lb30;
                }
                void * t235 = gm_l4;
                gm_t88rcucg1b7uk t236 = gm_l22;
                gm_f_kind_jcnt4hm((void *)&gm_l38, t235, GM_CONV(gm_csguankko4lmhd, t236));
                {
                    {
                        uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                        uint8_t t238 = (uint8_t)(t237 == ((uint8_t)0ULL));
                        if (!t238) {
                            goto gm_lb32;
                        }
                        uint16_t t239 = GM_LD(uint16_t, ((((uint8_t *)&gm_l38) + 8) + 2));
                        gm_l28 = t239;
                        uint16_t t240 = gm_l28;
                        if (((uint16_t)8ULL) == 0) gm_trap("division by zero", gm_srcruugaa9g5kd5, 194, 34);
                        uint16_t t241 = (uint16_t)(t240 % ((uint16_t)8ULL));
                        uint8_t t242 = ((t241 == ((uint16_t)0ULL)));
                        gm_l29 = t242;
                        goto gm_lb31;
                    }
gm_lb32:;
                    {
                        {
                            {
                                uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                uint8_t t244 = (uint8_t)(t243 == ((uint8_t)1ULL));
                                if (!t244) {
                                    goto gm_lb35;
                                }
                                goto gm_lb34;
                            }
gm_lb35:;
                            {
                                uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                                uint8_t t246 = (uint8_t)(t245 == ((uint8_t)2ULL));
                                if (!t246) {
                                    goto gm_lb36;
                                }
                                goto gm_lb34;
                            }
gm_lb36:;
                            goto gm_lb33;
                        }
gm_lb34:;
                        gm_l29 = ((uint8_t)1);
                        goto gm_lb31;
                    }
gm_lb33:;
                    {
                        gm_l29 = ((uint8_t)0);
                        goto gm_lb31;
                    }
gm_lb37:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 193, 22);
                }
gm_lb31:;
                uint8_t t247 = gm_l29;
                uint8_t t248 = (uint8_t)!t247;
                if (t248) {
                    void * t249 = gm_l0;
                    gm_tl874t2atnlh3 t250 = gm_l3;
                    void * t251 = gm_l0;
                    gm_t88rcucg1b7uk t252 = gm_l22;
                    gm_b16_8 t253 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t251, t252);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t254;
                    GM_ST(gm_b16_8, ((uint8_t *)&t254 + 0), t253);
                    gm_b16_8 t255 = gm_f_format_li1975k((void *)NULL, cx, NULL, t254);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&t255));
                    gm_b0_1 t257 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t249, t250, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                gm_t8588ma2cr9d7 t258;
                GM_ST(uint8_t, (uint8_t *)&t258 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t258 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t258 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t258 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t258 + 0), ((uint8_t)32ULL));
                gm_l26 = t258;
                goto gm_lb24;
            }
gm_lb30:;
            {
                gm_b16_8 t259 = gm_l1;
                gm_b16_8 t260;
                GM_ST(void *, (uint8_t *)&t260, (void *)(gm_skj7cpsc7j6g9));
                GM_ST(uintptr_t, (uint8_t *)&t260 + 8, (uintptr_t)(4));
                uint8_t t261 = (gm_eq0iqiubfm7e(((uint8_t *)&t259), ((uint8_t *)&t260)));
                if (!t261) {
                    goto gm_lb38;
                }
                gm_t8588ma2cr9d7 t262;
                GM_ST(uint8_t, (uint8_t *)&t262 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t262 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t262 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t262 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t262 + 0), ((uint8_t)33ULL));
                gm_l26 = t262;
                goto gm_lb24;
            }
gm_lb38:;
            {
                gm_b16_8 t263 = gm_l1;
                gm_b16_8 t264;
                GM_ST(void *, (uint8_t *)&t264, (void *)(gm_sd2iiq8cuaks3));
                GM_ST(uintptr_t, (uint8_t *)&t264 + 8, (uintptr_t)(4));
                uint8_t t265 = (gm_eq0iqiubfm7e(((uint8_t *)&t263), ((uint8_t *)&t264)));
                if (!t265) {
                    goto gm_lb39;
                }
                gm_t8588ma2cr9d7 t266;
                GM_ST(uint8_t, (uint8_t *)&t266 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t266 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t266 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t266 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t266 + 0), ((uint8_t)34ULL));
                gm_l26 = t266;
                goto gm_lb24;
            }
gm_lb39:;
            {
                goto gm_lb24;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 176, 5);
        }
gm_lb24:;
    }
    {
        gm_t88rcucg1b7uk t267 = gm_l27;
        gm_t8588ma2cr9d7 t268 = gm_l26;
        gm_b16_8 t269 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_t9q8lhljes74c t270;
        GM_ST(uint32_t, (uint8_t *)&t270 + 12, 0);
        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t270 + 0), t268);
        GM_ST(gm_b16_8, ((uint8_t *)&t270 + 16), t269);
        gm_tl874t2atnlh3 t271 = gm_l3;
        gm_tmun1frmr8p8u t272;
        GM_ST(uint8_t, (uint8_t *)&t272 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t272 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t272 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t272 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t272 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t272 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t272 + 0), ((uint8_t)32ULL));
        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t272 + 8), t270);
        void * t273 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t267, &t272, t271);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t273;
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
__attribute__((aligned(4))) void * gm_f_offset_of_intrinsic_un7ah9l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_offset_of_intrinsic_un7ah9l F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_b16_8 gm_l5; /* field */
    uint8_t gm_l6; /* ok */
    gm_t08olq97rscn3 gm_l8; /* f */
    gm_b16_8 gm_l9; /* fields */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 1253u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l13;
    gm_th2lqbo77pvsc gm_l14;
    gm_tbccvikg6b96e gm_l15;
    gm_b16_8 gm_l16;
    void * t11 = gm_l0;
    gm_b16_8 t12 = gm_l1;
    gm_b16_8 t13 = gm_l2;
    gm_tl874t2atnlh3 t14 = gm_l3;
    gm_tkn42u7na3t81 t15 = gm_f_intrinsic_type_arg_r5v6eil((void *)NULL, cx, NULL, t11, t12, t13, ((uint64_t)0ULL), t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
    if (t16) {
        gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l13));
        gm_l4 = t17;
    } else {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        gm_tl874t2atnlh3 t20 = gm_l3;
        void * t21 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
    }
    void * t22 = gm_l0;
    gm_b16_8 t23 = gm_l1;
    gm_t88rcucg1b7uk t24 = gm_l4;
    gm_tl874t2atnlh3 t25 = gm_l3;
    uint8_t t26 = gm_f_layout_pending_6448s71((void *)NULL, cx, NULL, t22, t23, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t26) {
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, ((uint8_t *)t27));
        gm_tl874t2atnlh3 t29 = gm_l3;
        void * t30 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t30;
        goto gm_fret;
    }
    gm_b16_8 t31;
    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(0));
    gm_l5 = t31;
    gm_l6 = ((uint8_t)0);
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t33 = (t32 > ((uint64_t)1ULL));
    if (t33) {
        {
            {
                void * t34 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t34) + (uintptr_t)((uint64_t)1ULL) * 152) + 0));
                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                if (!t37) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l7), ((((uint8_t *)t34) + (uintptr_t)((uint64_t)1ULL) * 152) + 8), 96);
                {
                    {
                        uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)&F.l7) + 8) + 0));
                        uint8_t t39 = (uint8_t)(t38 == ((uint8_t)6ULL));
                        if (!t39) {
                            goto gm_lb4;
                        }
                        memmove(((uint8_t *)&gm_l8), ((((uint8_t *)&F.l7) + 8) + 8), 32);
                        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                        gm_l5 = t40;
                        gm_l6 = ((uint8_t)1);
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
    }
    uint8_t t41 = gm_l6;
    uint8_t t42 = (uint8_t)!t41;
    if (t42) {
        void * t43 = gm_l0;
        gm_tl874t2atnlh3 t44 = gm_l3;
        gm_b16_8 t45;
        GM_ST(void *, (uint8_t *)&t45, (void *)(gm_s0hlhgvgnhpal));
        GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(59));
        gm_b0_1 t46 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t43, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t47 = gm_l0;
        void * t48 = GM_LD(void *, ((uint8_t *)t47));
        gm_tl874t2atnlh3 t49 = gm_l3;
        void * t50 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t48, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t50;
        goto gm_fret;
    }
    {
        void * t51 = gm_l0;
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        gm_t88rcucg1b7uk t53 = gm_l4;
        gm_f_struct_fields_chqu3it((void *)&gm_l14, t52, GM_CONV(gm_csguankko4lmhd, t53));
    }
    uint8_t t54 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
    if (t54) {
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
        gm_l9 = t55;
    } else {
        void * t56 = gm_l0;
        gm_tl874t2atnlh3 t57 = gm_l3;
        void * t58 = gm_l0;
        gm_t88rcucg1b7uk t59 = gm_l4;
        gm_b16_8 t60 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t61 = gm_l5;
        gm_t6j6smj7qoctu t62;
        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t60);
        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 16), t61);
        gm_b16_8 t63 = gm_f_format_lc07prd((void *)NULL, cx, NULL, &t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
        gm_b0_1 t65 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t56, t57, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t66 = gm_l0;
        void * t67 = GM_LD(void *, ((uint8_t *)t66));
        gm_tl874t2atnlh3 t68 = gm_l3;
        void * t69 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t67, t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t69;
        goto gm_fret;
    }
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
    gm_l10 = t70;
    {
        for (;;) {
            uint64_t t71 = gm_l11;
            uint64_t t72 = gm_l10;
            uint8_t t73 = (t71 < t72);
            if (!t73) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t74 = gm_l11;
                        gm_l12 = t74;
                        void * t75 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t77 = gm_l12;
                        gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t75) + (uintptr_t)t77 * 40));
                        gm_b16_8 t79 = gm_l5;
                        uint8_t t80 = (gm_eq0iqiubfm7e(((uint8_t *)&t78), ((uint8_t *)&t79)));
                        if (t80) {
                            void * t81 = gm_l0;
                            void * t82 = GM_LD(void *, ((uint8_t *)t81));
                            void * t83 = (void *)(((uint8_t *)t82) + 8);
                            gm_t88rcucg1b7uk t84 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t85 = gm_l0;
                            void * t86 = GM_LD(void *, ((uint8_t *)t85));
                            gm_t88rcucg1b7uk t87 = gm_l4;
                            gm_f_layout_a5ovnrm((void *)&gm_l15, (void *)NULL, cx, NULL, t86, t87);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 16));
                            gm_l16 = t88;
                            void * t89 = GM_LD(void *, ((uint8_t *)&gm_l16));
                            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint64_t t91 = gm_l12;
                            if ((uintptr_t)t91 >= (uintptr_t)(t90)) gm_trap_index((uintptr_t)t91, t90, gm_srcruugaa9g5kd5, 718, 69);
                            uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)t89) + (uintptr_t)t91 * 8));
                            gm_tbci5ospk5nnn t93;
                            gm_f_from_u64_ud13q5v((void *)&t93, (void *)NULL, cx, NULL, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tl874t2atnlh3 t94 = gm_l3;
                            gm_tmun1frmr8p8u t95;
                            GM_ST(uint8_t, (uint8_t *)&t95 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t95 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t95 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t95 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t95 + 8), t93);
                            void * t96 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t84, &t95, t94);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t96;
                            goto gm_fret;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 716, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t97 = gm_l11;
            uint64_t r98; bool o99 = __builtin_add_overflow(t97, ((uint64_t)1ULL), &r98);
            uint64_t t100 = r98;
            gm_l11 = t100;
        }
    }
gm_lb5:;
    {
        void * t101 = gm_l0;
        gm_tl874t2atnlh3 t102 = gm_l3;
        void * t103 = gm_l0;
        gm_t88rcucg1b7uk t104 = gm_l4;
        gm_b16_8 t105 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t103, t104);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t106 = gm_l5;
        gm_t6j6smj7qoctu t107;
        GM_ST(gm_b16_8, ((uint8_t *)&t107 + 0), t105);
        GM_ST(gm_b16_8, ((uint8_t *)&t107 + 16), t106);
        gm_b16_8 t108 = gm_f_format_lc07prd((void *)NULL, cx, NULL, &t107);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
        gm_b0_1 t110 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t101, t102, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t111 = gm_l0;
    void * t112 = GM_LD(void *, ((uint8_t *)t111));
    gm_tl874t2atnlh3 t113 = gm_l3;
    void * t114 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t112, t113);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t114;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_prefetch_intrinsic_ndfa4ud(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_prefetch_intrinsic_ndfa4ud F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l4; /* v */
    gm_t88rcucg1b7uk gm_l5; /* t */
    GM_STACK_CHECK(&F, 601u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    gm_t53at80pfdus3 gm_l8;
    {
        {
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t12 = ((t11 == ((uint64_t)1ULL)));
            if (!t12) {
                goto gm_lb2;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcruugaa9g5kd5, 397, 45);
                uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
                if (!t16) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            void * t17 = gm_l0;
            void * t18 = (void *)((uint8_t *)&F.l3);
            gm_tkn42u7na3t81 t19;
            memset(&t19, 0, sizeof t19);
            void * t20 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t17, t18, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
            void * t21 = gm_l0;
            void * t22 = (void *)(((uint8_t *)t21) + 96);
            void * t23 = gm_l0;
            void * t24 = GM_LD(void *, ((uint8_t *)t23));
            void * t25 = gm_l4;
            gm_t88rcucg1b7uk t26 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t25));
            gm_t88rcucg1b7uk t27 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t22, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t27;
            {
                {
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, ((uint8_t *)t28));
                    void * t30 = (void *)(((uint8_t *)t29) + 8);
                    gm_t88rcucg1b7uk t31 = gm_l5;
                    uint8_t t32 = gm_f_is_error_8k27gd1(t30, GM_CONV(gm_csguankko4lmhd, t31));
                    uint8_t t33 = (uint8_t)!t32;
                    if (!t33) {
                        goto gm_lb4;
                    }
                    void * t34 = gm_l0;
                    void * t35 = GM_LD(void *, ((uint8_t *)t34));
                    void * t36 = (void *)(((uint8_t *)t35) + 8);
                    gm_t88rcucg1b7uk t37 = gm_l5;
                    gm_f_kind_jcnt4hm((void *)&gm_l8, t36, GM_CONV(gm_csguankko4lmhd, t37));
                    {
                        {
                            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)8ULL));
                            if (!t39) {
                                goto gm_lb6;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)9ULL));
                            if (!t41) {
                                goto gm_lb7;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)7ULL));
                            if (!t43) {
                                goto gm_lb8;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb8:;
                        {
                            gm_l7 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb9:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 400, 41);
                    }
gm_lb5:;
                    uint8_t t44 = gm_l7;
                    if (!t44) {
                        goto gm_lb4;
                    }
                    void * t45 = gm_l0;
                    gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 80));
                    void * t47 = gm_l0;
                    gm_t88rcucg1b7uk t48 = gm_l5;
                    gm_b16_8 t49 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t47, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t50;
                    GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t49);
                    gm_b16_8 t51 = gm_f_format_dsemf9s((void *)NULL, cx, NULL, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                    gm_b0_1 t53 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t45, t46, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                gm_trqfvmjtt4sij t54;
                gm_f_list_ir0h3tc_2((void *)&t54, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t54;
            }
            {
                void * t55 = (void *)((uint8_t *)&F.l6);
                void * t56 = gm_l4;
                gm_trcmmd12cefb1 t57;
                GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t57 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t57 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t57 + 8), t56);
                gm_b0_1 t58 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t55, &t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t59 = gm_l0;
            void * t60 = GM_LD(void *, ((uint8_t *)t59));
            gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
            gm_tl874t2atnlh3 t62 = gm_l2;
            void * t63 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t60, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t63;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t64 = gm_l0;
    gm_tl874t2atnlh3 t65 = gm_l2;
    gm_b16_8 t66;
    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_sqkk84ckt4rm6));
    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(45));
    gm_b0_1 t67 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t64, t65, t66);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t68 = gm_l0;
    void * t69 = GM_LD(void *, ((uint8_t *)t68));
    gm_tl874t2atnlh3 t70 = gm_l2;
    void * t71 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t69, t70);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t71;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_stack_size_intrinsic_vvuksus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_stack_size_intrinsic_vvuksus F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l4; /* f */
    uint32_t gm_l5; /* id */
    uint64_t gm_l6; /* n */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l7;
    {
        {
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t7 = ((t6 == ((uint64_t)1ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t9, gm_srcruugaa9g5kd5, 908, 45);
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t8) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            void * t12 = gm_l0;
            void * t13 = (void *)((uint8_t *)&F.l3);
            gm_tkn42u7na3t81 t14;
            memset(&t14, 0, sizeof t14);
            void * t15 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t12, t13, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t15;
            {
                {
                    void * t16 = gm_l4;
                    uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)25ULL));
                    if (!t18) {
                        goto gm_lb4;
                    }
                    uint32_t t19 = GM_LD(uint32_t, ((((uint8_t *)t16) + 8) + 8));
                    gm_l5 = t19;
                    void * t20 = gm_l0;
                    void * t21 = GM_LD(void *, ((uint8_t *)t20));
                    uint32_t t22 = gm_l5;
                    gm_tl874t2atnlh3 t23 = gm_l2;
                    gm_tf5srh4mp4b3i t24 = gm_f_stack_size_0gijrqq((void *)NULL, cx, NULL, t21, t22, t23);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t24;
                    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
                    if (t25) {
                        uint64_t t26 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                        gm_l6 = t26;
                    } else {
                        void * t27 = gm_l0;
                        void * t28 = GM_LD(void *, ((uint8_t *)t27));
                        gm_tl874t2atnlh3 t29 = gm_l2;
                        void * t30 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t28, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t30;
                        goto gm_fret;
                    }
                    {
                        void * t31 = gm_l0;
                        void * t32 = GM_LD(void *, ((uint8_t *)t31));
                        void * t33 = (void *)(((uint8_t *)t32) + 8);
                        gm_t88rcucg1b7uk t34 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t33);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t35 = gm_l6;
                        gm_tbci5ospk5nnn t36;
                        gm_f_from_u64_ud13q5v((void *)&t36, (void *)NULL, cx, NULL, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t37 = gm_l2;
                        gm_tmun1frmr8p8u t38;
                        GM_ST(uint8_t, (uint8_t *)&t38 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t38 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t38 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t38 + 8), t36);
                        void * t39 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t34, &t38, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t39;
                        goto gm_fret;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            void * t40 = gm_l0;
            void * t41 = GM_LD(void *, ((uint8_t *)t40));
            void * t42 = (void *)(((uint8_t *)t41) + 8);
            void * t43 = gm_l4;
            gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t43));
            uint8_t t45 = gm_f_is_error_8k27gd1(t42, GM_CONV(gm_csguankko4lmhd, t44));
            uint8_t t46 = (uint8_t)!t45;
            if (t46) {
                void * t47 = gm_l0;
                void * t48 = gm_l4;
                gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 72));
                gm_b16_8 t50;
                GM_ST(void *, (uint8_t *)&t50, (void *)(gm_smpb7l3te3i8n));
                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(51));
                gm_b0_1 t51 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t47, t49, t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t52 = gm_l0;
            void * t53 = GM_LD(void *, ((uint8_t *)t52));
            gm_tl874t2atnlh3 t54 = gm_l2;
            void * t55 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t55;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t56 = gm_l0;
    gm_tl874t2atnlh3 t57 = gm_l2;
    gm_b16_8 t58;
    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sn449k8j7bj3v));
    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(50));
    gm_b0_1 t59 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t56, t57, t58);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t60 = gm_l0;
    void * t61 = GM_LD(void *, ((uint8_t *)t60));
    gm_tl874t2atnlh3 t62 = gm_l2;
    void * t63 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t61, t62);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t63;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_sys_intrinsic_abk2fag(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_sys_intrinsic_abk2fag F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_tjbmaq4d1oucg gm_l2; /* sig */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_t88rcucg1b7uk gm_l10; /* t */
    void * gm_l11; /* v */
    GM_STACK_CHECK(&F, 734u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
    uint8_t t13 = (!(t11 == t12));
    if (t13) {
        void * t14 = gm_l0;
        gm_tl874t2atnlh3 t15 = gm_l4;
        gm_b16_8 t16 = gm_l1;
        uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
        gm_t3877pk7lv748 t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t16);
        GM_ST(uint64_t, ((uint8_t *)&t18 + 16), t17);
        gm_b16_8 t19 = gm_f_format_c6vg145((void *)NULL, cx, NULL, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b0_1 t21 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t14, t15, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, ((uint8_t *)t22));
        gm_tl874t2atnlh3 t24 = gm_l4;
        void * t25 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t25;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_vp1djv1_2((void *)&t26, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t26;
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l6 = t27;
    {
        for (;;) {
            uint64_t t28 = gm_l7;
            uint64_t t29 = gm_l6;
            uint8_t t30 = (t28 < t29);
            if (!t30) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t31 = gm_l7;
                        gm_l8 = t31;
                        {
                            {
                                {
                                    void * t32 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t34 = gm_l8;
                                    uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t32) + (uintptr_t)t34 * 152) + 0));
                                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)0ULL));
                                    if (!t36) {
                                        goto gm_lb7;
                                    }
                                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t32) + (uintptr_t)t34 * 152) + 8), 96);
                                }
                                {
                                    {
                                        gm_t9qkh0rsooc8d t37 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)a2));
                                        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                                        uint8_t t39 = (uint8_t)((t38 == ((uint8_t)47ULL)));
                                        if (!t39) {
                                            goto gm_lb9;
                                        }
                                        uint64_t t40 = gm_l8;
                                        uint8_t t41 = ((t40 == ((uint64_t)0ULL)));
                                        if (!t41) {
                                            goto gm_lb9;
                                        }
                                        void * t42 = (void *)((uint8_t *)&F.l5);
                                        void * t43 = gm_l0;
                                        void * t44 = (void *)((uint8_t *)&F.l9);
                                        gm_t9qkh0rsooc8d t45;
                                        GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)47ULL));
                                        void * t46 = gm_f_thread_entry_arg_ntrv19l((void *)NULL, cx, NULL, t43, t44);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t47 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t42, &(*(gm_th7vjdre624ls *)((uint8_t *)t46)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                void * t48 = GM_LD(void *, (((uint8_t *)a2) + 8));
                                uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
                                uint64_t t50 = gm_l8;
                                if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcruugaa9g5kd5, 594, 14);
                                gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t48) + (uintptr_t)t50 * 4));
                                gm_l10 = t51;
                                void * t52 = gm_l0;
                                void * t53 = (void *)((uint8_t *)&F.l9);
                                gm_t88rcucg1b7uk t54 = gm_l10;
                                gm_tkn42u7na3t81 t55;
                                GM_ST(uint8_t, (uint8_t *)&t55 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t55 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t55), t54);
                                ((uint8_t *)&t55)[4] = 1;
                                void * t56 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t52, t53, t55);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l11 = t56;
                                {
                                    void * t57 = (void *)((uint8_t *)&F.l5);
                                    void * t58 = gm_l0;
                                    void * t59 = gm_l11;
                                    gm_t88rcucg1b7uk t60 = gm_l10;
                                    void * t61 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t58, t59, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t62 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t57, &(*(gm_th7vjdre624ls *)((uint8_t *)t61)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t63 = gm_l0;
                            void * t64 = GM_LD(void *, ((uint8_t *)t63));
                            gm_tl874t2atnlh3 t65 = gm_l4;
                            void * t66 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t66;
                            goto gm_fret;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 588, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l7;
            uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
            uint64_t t70 = r68;
            gm_l7 = t70;
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t71 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a2) + 24));
        gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)a2));
        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_t8588ma2cr9d7 t74;
        GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
        GM_ST(uint8_t, (uint8_t *)&t74 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t74 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t74 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)76ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t74 + 4), t72);
        gm_t9q8lhljes74c t75;
        GM_ST(uint32_t, (uint8_t *)&t75 + 12, 0);
        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t75 + 0), t74);
        GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t73);
        gm_tl874t2atnlh3 t76 = gm_l4;
        gm_tmun1frmr8p8u t77;
        GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t77 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t77 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t77 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)32ULL));
        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t77 + 8), t75);
        void * t78 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t71, &t77, t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t78;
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
__attribute__((aligned(4))) void gm_f_sys_sig_281pr5s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_sys_sig_281pr5s F;
    void * gm_l0; /* tys */
    gm_b16_8 gm_l1; /* name */
    gm_t88rcucg1b7uk gm_l2; /* i64_ty */
    gm_t88rcucg1b7uk gm_l3; /* u64_ty */
    gm_t88rcucg1b7uk gm_l4; /* u32_ty */
    gm_t88rcucg1b7uk gm_l5; /* u16_ty */
    gm_t88rcucg1b7uk gm_l6; /* u8_ty */
    gm_t88rcucg1b7uk gm_l7; /* buf */
    gm_t88rcucg1b7uk gm_l8; /* string_ty */
    gm_t88rcucg1b7uk gm_l9; /* raw */
    gm_t88rcucg1b7uk gm_l10; /* unit */
    gm_t88rcucg1b7uk gm_l11; /* stat_buf */
    gm_b16_8 gm_l12; /* none */
    gm_taari1s0m51a7 gm_l13; /* found */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l17; /* op */
    gm_t9qkh0rsooc8d gm_l18; /* op */
    gm_t88rcucg1b7uk gm_l19; /* strs */
    GM_STACK_CHECK(&F, 4359u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t33n0l69h606q gm_l20;
    {
        void * t64 = gm_l0;
        gm_t88rcucg1b7uk t65 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t64, ((uint8_t)1), ((uint16_t)64ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t65;
        void * t66 = gm_l0;
        gm_t88rcucg1b7uk t67 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t66, ((uint8_t)0), ((uint16_t)64ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t67;
        void * t68 = gm_l0;
        gm_t88rcucg1b7uk t69 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t68, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t69;
        void * t70 = gm_l0;
        gm_t88rcucg1b7uk t71 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t70, ((uint8_t)0), ((uint16_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t71;
        void * t72 = gm_l0;
        gm_t88rcucg1b7uk t73 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t72, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t73;
        void * t74 = gm_l0;
        void * t75 = gm_l0;
        gm_t88rcucg1b7uk t76 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t75, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbngattl1fo51 t77;
        GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t77 + 4), t76);
        gm_t53at80pfdus3 t78;
        memset(&t78, 0, sizeof t78);
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)10ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t78 + 8), t77);
        gm_t88rcucg1b7uk t79 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t74, &t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t79;
        void * t80 = gm_l0;
        gm_t88rcucg1b7uk t81 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t80);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t81;
        void * t82 = gm_l0;
        gm_t53at80pfdus3 t83;
        memset(&t83, 0, sizeof t83);
        GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)7ULL));
        gm_t88rcucg1b7uk t84 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t82, &t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t84;
        void * t85 = gm_l0;
        gm_t88rcucg1b7uk t86 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t86;
        void * t87 = gm_l0;
        gm_t88rcucg1b7uk t88 = gm_l2;
        gm_tbngattl1fo51 t89;
        GM_ST(uint8_t, (uint8_t *)&t89 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t89 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t89 + 4), t88);
        gm_t53at80pfdus3 t90;
        memset(&t90, 0, sizeof t90);
        GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)10ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t90 + 8), t89);
        gm_t88rcucg1b7uk t91 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t87, &t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t91;
        gm_b16_8 t92 = gm_f_empty_slice_rcd2jln();
        gm_l12 = t92;
        gm_taari1s0m51a7 t93;
        memset(&t93, 0, sizeof t93);
        gm_l13 = t93;
        gm_t9qkh0rsooc8d t94;
        GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)0ULL));
        gm_t9qkh0rsooc8d t95;
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)1ULL));
        gm_t9qkh0rsooc8d t96;
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)2ULL));
        gm_t9qkh0rsooc8d t97;
        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t98;
        GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)4ULL));
        gm_t9qkh0rsooc8d t99;
        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)5ULL));
        gm_t9qkh0rsooc8d t100;
        GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)6ULL));
        gm_t9qkh0rsooc8d t101;
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t102;
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)8ULL));
        gm_t9qkh0rsooc8d t103;
        GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t104;
        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)10ULL));
        gm_t9qkh0rsooc8d t105;
        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t106;
        GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t107;
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)13ULL));
        gm_t9qkh0rsooc8d t108;
        GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)14ULL));
        gm_t9qkh0rsooc8d t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)15ULL));
        gm_t9qkh0rsooc8d t110;
        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)16ULL));
        gm_t9qkh0rsooc8d t111;
        GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)17ULL));
        gm_t9qkh0rsooc8d t112;
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)18ULL));
        gm_t9qkh0rsooc8d t113;
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)19ULL));
        gm_t9qkh0rsooc8d t114;
        GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)20ULL));
        gm_t9qkh0rsooc8d t115;
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)21ULL));
        gm_t9qkh0rsooc8d t116;
        GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)22ULL));
        gm_t9qkh0rsooc8d t117;
        GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)23ULL));
        gm_t9qkh0rsooc8d t118;
        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)24ULL));
        gm_t9qkh0rsooc8d t119;
        GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)25ULL));
        gm_t9qkh0rsooc8d t120;
        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)26ULL));
        gm_t9qkh0rsooc8d t121;
        GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)27ULL));
        gm_t9qkh0rsooc8d t122;
        GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)28ULL));
        gm_t9qkh0rsooc8d t123;
        GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)29ULL));
        gm_t9qkh0rsooc8d t124;
        GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)30ULL));
        gm_t9qkh0rsooc8d t125;
        GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)31ULL));
        gm_t9qkh0rsooc8d t126;
        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)32ULL));
        gm_t9qkh0rsooc8d t127;
        GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)33ULL));
        gm_t9qkh0rsooc8d t128;
        GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)34ULL));
        gm_t9qkh0rsooc8d t129;
        GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)35ULL));
        gm_t9qkh0rsooc8d t130;
        GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)36ULL));
        gm_t9qkh0rsooc8d t131;
        GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)37ULL));
        gm_t9qkh0rsooc8d t132;
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)38ULL));
        gm_t9qkh0rsooc8d t133;
        GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)39ULL));
        gm_t9qkh0rsooc8d t134;
        GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)40ULL));
        gm_t9qkh0rsooc8d t135;
        GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)41ULL));
        gm_t9qkh0rsooc8d t136;
        GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)42ULL));
        gm_t9qkh0rsooc8d t137;
        GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)43ULL));
        gm_t9qkh0rsooc8d t138;
        GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)44ULL));
        gm_t9qkh0rsooc8d t139;
        GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)45ULL));
        gm_t9qkh0rsooc8d t140;
        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)46ULL));
        gm_t9qkh0rsooc8d t141;
        GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)47ULL));
        gm_t9qkh0rsooc8d t142;
        GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)48ULL));
        gm_t9qkh0rsooc8d t143;
        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)49ULL));
        gm_t9qkh0rsooc8d t144;
        GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)50ULL));
        gm_t9qkh0rsooc8d t145;
        GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)51ULL));
        gm_t9qkh0rsooc8d t146;
        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)52ULL));
        gm_t9qkh0rsooc8d t147;
        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)53ULL));
        gm_t9qkh0rsooc8d t148;
        GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t149;
        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)55ULL));
        gm_t5kdmrivid97p t150;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 0), t94);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 1), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 2), t96);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 3), t97);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 4), t98);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 5), t99);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 6), t100);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 7), t101);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 8), t102);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 9), t103);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 10), t104);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 11), t105);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 12), t106);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 13), t107);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 14), t108);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 15), t109);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 16), t110);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 17), t111);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 18), t112);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 19), t113);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 20), t114);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 21), t115);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 22), t116);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 23), t117);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 24), t118);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 25), t119);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 26), t120);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 27), t121);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 28), t122);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 29), t123);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 30), t124);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 31), t125);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 32), t126);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 33), t127);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 34), t128);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 35), t129);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 36), t130);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 37), t131);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 38), t132);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 39), t133);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 40), t134);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 41), t135);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 42), t136);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 43), t137);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 44), t138);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 45), t139);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 46), t140);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 47), t141);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 48), t142);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 49), t143);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 50), t144);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 51), t145);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 52), t146);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 53), t147);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 54), t148);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t150 + 55), t149);
        F.l14 = t150;
    }
    {
        void * t151 = (void *)((uint8_t *)&F.l14);
        uint64_t t152 = ((uintptr_t)((uint64_t)56ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t153;
        GM_ST(void *, (uint8_t *)&t153, (void *)(((uint8_t *)t151 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(t152));
        gm_l15 = t153;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t154 = gm_l16;
                uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t156 = (t154 < t155);
                if (!t156) {
                    goto gm_lb1;
                }
                {
                    void * t157 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t159 = gm_l16;
                    {
                        {
                            gm_t9qkh0rsooc8d t160 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t157) + (uintptr_t)t159 * 1));
                            gm_l17 = t160;
                            gm_t9qkh0rsooc8d t161 = gm_l17;
                            gm_b16_8 t162 = gm_f_sys_name_pcdoujk(t161);
                            gm_b16_8 t163 = gm_l1;
                            uint8_t t164 = (gm_eq0iqiubfm7e(((uint8_t *)&t162), ((uint8_t *)&t163)));
                            if (t164) {
                                gm_t9qkh0rsooc8d t165 = gm_l17;
                                gm_taari1s0m51a7 t166;
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t166), t165);
                                ((uint8_t *)&t166)[1] = 1;
                                gm_l13 = t166;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 514, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t167 = gm_l16;
                uint64_t r168; bool o169 = __builtin_add_overflow(t167, ((uint64_t)1ULL), &r168);
                uint64_t t170 = r168;
                gm_l16 = t170;
            }
        }
gm_lb1:;
        uint8_t t171 = (uint8_t)((((uint8_t *)&gm_l13))[1] != 0);
        if (t171) {
            gm_t9qkh0rsooc8d t172 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l13));
            gm_l18 = t172;
        } else {
            memset(&(*(gm_t33n0l69h606q *)gm_out), 0, sizeof (*(gm_t33n0l69h606q *)gm_out));
            goto gm_fdone;
        }
        {
            {
                {
                    uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t174 = (uint8_t)(t173 == ((uint8_t)0ULL));
                    if (!t174) {
                        goto gm_lb7;
                    }
                    {
                        gm_t88rcucg1b7uk t175 = gm_l7;
                        gm_t9qkh0rsooc8d t176;
                        GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)0ULL));
                        gm_b16_8 t177 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t175);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t178 = gm_l2;
                        gm_tjbmaq4d1oucg t179;
                        GM_ST(uint8_t, (uint8_t *)&t179 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t179 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t179 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t179 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t179 + 0), t176);
                        GM_ST(gm_b16_8, ((uint8_t *)&t179 + 8), t177);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t179 + 24), t178);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t179);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t181 = (uint8_t)(t180 == ((uint8_t)1ULL));
                    if (!t181) {
                        goto gm_lb8;
                    }
                    {
                        gm_b16_8 t182 = gm_l12;
                        gm_t88rcucg1b7uk t183 = gm_l3;
                        gm_t9qkh0rsooc8d t184;
                        GM_ST(uint8_t, ((uint8_t *)&t184 + 0), ((uint8_t)1ULL));
                        gm_tjbmaq4d1oucg t185;
                        GM_ST(uint8_t, (uint8_t *)&t185 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t185 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t185 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t185 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t185 + 0), t184);
                        GM_ST(gm_b16_8, ((uint8_t *)&t185 + 8), t182);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t185 + 24), t183);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t185);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t187 = (uint8_t)(t186 == ((uint8_t)2ULL));
                    if (!t187) {
                        goto gm_lb9;
                    }
                    {
                        gm_b16_8 t188 = gm_l12;
                        gm_t88rcucg1b7uk t189 = gm_l2;
                        gm_t9qkh0rsooc8d t190;
                        GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)2ULL));
                        gm_tjbmaq4d1oucg t191;
                        GM_ST(uint8_t, (uint8_t *)&t191 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t191 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t191 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t191 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t191 + 0), t190);
                        GM_ST(gm_b16_8, ((uint8_t *)&t191 + 8), t188);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t191 + 24), t189);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t191);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t193 = (uint8_t)(t192 == ((uint8_t)3ULL));
                    if (!t193) {
                        goto gm_lb10;
                    }
                    {
                        gm_t88rcucg1b7uk t194 = gm_l3;
                        gm_t9qkh0rsooc8d t195;
                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)3ULL));
                        gm_b16_8 t196 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t194);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t197 = gm_l10;
                        gm_tjbmaq4d1oucg t198;
                        GM_ST(uint8_t, (uint8_t *)&t198 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t198 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t198 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t198 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t198 + 0), t195);
                        GM_ST(gm_b16_8, ((uint8_t *)&t198 + 8), t196);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t198 + 24), t197);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t198);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t200 = (uint8_t)(t199 == ((uint8_t)4ULL));
                    if (!t200) {
                        goto gm_lb11;
                    }
                    {
                        gm_t88rcucg1b7uk t201 = gm_l7;
                        gm_t9qkh0rsooc8d t202;
                        GM_ST(uint8_t, ((uint8_t *)&t202 + 0), ((uint8_t)4ULL));
                        gm_b16_8 t203 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t201);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t204 = gm_l10;
                        gm_tjbmaq4d1oucg t205;
                        GM_ST(uint8_t, (uint8_t *)&t205 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t205 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t205 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t205 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t205 + 0), t202);
                        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 8), t203);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t205 + 24), t204);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t205);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb11:;
                {
                    uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)5ULL));
                    if (!t207) {
                        goto gm_lb12;
                    }
                    {
                        gm_t88rcucg1b7uk t208 = gm_l8;
                        gm_t88rcucg1b7uk t209 = gm_l4;
                        gm_t9qkh0rsooc8d t210;
                        GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)5ULL));
                        gm_b16_8 t211 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t208, t209);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t212 = gm_l2;
                        gm_tjbmaq4d1oucg t213;
                        GM_ST(uint8_t, (uint8_t *)&t213 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t213 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t213 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t213 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t213 + 0), t210);
                        GM_ST(gm_b16_8, ((uint8_t *)&t213 + 8), t211);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t213 + 24), t212);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t213);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t215 = (uint8_t)(t214 == ((uint8_t)6ULL));
                    if (!t215) {
                        goto gm_lb13;
                    }
                    {
                        gm_t88rcucg1b7uk t216 = gm_l2;
                        gm_t9qkh0rsooc8d t217;
                        GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)6ULL));
                        gm_b16_8 t218 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t216);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t219 = gm_l2;
                        gm_tjbmaq4d1oucg t220;
                        GM_ST(uint8_t, (uint8_t *)&t220 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t220 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t220 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t220 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t220 + 0), t217);
                        GM_ST(gm_b16_8, ((uint8_t *)&t220 + 8), t218);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t220 + 24), t219);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t220);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    uint8_t t221 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)7ULL));
                    if (!t222) {
                        goto gm_lb14;
                    }
                    {
                        gm_t88rcucg1b7uk t223 = gm_l2;
                        gm_t88rcucg1b7uk t224 = gm_l7;
                        gm_t9qkh0rsooc8d t225;
                        GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)7ULL));
                        gm_b16_8 t226 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t223, t224);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t227 = gm_l2;
                        gm_tjbmaq4d1oucg t228;
                        GM_ST(uint8_t, (uint8_t *)&t228 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t228 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t228 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t228 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t228 + 0), t225);
                        GM_ST(gm_b16_8, ((uint8_t *)&t228 + 8), t226);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t228 + 24), t227);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t228);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb14:;
                {
                    uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t230 = (uint8_t)(t229 == ((uint8_t)8ULL));
                    if (!t230) {
                        goto gm_lb15;
                    }
                    {
                        gm_t88rcucg1b7uk t231 = gm_l2;
                        gm_t88rcucg1b7uk t232 = gm_l8;
                        gm_t9qkh0rsooc8d t233;
                        GM_ST(uint8_t, ((uint8_t *)&t233 + 0), ((uint8_t)8ULL));
                        gm_b16_8 t234 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t231, t232);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t235 = gm_l2;
                        gm_tjbmaq4d1oucg t236;
                        GM_ST(uint8_t, (uint8_t *)&t236 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t236 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t236 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t236 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t236 + 0), t233);
                        GM_ST(gm_b16_8, ((uint8_t *)&t236 + 8), t234);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t236 + 24), t235);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t236);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb15:;
                {
                    uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t238 = (uint8_t)(t237 == ((uint8_t)9ULL));
                    if (!t238) {
                        goto gm_lb16;
                    }
                    {
                        gm_t88rcucg1b7uk t239 = gm_l2;
                        gm_t88rcucg1b7uk t240 = gm_l2;
                        gm_t88rcucg1b7uk t241 = gm_l4;
                        gm_t9qkh0rsooc8d t242;
                        GM_ST(uint8_t, ((uint8_t *)&t242 + 0), ((uint8_t)9ULL));
                        gm_b16_8 t243 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t239, t240, t241);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t244 = gm_l2;
                        gm_tjbmaq4d1oucg t245;
                        GM_ST(uint8_t, (uint8_t *)&t245 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t245 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t245 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t245 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t245 + 0), t242);
                        GM_ST(gm_b16_8, ((uint8_t *)&t245 + 8), t243);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t245 + 24), t244);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t245);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb16:;
                {
                    uint8_t t246 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t247 = (uint8_t)(t246 == ((uint8_t)10ULL));
                    if (!t247) {
                        goto gm_lb17;
                    }
                    {
                        gm_t88rcucg1b7uk t248 = gm_l8;
                        gm_t88rcucg1b7uk t249 = gm_l11;
                        gm_t9qkh0rsooc8d t250;
                        GM_ST(uint8_t, ((uint8_t *)&t250 + 0), ((uint8_t)10ULL));
                        gm_b16_8 t251 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t248, t249);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t252 = gm_l2;
                        gm_tjbmaq4d1oucg t253;
                        GM_ST(uint8_t, (uint8_t *)&t253 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t253 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t253 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t253 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t253 + 0), t250);
                        GM_ST(gm_b16_8, ((uint8_t *)&t253 + 8), t251);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t253 + 24), t252);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t253);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb17:;
                {
                    uint8_t t254 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t255 = (uint8_t)(t254 == ((uint8_t)11ULL));
                    if (!t255) {
                        goto gm_lb18;
                    }
                    {
                        gm_t88rcucg1b7uk t256 = gm_l8;
                        gm_t9qkh0rsooc8d t257;
                        GM_ST(uint8_t, ((uint8_t *)&t257 + 0), ((uint8_t)11ULL));
                        gm_b16_8 t258 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t256);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t259 = gm_l2;
                        gm_tjbmaq4d1oucg t260;
                        GM_ST(uint8_t, (uint8_t *)&t260 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t260 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t260 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t260 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t260 + 0), t257);
                        GM_ST(gm_b16_8, ((uint8_t *)&t260 + 8), t258);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t260 + 24), t259);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t260);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t261 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t262 = (uint8_t)(t261 == ((uint8_t)12ULL));
                    if (!t262) {
                        goto gm_lb19;
                    }
                    {
                        gm_t88rcucg1b7uk t263 = gm_l8;
                        gm_t88rcucg1b7uk t264 = gm_l8;
                        gm_t9qkh0rsooc8d t265;
                        GM_ST(uint8_t, ((uint8_t *)&t265 + 0), ((uint8_t)12ULL));
                        gm_b16_8 t266 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t263, t264);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t267 = gm_l2;
                        gm_tjbmaq4d1oucg t268;
                        GM_ST(uint8_t, (uint8_t *)&t268 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t268 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t268 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t268 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t268 + 0), t265);
                        GM_ST(gm_b16_8, ((uint8_t *)&t268 + 8), t266);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t268 + 24), t267);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t268);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb19:;
                {
                    uint8_t t269 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t270 = (uint8_t)(t269 == ((uint8_t)13ULL));
                    if (!t270) {
                        goto gm_lb20;
                    }
                    {
                        gm_t88rcucg1b7uk t271 = gm_l8;
                        gm_t9qkh0rsooc8d t272;
                        GM_ST(uint8_t, ((uint8_t *)&t272 + 0), ((uint8_t)13ULL));
                        gm_b16_8 t273 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t271);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t274 = gm_l2;
                        gm_tjbmaq4d1oucg t275;
                        GM_ST(uint8_t, (uint8_t *)&t275 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t275 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t275 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t275 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t275 + 0), t272);
                        GM_ST(gm_b16_8, ((uint8_t *)&t275 + 8), t273);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t275 + 24), t274);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t275);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb20:;
                {
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t277 = (uint8_t)(t276 == ((uint8_t)14ULL));
                    if (!t277) {
                        goto gm_lb21;
                    }
                    {
                        gm_t88rcucg1b7uk t278 = gm_l8;
                        gm_t9qkh0rsooc8d t279;
                        GM_ST(uint8_t, ((uint8_t *)&t279 + 0), ((uint8_t)14ULL));
                        gm_b16_8 t280 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t278);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t281 = gm_l2;
                        gm_tjbmaq4d1oucg t282;
                        GM_ST(uint8_t, (uint8_t *)&t282 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t282 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t282 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t282 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t282 + 0), t279);
                        GM_ST(gm_b16_8, ((uint8_t *)&t282 + 8), t280);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t282 + 24), t281);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t282);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb21:;
                {
                    uint8_t t283 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t284 = (uint8_t)(t283 == ((uint8_t)15ULL));
                    if (!t284) {
                        goto gm_lb22;
                    }
                    {
                        gm_t88rcucg1b7uk t285 = gm_l8;
                        gm_t9qkh0rsooc8d t286;
                        GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)15ULL));
                        gm_b16_8 t287 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t288 = gm_l2;
                        gm_tjbmaq4d1oucg t289;
                        GM_ST(uint8_t, (uint8_t *)&t289 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t289 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t289 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t289 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t289 + 0), t286);
                        GM_ST(gm_b16_8, ((uint8_t *)&t289 + 8), t287);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t289 + 24), t288);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t289);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb22:;
                {
                    uint8_t t290 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t291 = (uint8_t)(t290 == ((uint8_t)16ULL));
                    if (!t291) {
                        goto gm_lb23;
                    }
                    {
                        gm_t88rcucg1b7uk t292 = gm_l2;
                        gm_t88rcucg1b7uk t293 = gm_l7;
                        gm_t9qkh0rsooc8d t294;
                        GM_ST(uint8_t, ((uint8_t *)&t294 + 0), ((uint8_t)16ULL));
                        gm_b16_8 t295 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t292, t293);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t296 = gm_l2;
                        gm_tjbmaq4d1oucg t297;
                        GM_ST(uint8_t, (uint8_t *)&t297 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t297 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t297 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t297 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t297 + 0), t294);
                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 8), t295);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t297 + 24), t296);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t297);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb23:;
                {
                    uint8_t t298 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t299 = (uint8_t)(t298 == ((uint8_t)17ULL));
                    if (!t299) {
                        goto gm_lb24;
                    }
                    {
                        gm_t88rcucg1b7uk t300 = gm_l2;
                        gm_t9qkh0rsooc8d t301;
                        GM_ST(uint8_t, ((uint8_t *)&t301 + 0), ((uint8_t)17ULL));
                        gm_b16_8 t302 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t300);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t303 = gm_l2;
                        gm_tjbmaq4d1oucg t304;
                        GM_ST(uint8_t, (uint8_t *)&t304 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t304 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t304 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t304 + 0), t301);
                        GM_ST(gm_b16_8, ((uint8_t *)&t304 + 8), t302);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t304 + 24), t303);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t304);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t306 = (uint8_t)(t305 == ((uint8_t)18ULL));
                    if (!t306) {
                        goto gm_lb25;
                    }
                    {
                        gm_t88rcucg1b7uk t307 = gm_l8;
                        gm_t88rcucg1b7uk t308 = gm_l11;
                        gm_t9qkh0rsooc8d t309;
                        GM_ST(uint8_t, ((uint8_t *)&t309 + 0), ((uint8_t)18ULL));
                        gm_b16_8 t310 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t307, t308);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t311 = gm_l2;
                        gm_tjbmaq4d1oucg t312;
                        GM_ST(uint8_t, (uint8_t *)&t312 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t312 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t312 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t312 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t312 + 0), t309);
                        GM_ST(gm_b16_8, ((uint8_t *)&t312 + 8), t310);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t312 + 24), t311);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t312);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb25:;
                {
                    uint8_t t313 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t314 = (uint8_t)(t313 == ((uint8_t)19ULL));
                    if (!t314) {
                        goto gm_lb26;
                    }
                    {
                        gm_t88rcucg1b7uk t315 = gm_l2;
                        gm_t88rcucg1b7uk t316 = gm_l3;
                        gm_t9qkh0rsooc8d t317;
                        GM_ST(uint8_t, ((uint8_t *)&t317 + 0), ((uint8_t)19ULL));
                        gm_b16_8 t318 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t315, t316);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t319 = gm_l2;
                        gm_tjbmaq4d1oucg t320;
                        GM_ST(uint8_t, (uint8_t *)&t320 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t320 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t320 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t320 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t320 + 0), t317);
                        GM_ST(gm_b16_8, ((uint8_t *)&t320 + 8), t318);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t320 + 24), t319);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t320);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb26:;
                {
                    uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t322 = (uint8_t)(t321 == ((uint8_t)20ULL));
                    if (!t322) {
                        goto gm_lb27;
                    }
                    {
                        gm_t88rcucg1b7uk t323 = gm_l2;
                        gm_t9qkh0rsooc8d t324;
                        GM_ST(uint8_t, ((uint8_t *)&t324 + 0), ((uint8_t)20ULL));
                        gm_b16_8 t325 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t323);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t326 = gm_l2;
                        gm_tjbmaq4d1oucg t327;
                        GM_ST(uint8_t, (uint8_t *)&t327 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t327 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t327 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t327 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t327 + 0), t324);
                        GM_ST(gm_b16_8, ((uint8_t *)&t327 + 8), t325);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t327 + 24), t326);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t327);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb27:;
                {
                    uint8_t t328 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t329 = (uint8_t)(t328 == ((uint8_t)21ULL));
                    if (!t329) {
                        goto gm_lb28;
                    }
                    {
                        gm_t88rcucg1b7uk t330 = gm_l7;
                        gm_t9qkh0rsooc8d t331;
                        GM_ST(uint8_t, ((uint8_t *)&t331 + 0), ((uint8_t)21ULL));
                        gm_b16_8 t332 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t330);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t333 = gm_l2;
                        gm_tjbmaq4d1oucg t334;
                        GM_ST(uint8_t, (uint8_t *)&t334 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t334 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t334 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t334 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t334 + 0), t331);
                        GM_ST(gm_b16_8, ((uint8_t *)&t334 + 8), t332);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t334 + 24), t333);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t334);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb28:;
                {
                    uint8_t t335 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t336 = (uint8_t)(t335 == ((uint8_t)22ULL));
                    if (!t336) {
                        goto gm_lb29;
                    }
                    {
                        gm_t88rcucg1b7uk t337 = gm_l8;
                        gm_t88rcucg1b7uk t338 = gm_l7;
                        gm_t9qkh0rsooc8d t339;
                        GM_ST(uint8_t, ((uint8_t *)&t339 + 0), ((uint8_t)22ULL));
                        gm_b16_8 t340 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t337, t338);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t341 = gm_l2;
                        gm_tjbmaq4d1oucg t342;
                        GM_ST(uint8_t, (uint8_t *)&t342 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t342 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t342 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t342 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t342 + 0), t339);
                        GM_ST(gm_b16_8, ((uint8_t *)&t342 + 8), t340);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t342 + 24), t341);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t342);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb29:;
                {
                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)23ULL));
                    if (!t344) {
                        goto gm_lb30;
                    }
                    {
                        gm_t88rcucg1b7uk t345 = gm_l8;
                        gm_t88rcucg1b7uk t346 = gm_l7;
                        gm_t9qkh0rsooc8d t347;
                        GM_ST(uint8_t, ((uint8_t *)&t347 + 0), ((uint8_t)23ULL));
                        gm_b16_8 t348 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t345, t346);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t349 = gm_l2;
                        gm_tjbmaq4d1oucg t350;
                        GM_ST(uint8_t, (uint8_t *)&t350 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t350 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t350 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t350 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t350 + 0), t347);
                        GM_ST(gm_b16_8, ((uint8_t *)&t350 + 8), t348);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t350 + 24), t349);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t350);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t351 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t352 = (uint8_t)(t351 == ((uint8_t)24ULL));
                    if (!t352) {
                        goto gm_lb31;
                    }
                    {
                        gm_t88rcucg1b7uk t353 = gm_l8;
                        gm_t88rcucg1b7uk t354 = gm_l8;
                        gm_t9qkh0rsooc8d t355;
                        GM_ST(uint8_t, ((uint8_t *)&t355 + 0), ((uint8_t)24ULL));
                        gm_b16_8 t356 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t353, t354);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t357 = gm_l2;
                        gm_tjbmaq4d1oucg t358;
                        GM_ST(uint8_t, (uint8_t *)&t358 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t358 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t358 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t358 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t358 + 0), t355);
                        GM_ST(gm_b16_8, ((uint8_t *)&t358 + 8), t356);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t358 + 24), t357);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t358);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb31:;
                {
                    uint8_t t359 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t360 = (uint8_t)(t359 == ((uint8_t)25ULL));
                    if (!t360) {
                        goto gm_lb32;
                    }
                    {
                        gm_t88rcucg1b7uk t361 = gm_l8;
                        gm_t88rcucg1b7uk t362 = gm_l4;
                        gm_t9qkh0rsooc8d t363;
                        GM_ST(uint8_t, ((uint8_t *)&t363 + 0), ((uint8_t)25ULL));
                        gm_b16_8 t364 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t361, t362);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t365 = gm_l2;
                        gm_tjbmaq4d1oucg t366;
                        GM_ST(uint8_t, (uint8_t *)&t366 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t366 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t366 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t366 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t366 + 0), t363);
                        GM_ST(gm_b16_8, ((uint8_t *)&t366 + 8), t364);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t366 + 24), t365);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t366);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb32:;
                {
                    uint8_t t367 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t368 = (uint8_t)(t367 == ((uint8_t)26ULL));
                    if (!t368) {
                        goto gm_lb33;
                    }
                    {
                        gm_t88rcucg1b7uk t369 = gm_l8;
                        gm_t88rcucg1b7uk t370 = gm_l2;
                        gm_t9qkh0rsooc8d t371;
                        GM_ST(uint8_t, ((uint8_t *)&t371 + 0), ((uint8_t)26ULL));
                        gm_b16_8 t372 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t369, t370);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t373 = gm_l2;
                        gm_tjbmaq4d1oucg t374;
                        GM_ST(uint8_t, (uint8_t *)&t374 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t374 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t374 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t374 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t374 + 0), t371);
                        GM_ST(gm_b16_8, ((uint8_t *)&t374 + 8), t372);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t374 + 24), t373);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t374);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb33:;
                {
                    uint8_t t375 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t376 = (uint8_t)(t375 == ((uint8_t)27ULL));
                    if (!t376) {
                        goto gm_lb34;
                    }
                    {
                        gm_t88rcucg1b7uk t377 = gm_l8;
                        gm_t88rcucg1b7uk t378 = gm_l5;
                        gm_t9qkh0rsooc8d t379;
                        GM_ST(uint8_t, ((uint8_t *)&t379 + 0), ((uint8_t)27ULL));
                        gm_b16_8 t380 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t377, t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t381 = gm_l2;
                        gm_tjbmaq4d1oucg t382;
                        GM_ST(uint8_t, (uint8_t *)&t382 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t382 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t382 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t382 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t382 + 0), t379);
                        GM_ST(gm_b16_8, ((uint8_t *)&t382 + 8), t380);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t382 + 24), t381);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t382);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb34:;
                {
                    uint8_t t383 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t384 = (uint8_t)(t383 == ((uint8_t)28ULL));
                    if (!t384) {
                        goto gm_lb35;
                    }
                    {
                        gm_t88rcucg1b7uk t385 = gm_l8;
                        gm_t88rcucg1b7uk t386 = gm_l5;
                        gm_t9qkh0rsooc8d t387;
                        GM_ST(uint8_t, ((uint8_t *)&t387 + 0), ((uint8_t)28ULL));
                        gm_b16_8 t388 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t385, t386);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t389 = gm_l2;
                        gm_tjbmaq4d1oucg t390;
                        GM_ST(uint8_t, (uint8_t *)&t390 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t390 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t390 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t390 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t390 + 0), t387);
                        GM_ST(gm_b16_8, ((uint8_t *)&t390 + 8), t388);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t390 + 24), t389);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t390);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb35:;
                {
                    uint8_t t391 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t392 = (uint8_t)(t391 == ((uint8_t)29ULL));
                    if (!t392) {
                        goto gm_lb36;
                    }
                    {
                        gm_t88rcucg1b7uk t393 = gm_l2;
                        gm_t9qkh0rsooc8d t394;
                        GM_ST(uint8_t, ((uint8_t *)&t394 + 0), ((uint8_t)29ULL));
                        gm_b16_8 t395 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t393);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t396 = gm_l2;
                        gm_tjbmaq4d1oucg t397;
                        GM_ST(uint8_t, (uint8_t *)&t397 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t397 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t397 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t397 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t397 + 0), t394);
                        GM_ST(gm_b16_8, ((uint8_t *)&t397 + 8), t395);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t397 + 24), t396);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t397);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t399 = (uint8_t)(t398 == ((uint8_t)30ULL));
                    if (!t399) {
                        goto gm_lb37;
                    }
                    {
                        gm_t88rcucg1b7uk t400 = gm_l2;
                        gm_t9qkh0rsooc8d t401;
                        GM_ST(uint8_t, ((uint8_t *)&t401 + 0), ((uint8_t)30ULL));
                        gm_b16_8 t402 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t400);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t403 = gm_l2;
                        gm_tjbmaq4d1oucg t404;
                        GM_ST(uint8_t, (uint8_t *)&t404 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t404 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t404 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t404 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t404 + 0), t401);
                        GM_ST(gm_b16_8, ((uint8_t *)&t404 + 8), t402);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t404 + 24), t403);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t404);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb37:;
                {
                    uint8_t t405 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t406 = (uint8_t)(t405 == ((uint8_t)31ULL));
                    if (!t406) {
                        goto gm_lb38;
                    }
                    {
                        gm_t88rcucg1b7uk t407 = gm_l2;
                        gm_t88rcucg1b7uk t408 = gm_l8;
                        gm_t9qkh0rsooc8d t409;
                        GM_ST(uint8_t, ((uint8_t *)&t409 + 0), ((uint8_t)31ULL));
                        gm_b16_8 t410 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t407, t408);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t411 = gm_l2;
                        gm_tjbmaq4d1oucg t412;
                        GM_ST(uint8_t, (uint8_t *)&t412 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t412 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t412 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t412 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t412 + 0), t409);
                        GM_ST(gm_b16_8, ((uint8_t *)&t412 + 8), t410);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t412 + 24), t411);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t412);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb38:;
                {
                    uint8_t t413 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t414 = (uint8_t)(t413 == ((uint8_t)32ULL));
                    if (!t414) {
                        goto gm_lb39;
                    }
                    {
                        gm_t88rcucg1b7uk t415 = gm_l2;
                        gm_t88rcucg1b7uk t416 = gm_l7;
                        gm_t9qkh0rsooc8d t417;
                        GM_ST(uint8_t, ((uint8_t *)&t417 + 0), ((uint8_t)32ULL));
                        gm_b16_8 t418 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t415, t416);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t419 = gm_l2;
                        gm_tjbmaq4d1oucg t420;
                        GM_ST(uint8_t, (uint8_t *)&t420 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t420 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t420 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t420 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t420 + 0), t417);
                        GM_ST(gm_b16_8, ((uint8_t *)&t420 + 8), t418);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t420 + 24), t419);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t420);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb39:;
                {
                    uint8_t t421 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t422 = (uint8_t)(t421 == ((uint8_t)33ULL));
                    if (!t422) {
                        goto gm_lb40;
                    }
                    {
                        gm_t88rcucg1b7uk t423 = gm_l2;
                        gm_t9qkh0rsooc8d t424;
                        GM_ST(uint8_t, ((uint8_t *)&t424 + 0), ((uint8_t)33ULL));
                        gm_b16_8 t425 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t423);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t426 = gm_l2;
                        gm_tjbmaq4d1oucg t427;
                        GM_ST(uint8_t, (uint8_t *)&t427 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t427 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t427 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t427 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t427 + 0), t424);
                        GM_ST(gm_b16_8, ((uint8_t *)&t427 + 8), t425);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t427 + 24), t426);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t427);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb40:;
                {
                    uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t429 = (uint8_t)(t428 == ((uint8_t)34ULL));
                    if (!t429) {
                        goto gm_lb41;
                    }
                    {
                        gm_t88rcucg1b7uk t430 = gm_l2;
                        gm_t88rcucg1b7uk t431 = gm_l4;
                        gm_t9qkh0rsooc8d t432;
                        GM_ST(uint8_t, ((uint8_t *)&t432 + 0), ((uint8_t)34ULL));
                        gm_b16_8 t433 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t430, t431);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t434 = gm_l2;
                        gm_tjbmaq4d1oucg t435;
                        GM_ST(uint8_t, (uint8_t *)&t435 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t435 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t435 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t435 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t435 + 0), t432);
                        GM_ST(gm_b16_8, ((uint8_t *)&t435 + 8), t433);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t435 + 24), t434);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t435);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb41:;
                {
                    uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t437 = (uint8_t)(t436 == ((uint8_t)35ULL));
                    if (!t437) {
                        goto gm_lb42;
                    }
                    {
                        gm_t88rcucg1b7uk t438 = gm_l2;
                        gm_t88rcucg1b7uk t439 = gm_l3;
                        gm_t88rcucg1b7uk t440 = gm_l3;
                        gm_t9qkh0rsooc8d t441;
                        GM_ST(uint8_t, ((uint8_t *)&t441 + 0), ((uint8_t)35ULL));
                        gm_b16_8 t442 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t438, t439, t440);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t443 = gm_l2;
                        gm_tjbmaq4d1oucg t444;
                        GM_ST(uint8_t, (uint8_t *)&t444 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t444 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t444 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t444 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t444 + 0), t441);
                        GM_ST(gm_b16_8, ((uint8_t *)&t444 + 8), t442);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t444 + 24), t443);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t444);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb42:;
            }
            {
                {
                    uint8_t t445 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t446 = (uint8_t)(t445 == ((uint8_t)36ULL));
                    if (!t446) {
                        goto gm_lb43;
                    }
                    {
                        gm_t88rcucg1b7uk t447 = gm_l2;
                        gm_t88rcucg1b7uk t448 = gm_l7;
                        gm_t9qkh0rsooc8d t449;
                        GM_ST(uint8_t, ((uint8_t *)&t449 + 0), ((uint8_t)36ULL));
                        gm_b16_8 t450 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t447, t448);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t451 = gm_l2;
                        gm_tjbmaq4d1oucg t452;
                        GM_ST(uint8_t, (uint8_t *)&t452 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t452 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t452 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t452 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t452 + 0), t449);
                        GM_ST(gm_b16_8, ((uint8_t *)&t452 + 8), t450);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t452 + 24), t451);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t452);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb43:;
                {
                    uint8_t t453 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t454 = (uint8_t)(t453 == ((uint8_t)37ULL));
                    if (!t454) {
                        goto gm_lb44;
                    }
                    {
                        void * t455 = gm_l0;
                        gm_t88rcucg1b7uk t456 = gm_l8;
                        gm_tbngattl1fo51 t457;
                        GM_ST(uint8_t, (uint8_t *)&t457 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t457 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t457 + 0), ((uint8_t)1));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t457 + 4), t456);
                        gm_t53at80pfdus3 t458;
                        memset(&t458, 0, sizeof t458);
                        GM_ST(uint8_t, ((uint8_t *)&t458 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t458 + 8), t457);
                        gm_t88rcucg1b7uk t459 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t455, &t458);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l19 = t459;
                    }
                    {
                        gm_t88rcucg1b7uk t460 = gm_l19;
                        gm_t88rcucg1b7uk t461 = gm_l19;
                        gm_t88rcucg1b7uk t462 = gm_l8;
                        gm_t88rcucg1b7uk t463 = gm_l8;
                        gm_t88rcucg1b7uk t464 = gm_l4;
                        gm_t9qkh0rsooc8d t465;
                        GM_ST(uint8_t, ((uint8_t *)&t465 + 0), ((uint8_t)37ULL));
                        gm_b16_8 t466 = gm_f_tys5_4sua51g((void *)NULL, cx, NULL, t460, t461, t462, t463, t464);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t467 = gm_l2;
                        gm_tjbmaq4d1oucg t468;
                        GM_ST(uint8_t, (uint8_t *)&t468 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t468 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t468 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t468 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t468 + 0), t465);
                        GM_ST(gm_b16_8, ((uint8_t *)&t468 + 8), t466);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t468 + 24), t467);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t468);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb44:;
                {
                    uint8_t t469 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t470 = (uint8_t)(t469 == ((uint8_t)38ULL));
                    if (!t470) {
                        goto gm_lb45;
                    }
                    {
                        gm_t88rcucg1b7uk t471 = gm_l2;
                        gm_t88rcucg1b7uk t472 = gm_l8;
                        gm_t9qkh0rsooc8d t473;
                        GM_ST(uint8_t, ((uint8_t *)&t473 + 0), ((uint8_t)38ULL));
                        gm_b16_8 t474 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t471, t472);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t475 = gm_l2;
                        gm_tjbmaq4d1oucg t476;
                        GM_ST(uint8_t, (uint8_t *)&t476 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t476 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t476 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t476 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t476 + 0), t473);
                        GM_ST(gm_b16_8, ((uint8_t *)&t476 + 8), t474);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t476 + 24), t475);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t476);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb45:;
                {
                    uint8_t t477 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t478 = (uint8_t)(t477 == ((uint8_t)39ULL));
                    if (!t478) {
                        goto gm_lb46;
                    }
                    {
                        gm_t88rcucg1b7uk t479 = gm_l2;
                        gm_t9qkh0rsooc8d t480;
                        GM_ST(uint8_t, ((uint8_t *)&t480 + 0), ((uint8_t)39ULL));
                        gm_b16_8 t481 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t479);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t482 = gm_l2;
                        gm_tjbmaq4d1oucg t483;
                        GM_ST(uint8_t, (uint8_t *)&t483 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t483 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t483 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t483 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t483 + 0), t480);
                        GM_ST(gm_b16_8, ((uint8_t *)&t483 + 8), t481);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t483 + 24), t482);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t483);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb46:;
                {
                    uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t485 = (uint8_t)(t484 == ((uint8_t)40ULL));
                    if (!t485) {
                        goto gm_lb47;
                    }
                    {
                        gm_t88rcucg1b7uk t486 = gm_l2;
                        gm_t88rcucg1b7uk t487 = gm_l7;
                        gm_t9qkh0rsooc8d t488;
                        GM_ST(uint8_t, ((uint8_t *)&t488 + 0), ((uint8_t)40ULL));
                        gm_b16_8 t489 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t486, t487);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t490 = gm_l2;
                        gm_tjbmaq4d1oucg t491;
                        GM_ST(uint8_t, (uint8_t *)&t491 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t491 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t491 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t491 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t491 + 0), t488);
                        GM_ST(gm_b16_8, ((uint8_t *)&t491 + 8), t489);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t491 + 24), t490);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t491);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb47:;
            }
            {
                {
                    uint8_t t492 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t493 = (uint8_t)(t492 == ((uint8_t)41ULL));
                    if (!t493) {
                        goto gm_lb48;
                    }
                    {
                        gm_t88rcucg1b7uk t494 = gm_l2;
                        gm_t9qkh0rsooc8d t495;
                        GM_ST(uint8_t, ((uint8_t *)&t495 + 0), ((uint8_t)41ULL));
                        gm_b16_8 t496 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t494);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t497 = gm_l2;
                        gm_tjbmaq4d1oucg t498;
                        GM_ST(uint8_t, (uint8_t *)&t498 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t498 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t498 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t498 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t498 + 0), t495);
                        GM_ST(gm_b16_8, ((uint8_t *)&t498 + 8), t496);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t498 + 24), t497);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t498);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb48:;
                {
                    uint8_t t499 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t500 = (uint8_t)(t499 == ((uint8_t)42ULL));
                    if (!t500) {
                        goto gm_lb49;
                    }
                    {
                        gm_t88rcucg1b7uk t501 = gm_l2;
                        gm_t9qkh0rsooc8d t502;
                        GM_ST(uint8_t, ((uint8_t *)&t502 + 0), ((uint8_t)42ULL));
                        gm_b16_8 t503 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t501);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t504 = gm_l2;
                        gm_tjbmaq4d1oucg t505;
                        GM_ST(uint8_t, (uint8_t *)&t505 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t505 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t505 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t505 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t505 + 0), t502);
                        GM_ST(gm_b16_8, ((uint8_t *)&t505 + 8), t503);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t505 + 24), t504);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t505);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb49:;
                {
                    uint8_t t506 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t507 = (uint8_t)(t506 == ((uint8_t)43ULL));
                    if (!t507) {
                        goto gm_lb50;
                    }
                    {
                        gm_t88rcucg1b7uk t508 = gm_l2;
                        gm_t9qkh0rsooc8d t509;
                        GM_ST(uint8_t, ((uint8_t *)&t509 + 0), ((uint8_t)43ULL));
                        gm_b16_8 t510 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t508);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t511 = gm_l2;
                        gm_tjbmaq4d1oucg t512;
                        GM_ST(uint8_t, (uint8_t *)&t512 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t512 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t512 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t512 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t512 + 0), t509);
                        GM_ST(gm_b16_8, ((uint8_t *)&t512 + 8), t510);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t512 + 24), t511);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t512);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb50:;
                {
                    uint8_t t513 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t514 = (uint8_t)(t513 == ((uint8_t)44ULL));
                    if (!t514) {
                        goto gm_lb51;
                    }
                    {
                        gm_b16_8 t515 = gm_l12;
                        void * t516 = gm_l0;
                        gm_t88rcucg1b7uk t517 = gm_l8;
                        gm_tbngattl1fo51 t518;
                        GM_ST(uint8_t, (uint8_t *)&t518 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t518 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)1));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t518 + 4), t517);
                        gm_t9qkh0rsooc8d t519;
                        GM_ST(uint8_t, ((uint8_t *)&t519 + 0), ((uint8_t)44ULL));
                        gm_t53at80pfdus3 t520;
                        memset(&t520, 0, sizeof t520);
                        GM_ST(uint8_t, ((uint8_t *)&t520 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t520 + 8), t518);
                        gm_t88rcucg1b7uk t521 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t516, &t520);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tjbmaq4d1oucg t522;
                        GM_ST(uint8_t, (uint8_t *)&t522 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t522 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t522 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t522 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t522 + 0), t519);
                        GM_ST(gm_b16_8, ((uint8_t *)&t522 + 8), t515);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t522 + 24), t521);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t522);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb51:;
                {
                    uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t524 = (uint8_t)(t523 == ((uint8_t)45ULL));
                    if (!t524) {
                        goto gm_lb52;
                    }
                    {
                        gm_t88rcucg1b7uk t525 = gm_l8;
                        gm_t9qkh0rsooc8d t526;
                        GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)45ULL));
                        gm_b16_8 t527 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t525);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t528 = gm_l0;
                        gm_t88rcucg1b7uk t529 = gm_l8;
                        gm_t88rcucg1b7uk t530 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t528, t529);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tjbmaq4d1oucg t531;
                        GM_ST(uint8_t, (uint8_t *)&t531 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t531 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t531 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t531 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t531 + 0), t526);
                        GM_ST(gm_b16_8, ((uint8_t *)&t531 + 8), t527);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t531 + 24), t530);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t531);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb52:;
                {
                    uint8_t t532 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t533 = (uint8_t)(t532 == ((uint8_t)46ULL));
                    if (!t533) {
                        goto gm_lb53;
                    }
                    {
                        gm_t88rcucg1b7uk t534 = gm_l6;
                        gm_t9qkh0rsooc8d t535;
                        GM_ST(uint8_t, ((uint8_t *)&t535 + 0), ((uint8_t)46ULL));
                        gm_b16_8 t536 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t534);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t537 = gm_l10;
                        gm_tjbmaq4d1oucg t538;
                        GM_ST(uint8_t, (uint8_t *)&t538 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t538 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t538 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t538 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t538 + 0), t535);
                        GM_ST(gm_b16_8, ((uint8_t *)&t538 + 8), t536);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t538 + 24), t537);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t538);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t539 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t540 = (uint8_t)(t539 == ((uint8_t)47ULL));
                    if (!t540) {
                        goto gm_lb54;
                    }
                    {
                        gm_t88rcucg1b7uk t541 = gm_l9;
                        gm_t88rcucg1b7uk t542 = gm_l9;
                        gm_t9qkh0rsooc8d t543;
                        GM_ST(uint8_t, ((uint8_t *)&t543 + 0), ((uint8_t)47ULL));
                        gm_b16_8 t544 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t541, t542);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t545 = gm_l2;
                        gm_tjbmaq4d1oucg t546;
                        GM_ST(uint8_t, (uint8_t *)&t546 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t546 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t546 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t546 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t546 + 0), t543);
                        GM_ST(gm_b16_8, ((uint8_t *)&t546 + 8), t544);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t546 + 24), t545);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t546);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb54:;
                {
                    uint8_t t547 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t548 = (uint8_t)(t547 == ((uint8_t)48ULL));
                    if (!t548) {
                        goto gm_lb55;
                    }
                    {
                        gm_t88rcucg1b7uk t549 = gm_l2;
                        gm_t9qkh0rsooc8d t550;
                        GM_ST(uint8_t, ((uint8_t *)&t550 + 0), ((uint8_t)48ULL));
                        gm_b16_8 t551 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t549);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t552 = gm_l2;
                        gm_tjbmaq4d1oucg t553;
                        GM_ST(uint8_t, (uint8_t *)&t553 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t553 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t553 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t553 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t553 + 0), t550);
                        GM_ST(gm_b16_8, ((uint8_t *)&t553 + 8), t551);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t553 + 24), t552);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t553);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb55:;
                {
                    uint8_t t554 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t555 = (uint8_t)(t554 == ((uint8_t)49ULL));
                    if (!t555) {
                        goto gm_lb56;
                    }
                    {
                        gm_t88rcucg1b7uk t556 = gm_l2;
                        gm_t9qkh0rsooc8d t557;
                        GM_ST(uint8_t, ((uint8_t *)&t557 + 0), ((uint8_t)49ULL));
                        gm_b16_8 t558 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t556);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t559 = gm_l2;
                        gm_tjbmaq4d1oucg t560;
                        GM_ST(uint8_t, (uint8_t *)&t560 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t560 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t560 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t560 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t560 + 0), t557);
                        GM_ST(gm_b16_8, ((uint8_t *)&t560 + 8), t558);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t560 + 24), t559);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t560);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb56:;
                {
                    uint8_t t561 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t562 = (uint8_t)(t561 == ((uint8_t)50ULL));
                    if (!t562) {
                        goto gm_lb57;
                    }
                    {
                        gm_b16_8 t563 = gm_l12;
                        gm_t88rcucg1b7uk t564 = gm_l10;
                        gm_t9qkh0rsooc8d t565;
                        GM_ST(uint8_t, ((uint8_t *)&t565 + 0), ((uint8_t)50ULL));
                        gm_tjbmaq4d1oucg t566;
                        GM_ST(uint8_t, (uint8_t *)&t566 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t566 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t566 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t566 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t566 + 0), t565);
                        GM_ST(gm_b16_8, ((uint8_t *)&t566 + 8), t563);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t566 + 24), t564);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t566);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb57:;
                {
                    uint8_t t567 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t568 = (uint8_t)(t567 == ((uint8_t)51ULL));
                    if (!t568) {
                        goto gm_lb58;
                    }
                    {
                        void * t569 = gm_l0;
                        gm_t88rcucg1b7uk t570 = gm_l4;
                        gm_t9qkh0rsooc8d t571;
                        GM_ST(uint8_t, ((uint8_t *)&t571 + 0), ((uint8_t)51ULL));
                        gm_t88rcucg1b7uk t572 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t569, ((uint8_t)0), t570);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t573 = gm_l4;
                        gm_t88rcucg1b7uk t574 = gm_l2;
                        gm_b16_8 t575 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t572, t573, t574);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t576 = gm_l2;
                        gm_tjbmaq4d1oucg t577;
                        GM_ST(uint8_t, (uint8_t *)&t577 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t577 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t577 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t577 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t577 + 0), t571);
                        GM_ST(gm_b16_8, ((uint8_t *)&t577 + 8), t575);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t577 + 24), t576);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t577);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb58:;
                {
                    uint8_t t578 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t579 = (uint8_t)(t578 == ((uint8_t)52ULL));
                    if (!t579) {
                        goto gm_lb59;
                    }
                    {
                        void * t580 = gm_l0;
                        gm_t88rcucg1b7uk t581 = gm_l4;
                        gm_t9qkh0rsooc8d t582;
                        GM_ST(uint8_t, ((uint8_t *)&t582 + 0), ((uint8_t)52ULL));
                        gm_t88rcucg1b7uk t583 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t580, ((uint8_t)0), t581);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t584 = gm_l4;
                        gm_b16_8 t585 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t583, t584);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t586 = gm_l2;
                        gm_tjbmaq4d1oucg t587;
                        GM_ST(uint8_t, (uint8_t *)&t587 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t587 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t587 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t587 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t587 + 0), t582);
                        GM_ST(gm_b16_8, ((uint8_t *)&t587 + 8), t585);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t587 + 24), t586);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t587);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb59:;
            }
            {
                {
                    uint8_t t588 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t589 = (uint8_t)(t588 == ((uint8_t)53ULL));
                    if (!t589) {
                        goto gm_lb60;
                    }
                    {
                        gm_b16_8 t590 = gm_l12;
                        gm_t88rcucg1b7uk t591 = gm_l4;
                        gm_t9qkh0rsooc8d t592;
                        GM_ST(uint8_t, ((uint8_t *)&t592 + 0), ((uint8_t)53ULL));
                        gm_tjbmaq4d1oucg t593;
                        GM_ST(uint8_t, (uint8_t *)&t593 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t593 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t593 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t593 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t593 + 0), t592);
                        GM_ST(gm_b16_8, ((uint8_t *)&t593 + 8), t590);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t593 + 24), t591);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t593);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb60:;
                {
                    uint8_t t594 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t595 = (uint8_t)(t594 == ((uint8_t)54ULL));
                    if (!t595) {
                        goto gm_lb61;
                    }
                    {
                        void * t596 = gm_l0;
                        gm_t9qkh0rsooc8d t597;
                        GM_ST(uint8_t, ((uint8_t *)&t597 + 0), ((uint8_t)54ULL));
                        gm_t88rcucg1b7uk t598 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t596, ((uint8_t)1), ((uint16_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t599 = gm_l8;
                        gm_b16_8 t600 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t598, t599);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t601 = gm_l10;
                        gm_tjbmaq4d1oucg t602;
                        GM_ST(uint8_t, (uint8_t *)&t602 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t602 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t602 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t602 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t602 + 0), t597);
                        GM_ST(gm_b16_8, ((uint8_t *)&t602 + 8), t600);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t602 + 24), t601);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t602);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb61:;
                {
                    uint8_t t603 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t604 = (uint8_t)(t603 == ((uint8_t)55ULL));
                    if (!t604) {
                        goto gm_lb62;
                    }
                    {
                        void * t605 = gm_l0;
                        gm_t9qkh0rsooc8d t606;
                        GM_ST(uint8_t, ((uint8_t *)&t606 + 0), ((uint8_t)55ULL));
                        gm_t88rcucg1b7uk t607 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t605, ((uint8_t)1), ((uint16_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t608 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t607);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t609 = gm_l2;
                        gm_tjbmaq4d1oucg t610;
                        GM_ST(uint8_t, (uint8_t *)&t610 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t610 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t610 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t610 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t610 + 0), t606);
                        GM_ST(gm_b16_8, ((uint8_t *)&t610 + 8), t608);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t610 + 24), t609);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t610);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb62:;
                gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 518, 12);
            }
        }
gm_lb6:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l20), 40);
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
__attribute__((aligned(4))) void * gm_f_thread_entry_arg_ntrv19l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_thread_entry_arg_ntrv19l F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    void * gm_l2; /* tys */
    void * gm_l3; /* v */
    gm_t88rcucg1b7uk gm_l4; /* vt */
    uint8_t gm_l5; /* ok */
    gm_t9805qtonbsag gm_l7; /* sys */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_tiilmfd16v3fc gm_l10; /* x */
    uint32_t gm_l11; /* s */
    GM_STACK_CHECK(&F, 646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t53at80pfdus3 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_t53at80pfdus3 gm_l17;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_l2 = t19;
    void * t20 = gm_l0;
    void * t21 = gm_l1;
    gm_tkn42u7na3t81 t22;
    memset(&t22, 0, sizeof t22);
    void * t23 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t23;
    void * t24 = gm_l0;
    void * t25 = (void *)(((uint8_t *)t24) + 96);
    void * t26 = gm_l0;
    void * t27 = GM_LD(void *, ((uint8_t *)t26));
    void * t28 = gm_l3;
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
    gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t25, t27, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t30;
    gm_l5 = ((uint8_t)0);
    {
        {
            {
                void * t31 = gm_l2;
                gm_t88rcucg1b7uk t32 = gm_l4;
                gm_f_kind_jcnt4hm((void *)&gm_l12, t31, GM_CONV(gm_csguankko4lmhd, t32));
            }
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)16ULL));
            if (!t34) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l12) + 8), 48);
            }
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
            uint8_t t36 = ((t35 == ((uint64_t)1ULL)));
            if (t36) {
                void * t37 = gm_l2;
                void * t38 = GM_LD(void *, ((uint8_t *)&F.l6));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_srcruugaa9g5kd5, 609, 47);
                gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_f_kind_jcnt4hm((void *)&gm_l17, t37, GM_CONV(gm_csguankko4lmhd, t40));
                {
                    {
                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                        uint8_t t42 = (uint8_t)(t41 == ((uint8_t)7ULL));
                        if (!t42) {
                            goto gm_lb4;
                        }
                        gm_l16 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
                        uint8_t t44 = (uint8_t)(t43 == ((uint8_t)8ULL));
                        if (!t44) {
                            goto gm_lb5;
                        }
                        gm_l16 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        gm_l16 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb6:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 609, 38);
                }
gm_lb3:;
                uint8_t t45 = gm_l16;
                gm_l15 = t45;
            } else {
                gm_l15 = ((uint8_t)0);
            }
            uint8_t t46 = gm_l15;
            if (t46) {
                void * t47 = gm_l2;
                gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l6) + 16));
                uint8_t t49 = gm_f_is_unit_n83ttnb(t47, GM_CONV(gm_csguankko4lmhd, t48));
                gm_l14 = t49;
            } else {
                gm_l14 = ((uint8_t)0);
            }
            uint8_t t50 = gm_l14;
            if (t50) {
                uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 40));
                uint8_t t52 = (uint8_t)!t51;
                gm_l13 = t52;
            } else {
                gm_l13 = ((uint8_t)0);
            }
            uint8_t t53 = gm_l13;
            gm_l5 = t53;
            void * t54 = gm_l0;
            void * t55 = GM_LD(void *, ((uint8_t *)t54));
            gm_t9805qtonbsag t56 = gm_f_sys_effect_97o96a1((void *)NULL, cx, NULL, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t56;
            gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 24));
            gm_l8 = t57;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t58 = gm_l9;
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb7;
                    }
                    {
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t63 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&gm_l10), (((uint8_t *)t61) + (uintptr_t)t63 * 24), 24);
                                {
                                    {
                                        uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l7))[4] != 0);
                                        if (!t64) {
                                            goto gm_lb13;
                                        }
                                        uint32_t t65 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
                                        gm_l11 = t65;
                                        uint32_t t66 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                        uint32_t t67 = gm_l11;
                                        uint8_t t68 = (!(t66 == t67));
                                        if (t68) {
                                            gm_l5 = ((uint8_t)0);
                                        }
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    gm_l5 = ((uint8_t)0);
                                }
gm_lb12:;
                                goto gm_lb10;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 611, 9);
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint64_t t69 = gm_l9;
                    uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                    uint64_t t72 = r70;
                    gm_l9 = t72;
                }
            }
gm_lb7:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t73 = gm_l5;
            uint8_t t74 = (uint8_t)!t73;
            if (!t74) {
                goto gm_lb15;
            }
            void * t75 = gm_l2;
            gm_t88rcucg1b7uk t76 = gm_l4;
            uint8_t t77 = gm_f_is_error_8k27gd1(t75, GM_CONV(gm_csguankko4lmhd, t76));
            uint8_t t78 = (uint8_t)!t77;
            if (!t78) {
                goto gm_lb15;
            }
            void * t79 = gm_l0;
            void * t80 = gm_l1;
            gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t80) + 80));
            void * t82 = gm_l0;
            gm_t88rcucg1b7uk t83 = gm_l4;
            gm_b16_8 t84 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t82, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t85;
            GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t84);
            gm_b16_8 t86 = gm_f_format_aoqs6rj((void *)NULL, cx, NULL, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
            gm_b0_1 t88 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t79, t81, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb14;
        }
gm_lb15:;
    }
gm_lb14:;
    void * t89 = gm_l3;
    F.ret = t89;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys1_iubdpsh(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys5_4sua51g(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4) {
    struct gm_fr_tys5_4sua51g F;
    gm_t88rcucg1b7uk gm_l0; /* a */
    gm_t88rcucg1b7uk gm_l1; /* b */
    gm_t88rcucg1b7uk gm_l2; /* c */
    gm_t88rcucg1b7uk gm_l3; /* d */
    gm_t88rcucg1b7uk gm_l4; /* e */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_trqfvmjtt4sij t2;
    gm_f_list_nof7vfj((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t2;
    void * t3 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b0_1 t11 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t13 = gm_l3;
    gm_b0_1 t14 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t16 = gm_l4;
    gm_b0_1 t17 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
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
__attribute__((aligned(4))) void * gm_f_variant_name_intrinsic_29ejnoe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_variant_name_intrinsic_29ejnoe F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    void * gm_l5; /* x */
    gm_t88rcucg1b7uk gm_l6; /* t */
    gm_b16_8 gm_l7; /* why */
    gm_tep2drsl9408b gm_l8; /* uv */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    void * gm_l13; /* pat */
    void * gm_l14; /* body */
    GM_STACK_CHECK(&F, 1322u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    void * gm_l17;
    gm_tdlpv0q69lov1 gm_l18;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = (void *)(((uint8_t *)t13) + 8);
    gm_l3 = t14;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t16 = ((t15 == ((uint64_t)1ULL)));
    if (t16) {
        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t18, gm_srcruugaa9g5kd5, 440, 31);
        {
            {
                uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
                if (!t20) {
                    goto gm_lb2;
                }
                gm_l16 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l16 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 440, 31);
        }
gm_lb1:;
        uint8_t t21 = gm_l16;
        gm_l15 = t21;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t22 = gm_l15;
    uint8_t t23 = (uint8_t)!t22;
    if (t23) {
        void * t24 = gm_l0;
        gm_tl874t2atnlh3 t25 = gm_l2;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_svugg9vs1s4ss));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(57));
        gm_b0_1 t27 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t24, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_tl874t2atnlh3 t30 = gm_l2;
        void * t31 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t31;
        goto gm_fret;
    }
    {
        {
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t33, gm_srcruugaa9g5kd5, 444, 24);
                uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                if (!t35) {
                    goto gm_lb5;
                }
                memmove(((uint8_t *)&F.l4), ((((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            void * t36 = gm_l0;
            void * t37 = (void *)((uint8_t *)&F.l4);
            gm_tkn42u7na3t81 t38;
            memset(&t38, 0, sizeof t38);
            void * t39 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t36, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t39;
            void * t40 = gm_l0;
            void * t41 = (void *)(((uint8_t *)t40) + 96);
            void * t42 = gm_l0;
            void * t43 = GM_LD(void *, ((uint8_t *)t42));
            void * t44 = gm_l5;
            gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
            gm_t88rcucg1b7uk t46 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t41, t43, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t46;
            void * t47 = gm_l3;
            gm_t88rcucg1b7uk t48 = gm_l6;
            uint8_t t49 = gm_f_is_error_8k27gd1(t47, GM_CONV(gm_csguankko4lmhd, t48));
            if (t49) {
                void * t50 = gm_l0;
                void * t51 = GM_LD(void *, ((uint8_t *)t50));
                gm_tl874t2atnlh3 t52 = gm_l2;
                void * t53 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t53;
                goto gm_fret;
            }
            {
                void * t54 = gm_l0;
                void * t55 = GM_LD(void *, ((uint8_t *)t54));
                gm_t88rcucg1b7uk t56 = gm_l6;
                gm_f_union_variants_a7khaqp((void *)&gm_l18, t55, GM_CONV(gm_csguankko4lmhd, t56));
            }
            uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l18))[24] != 0);
            if (t57) {
                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l18), 24);
            } else {
                void * t58 = gm_l0;
                gm_t88rcucg1b7uk t59 = gm_l6;
                uint8_t t60 = gm_f_is_c_union_p1r4eve(t58, GM_CONV(gm_csguankko4lmhd, t59));
                if (t60) {
                    gm_b16_8 t61;
                    GM_ST(void *, (uint8_t *)&t61, (void *)(gm_si23lpqv3htdl));
                    GM_ST(uintptr_t, (uint8_t *)&t61 + 8, (uintptr_t)(26));
                    gm_l7 = t61;
                } else {
                    gm_b16_8 t62;
                    GM_ST(void *, (uint8_t *)&t62, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(0));
                    gm_l7 = t62;
                }
                void * t63 = gm_l0;
                gm_tl874t2atnlh3 t64 = gm_l2;
                void * t65 = gm_l0;
                gm_t88rcucg1b7uk t66 = gm_l6;
                gm_b16_8 t67 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t65, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t68 = gm_l7;
                gm_t6j6smj7qoctu t69;
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
                GM_ST(gm_b16_8, ((uint8_t *)&t69 + 16), t68);
                gm_b16_8 t70 = gm_f_format_fpoafkq((void *)NULL, cx, NULL, &t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                gm_b0_1 t72 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t63, t64, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t73 = gm_l0;
                void * t74 = GM_LD(void *, ((uint8_t *)t73));
                gm_tl874t2atnlh3 t75 = gm_l2;
                void * t76 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t74, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t76;
                goto gm_fret;
            }
            {
                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l8), 24);
            }
            {
                gm_trqfvmjtt4sij t77;
                gm_f_list_58nr42v_2((void *)&t77, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l9 = t77;
            }
            gm_l11 = ((uint64_t)0ULL);
            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            gm_l10 = t78;
            {
                for (;;) {
                    uint64_t t79 = gm_l11;
                    uint64_t t80 = gm_l10;
                    uint8_t t81 = (t79 < t80);
                    if (!t81) {
                        goto gm_lb6;
                    }
                    {
                        {
                            {
                                uint64_t t82 = gm_l11;
                                gm_l12 = t82;
                                {
                                    gm_t88rcucg1b7uk t83 = gm_l6;
                                    uint64_t t84 = gm_l12;
                                    if (!((uint64_t)(t84) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcruugaa9g5kd5, 455, 39);
                                    uint32_t t85 = (uint32_t)t84;
                                    gm_ttggq7ng4kp3p t86;
                                    GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t86 + 0), t85);
                                    GM_ST(void *, ((uint8_t *)&t86 + 8), ((void *)0));
                                    gm_tl874t2atnlh3 t87 = gm_l2;
                                    gm_tb38v5s9j1r32 t88;
                                    memset(&t88, 0, sizeof t88);
                                    GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)8ULL));
                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t88 + 8), t86);
                                    void * t89 = gm_f_mk_pat_hr2l6c4((void *)NULL, cx, NULL, t83, &t88, t87);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l13 = t89;
                                }
                                {
                                    void * t90 = gm_l3;
                                    gm_t88rcucg1b7uk t91 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t90);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t92 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                    uint64_t t94 = gm_l12;
                                    gm_b16_8 t95 = GM_LD(gm_b16_8, (((uint8_t *)t92) + (uintptr_t)t94 * 72));
                                    gm_tl874t2atnlh3 t96 = gm_l2;
                                    gm_tmun1frmr8p8u t97;
                                    memset(&t97, 0, sizeof t97);
                                    GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t97 + 8), t95);
                                    void * t98 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t91, &t97, t96);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l14 = t98;
                                }
                                {
                                    void * t99 = (void *)((uint8_t *)&F.l9);
                                    void * t100 = gm_l13;
                                    void * t101 = gm_l14;
                                    gm_tbbqefuhv2r8h t102;
                                    GM_ST(void *, ((uint8_t *)&t102 + 0), t100);
                                    GM_ST(void *, ((uint8_t *)&t102 + 8), ((void *)0));
                                    GM_ST(void *, ((uint8_t *)&t102 + 16), t101);
                                    gm_b0_1 t103 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t99, &t102);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 454, 5);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t104 = gm_l11;
                    uint64_t r105; bool o106 = __builtin_add_overflow(t104, ((uint64_t)1ULL), &r105);
                    uint64_t t107 = r105;
                    gm_l11 = t107;
                }
            }
gm_lb6:;
            {
                void * t108 = gm_l3;
                gm_t88rcucg1b7uk t109 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t108);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t110 = gm_l5;
                gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                gm_tkaapcii86udk t112;
                GM_ST(void *, ((uint8_t *)&t112 + 0), t110);
                GM_ST(gm_b16_8, ((uint8_t *)&t112 + 8), t111);
                gm_tl874t2atnlh3 t113 = gm_l2;
                gm_tmun1frmr8p8u t114;
                memset(&t114, 0, sizeof t114);
                GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)43ULL));
                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t114 + 8), t112);
                void * t115 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t109, &t114, t113);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t115;
                goto gm_fret;
            }
            gm_l17 = ((void *)0);
            goto gm_lb4;
        }
gm_lb5:;
        void * t116 = gm_l0;
        void * t117 = GM_LD(void *, ((uint8_t *)t116));
        gm_tl874t2atnlh3 t118 = gm_l2;
        void * t119 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t117, t118);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t119;
        goto gm_fret;
        gm_l17 = ((void *)0);
    }
gm_lb4:;
    void * t120 = gm_l17;
    F.ret = t120;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_variants_intrinsic_er3n73m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_variants_intrinsic_er3n73m F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_b16_8 gm_l6; /* why */
    gm_tep2drsl9408b gm_l7; /* uv */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    GM_STACK_CHECK(&F, 1352u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l15;
    uint8_t gm_l16;
    gm_t53at80pfdus3 gm_l17;
    gm_tdlpv0q69lov1 gm_l18;
    uint8_t gm_l19;
    void * t18 = gm_l0;
    void * t19 = GM_LD(void *, ((uint8_t *)t18));
    void * t20 = (void *)(((uint8_t *)t19) + 8);
    gm_l4 = t20;
    void * t21 = gm_l0;
    gm_b16_8 t22 = gm_l1;
    gm_b16_8 t23 = gm_l2;
    gm_tl874t2atnlh3 t24 = gm_l3;
    gm_tkn42u7na3t81 t25 = gm_f_intrinsic_type_arg_r5v6eil((void *)NULL, cx, NULL, t21, t22, t23, ((uint64_t)0ULL), t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t25;
    uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l15))[4] != 0);
    if (t26) {
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l15));
        gm_l5 = t27;
    } else {
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_tl874t2atnlh3 t30 = gm_l3;
        void * t31 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t31;
        goto gm_fret;
    }
    {
        void * t32 = gm_l4;
        gm_t88rcucg1b7uk t33 = gm_l5;
        gm_f_kind_jcnt4hm((void *)&gm_l17, t32, GM_CONV(gm_csguankko4lmhd, t33));
    }
    {
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)19ULL));
            if (!t35) {
                goto gm_lb2;
            }
            gm_l16 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l16 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 415, 8);
    }
gm_lb1:;
    uint8_t t36 = gm_l16;
    if (t36) {
        void * t37 = gm_l0;
        gm_tl874t2atnlh3 t38 = gm_l3;
        void * t39 = gm_l0;
        gm_t88rcucg1b7uk t40 = gm_l5;
        gm_b16_8 t41 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t39, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t42;
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t41);
        gm_b16_8 t43 = gm_f_format_7hpupod((void *)NULL, cx, NULL, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
        gm_b0_1 t45 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t37, t38, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t46 = gm_l0;
        void * t47 = GM_LD(void *, ((uint8_t *)t46));
        gm_tl874t2atnlh3 t48 = gm_l3;
        void * t49 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t47, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t49;
        goto gm_fret;
    }
    {
        void * t50 = gm_l0;
        void * t51 = GM_LD(void *, ((uint8_t *)t50));
        gm_t88rcucg1b7uk t52 = gm_l5;
        gm_f_union_variants_a7khaqp((void *)&gm_l18, t51, GM_CONV(gm_csguankko4lmhd, t52));
    }
    uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l18))[24] != 0);
    if (t53) {
        memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l18), 24);
    } else {
        void * t54 = gm_l0;
        gm_t88rcucg1b7uk t55 = gm_l5;
        uint8_t t56 = gm_f_is_c_union_p1r4eve(t54, GM_CONV(gm_csguankko4lmhd, t55));
        if (t56) {
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_si23lpqv3htdl));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(26));
            gm_l6 = t57;
        } else {
            gm_b16_8 t58;
            GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(0));
            gm_l6 = t58;
        }
        void * t59 = gm_l0;
        gm_tl874t2atnlh3 t60 = gm_l3;
        void * t61 = gm_l0;
        gm_t88rcucg1b7uk t62 = gm_l5;
        gm_b16_8 t63 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t61, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t64 = gm_l6;
        gm_t6j6smj7qoctu t65;
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t63);
        GM_ST(gm_b16_8, ((uint8_t *)&t65 + 16), t64);
        gm_b16_8 t66 = gm_f_format_vlf90rk((void *)NULL, cx, NULL, &t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
        gm_b0_1 t68 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t59, t60, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t69 = gm_l0;
        void * t70 = GM_LD(void *, ((uint8_t *)t69));
        gm_tl874t2atnlh3 t71 = gm_l3;
        void * t72 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t70, t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t72;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l7), 24);
    }
    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
    gm_l8 = t73;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t74 = gm_l9;
            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t76 = (t74 < t75);
            if (!t76) {
                goto gm_lb4;
            }
            {
                void * t77 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t79 = gm_l9;
                {
                    {
                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t77) + (uintptr_t)t79 * 72), 72);
                        {
                            {
                                uint8_t t80 = (uint8_t)(((((uint8_t *)&F.l10) + 16))[4] != 0);
                                if (t80) {
                                    goto gm_lb10;
                                }
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 425, 12);
                        }
gm_lb9:;
                        uint8_t t81 = gm_l19;
                        if (t81) {
                            void * t82 = gm_l0;
                            gm_tl874t2atnlh3 t83 = gm_l3;
                            void * t84 = gm_l0;
                            gm_t88rcucg1b7uk t85 = gm_l5;
                            gm_b16_8 t86 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t84, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                            gm_t6j6smj7qoctu t88;
                            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t86);
                            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 16), t87);
                            gm_b16_8 t89 = gm_f_format_ltbcfgo((void *)NULL, cx, NULL, &t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                            gm_b0_1 t91 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t82, t83, t90);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t92 = gm_l0;
                            void * t93 = GM_LD(void *, ((uint8_t *)t92));
                            gm_tl874t2atnlh3 t94 = gm_l3;
                            void * t95 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t93, t94);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t95;
                            goto gm_fret;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 424, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t96 = gm_l9;
            uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)1ULL), &r97);
            uint64_t t99 = r97;
            gm_l9 = t99;
        }
    }
gm_lb4:;
    {
        gm_trqfvmjtt4sij t100;
        gm_f_list_vp1djv1_2((void *)&t100, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t100;
    }
    gm_l13 = ((uint64_t)0ULL);
    uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l12 = t101;
    {
        for (;;) {
            uint64_t t102 = gm_l13;
            uint64_t t103 = gm_l12;
            uint8_t t104 = (t102 < t103);
            if (!t104) {
                goto gm_lb12;
            }
            {
                {
                    {
                        uint64_t t105 = gm_l13;
                        gm_l14 = t105;
                        {
                            void * t106 = (void *)((uint8_t *)&F.l11);
                            gm_t88rcucg1b7uk t107 = gm_l5;
                            uint64_t t108 = gm_l14;
                            if (!((uint64_t)(t108) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcruugaa9g5kd5, 432, 64);
                            uint32_t t109 = (uint32_t)t108;
                            gm_ttggq7ng4kp3p t110;
                            GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t110 + 0), t109);
                            GM_ST(void *, ((uint8_t *)&t110 + 8), ((void *)0));
                            gm_tl874t2atnlh3 t111 = gm_l3;
                            gm_tmun1frmr8p8u t112;
                            memset(&t112, 0, sizeof t112);
                            GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)37ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t112 + 8), t110);
                            void * t113 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t107, &t112, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t114 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t106, &(*(gm_th7vjdre624ls *)((uint8_t *)t113)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 431, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t115 = gm_l13;
            uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)1ULL), &r116);
            uint64_t t118 = r116;
            gm_l13 = t118;
        }
    }
gm_lb12:;
    {
        void * t119 = gm_l4;
        uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
        uint64_t t121 = (uint64_t)t120;
        gm_t88rcucg1b7uk t122 = gm_l5;
        gm_t88rcucg1b7uk t123 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t119, t121, t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_tl874t2atnlh3 t125 = gm_l3;
        gm_tmun1frmr8p8u t126;
        memset(&t126, 0, sizeof t126);
        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)35ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 8), t124);
        void * t127 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t123, &t126, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t127;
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
__attribute__((aligned(4))) void * gm_f_write_intrinsic_7k2toqe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_write_intrinsic_7k2toqe F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    uint8_t gm_l4; /* bad */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l10; /* bytes */
    gm_t88rcucg1b7uk gm_l11; /* sink_ty */
    void * gm_l12; /* sink */
    gm_t88rcucg1b7uk gm_l13; /* st */
    GM_STACK_CHECK(&F, 1254u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    void * gm_l23;
    void * gm_l24;
    gm_t53at80pfdus3 gm_l25;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    void * t31 = (void *)(((uint8_t *)t30) + 8);
    gm_l3 = t31;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t33 = (t32 < ((uint64_t)2ULL));
    if (t33) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t35, gm_srcruugaa9g5kd5, 728, 28);
        {
            {
                uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t34) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                if (!t37) {
                    goto gm_lb2;
                }
                gm_l20 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l20 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 728, 28);
        }
gm_lb1:;
        uint8_t t38 = gm_l20;
        gm_l19 = t38;
    }
    uint8_t t39 = gm_l19;
    if (t39) {
        gm_l18 = ((uint8_t)1);
    } else {
        void * t40 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t41, gm_srcruugaa9g5kd5, 728, 66);
        {
            {
                uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)((uint64_t)1ULL) * 152) + 0));
                uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
                if (!t43) {
                    goto gm_lb5;
                }
                gm_l21 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l21 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 728, 66);
        }
gm_lb4:;
        uint8_t t44 = gm_l21;
        gm_l18 = t44;
    }
    uint8_t t45 = gm_l18;
    gm_l4 = t45;
    gm_b16_8 t46 = gm_l1;
    gm_l5 = t46;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l6;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb7;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t52 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t50) + (uintptr_t)t52 * 152), 152);
                        {
                            {
                                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                                if (!t54) {
                                    goto gm_lb13;
                                }
                                gm_l22 = ((uint8_t)1);
                                goto gm_lb12;
                            }
gm_lb13:;
                            {
                                gm_l22 = ((uint8_t)0);
                                goto gm_lb12;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 730, 12);
                        }
gm_lb12:;
                        uint8_t t55 = gm_l22;
                        if (t55) {
                            gm_l4 = ((uint8_t)1);
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 729, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t56 = gm_l6;
            uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
            uint64_t t59 = r57;
            gm_l6 = t59;
        }
    }
gm_lb7:;
    uint8_t t60 = gm_l4;
    if (t60) {
        void * t61 = gm_l0;
        gm_tl874t2atnlh3 t62 = gm_l2;
        gm_b16_8 t63;
        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_s156lri6d35ip));
        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(76));
        gm_b0_1 t64 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t61, t62, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t65 = gm_l0;
        void * t66 = GM_LD(void *, ((uint8_t *)t65));
        gm_tl874t2atnlh3 t67 = gm_l2;
        void * t68 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t68;
        goto gm_fret;
    }
    {
        {
            void * t69 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t70, gm_srcruugaa9g5kd5, 736, 28);
            uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t69) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
            uint8_t t72 = (uint8_t)(t71 == ((uint8_t)0ULL));
            if (!t72) {
                goto gm_lb16;
            }
            memmove(((uint8_t *)&F.l8), ((((uint8_t *)t69) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            {
                {
                    {
                        void * t73 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t74, gm_srcruugaa9g5kd5, 737, 30);
                        uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t73) + (uintptr_t)((uint64_t)1ULL) * 152) + 0));
                        uint8_t t76 = (uint8_t)(t75 == ((uint8_t)0ULL));
                        if (!t76) {
                            goto gm_lb18;
                        }
                        memmove(((uint8_t *)&F.l9), ((((uint8_t *)t73) + (uintptr_t)((uint64_t)1ULL) * 152) + 8), 96);
                    }
                    void * t77 = gm_l3;
                    gm_t88rcucg1b7uk t78 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t78;
                    {
                        void * t79 = gm_l3;
                        gm_t88rcucg1b7uk t80 = gm_l10;
                        gm_b16_8 t81 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&t81));
                        void * t83 = gm_l3;
                        gm_t88rcucg1b7uk t84 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t83);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t85 = gm_f_empty_effects_r0iv3pv();
                        gm_tddtjfggdat0d t86;
                        GM_ST(uint32_t, (uint8_t *)&t86 + 20, 0);
                        GM_ST(uint8_t, (uint8_t *)&t86 + 41, 0);
                        GM_ST(uint16_t, (uint8_t *)&t86 + 42, 0);
                        GM_ST(uint32_t, (uint8_t *)&t86 + 44, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t82);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t86 + 16), t84);
                        GM_ST(gm_tnpifv20irnph, ((uint8_t *)&t86 + 24), t85);
                        GM_ST(uint8_t, ((uint8_t *)&t86 + 40), ((uint8_t)0));
                        gm_t53at80pfdus3 t87;
                        GM_ST(uint8_t, (uint8_t *)&t87 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t87 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tddtjfggdat0d, ((uint8_t *)&t87 + 8), t86);
                        gm_t88rcucg1b7uk t88 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t79, &t87);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l11 = t88;
                    }
                    void * t89 = gm_l0;
                    void * t90 = (void *)((uint8_t *)&F.l8);
                    gm_t88rcucg1b7uk t91 = gm_l11;
                    gm_tkn42u7na3t81 t92;
                    GM_ST(uint8_t, (uint8_t *)&t92 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t92 + 6, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t92), t91);
                    ((uint8_t *)&t92)[4] = 1;
                    void * t93 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t89, t90, t92);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t93;
                    void * t94 = gm_l0;
                    void * t95 = (void *)(((uint8_t *)t94) + 96);
                    void * t96 = gm_l0;
                    void * t97 = GM_LD(void *, ((uint8_t *)t96));
                    void * t98 = gm_l12;
                    gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t98));
                    gm_t88rcucg1b7uk t100 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t95, t97, t99);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l13 = t100;
                    {
                        memset(&F.l14, 0, sizeof F.l14);
                    }
                    {
                        void * t101 = gm_l3;
                        gm_t88rcucg1b7uk t102 = gm_l13;
                        gm_f_kind_jcnt4hm((void *)&gm_l25, t101, GM_CONV(gm_csguankko4lmhd, t102));
                    }
                    {
                        {
                            {
                                {
                                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)15ULL));
                                    if (!t104) {
                                        goto gm_lb22;
                                    }
                                    memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l25) + 8), 48);
                                    goto gm_lb21;
                                }
gm_lb22:;
                                {
                                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)16ULL));
                                    if (!t106) {
                                        goto gm_lb23;
                                    }
                                    memmove(((uint8_t *)&F.l15), (((uint8_t *)&gm_l25) + 8), 48);
                                    goto gm_lb21;
                                }
gm_lb23:;
                                goto gm_lb20;
                            }
gm_lb21:;
                            {
                                {
                                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                    uint8_t t108 = ((t107 == ((uint64_t)1ULL)));
                                    if (!t108) {
                                        goto gm_lb25;
                                    }
                                    void * t109 = GM_LD(void *, ((uint8_t *)&F.l15));
                                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&F.l15) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t110, gm_srcruugaa9g5kd5, 745, 40);
                                    gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t109) + (uintptr_t)((uint64_t)0ULL) * 4));
                                    gm_t88rcucg1b7uk t112 = gm_l10;
                                    uint8_t t113 = (gm_eq9m6mvtmgde(((uint8_t *)&t111), ((uint8_t *)&t112)));
                                    if (!t113) {
                                        goto gm_lb25;
                                    }
                                    void * t114 = gm_l3;
                                    gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l15) + 16));
                                    uint8_t t116 = gm_f_is_unit_n83ttnb(t114, GM_CONV(gm_csguankko4lmhd, t115));
                                    if (!t116) {
                                        goto gm_lb25;
                                    }
                                    {
                                        gm_tddtjfggdat0d t117 = GM_LD(gm_tddtjfggdat0d, ((uint8_t *)&F.l15));
                                        GM_ST(uint8_t, (uint8_t *)&F.l14 + 49, 0);
                                        GM_ST(uint16_t, (uint8_t *)&F.l14 + 50, 0);
                                        GM_ST(uint32_t, (uint8_t *)&F.l14 + 52, 0);
                                        GM_ST(gm_tddtjfggdat0d, ((uint8_t *)&F.l14), t117);
                                        ((uint8_t *)&F.l14)[48] = 1;
                                    }
                                    goto gm_lb24;
                                }
gm_lb25:;
                            }
gm_lb24:;
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            uint8_t t118 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                            uint8_t t119 = (uint8_t)(t118 == ((uint8_t)26ULL));
                            if (!t119) {
                                goto gm_lb26;
                            }
                            void * t120 = gm_l0;
                            void * t121 = GM_LD(void *, ((uint8_t *)t120));
                            gm_tl874t2atnlh3 t122 = gm_l2;
                            void * t123 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t121, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t123;
                            goto gm_fret;
                        }
gm_lb26:;
                        {
                            goto gm_lb19;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srcruugaa9g5kd5, 743, 5);
                    }
gm_lb19:;
                    uint8_t t124 = (uint8_t)((((uint8_t *)&F.l14))[48] != 0);
                    if (t124) {
                        memmove(((uint8_t *)&F.l17), ((uint8_t *)&F.l14), 48);
                    } else {
                        void * t125 = gm_l0;
                        gm_tl874t2atnlh3 t126 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 80));
                        void * t127 = gm_l0;
                        gm_t88rcucg1b7uk t128 = gm_l13;
                        gm_b16_8 t129 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t127, t128);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t130;
                        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t129);
                        gm_b16_8 t131 = gm_f_format_vddm9q0((void *)NULL, cx, NULL, t130);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
                        gm_b0_1 t133 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t125, t126, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t134 = gm_l0;
                        void * t135 = GM_LD(void *, ((uint8_t *)t134));
                        gm_tl874t2atnlh3 t136 = gm_l2;
                        void * t137 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t135, t136);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t137;
                        goto gm_fret;
                    }
                    void * t138 = gm_l0;
                    void * t139 = (void *)(((uint8_t *)&F.l17) + 24);
                    gm_tl874t2atnlh3 t140 = gm_l2;
                    gm_b0_1 t141 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t138, t139, t140);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t142 = gm_l0;
                        void * t143 = gm_l12;
                        void * t144 = (void *)((uint8_t *)&F.l9);
                        void * t145 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t147 = (uintptr_t)((uint64_t)2ULL);
                        uint64_t t148 = (uintptr_t)t146;
                        if (t147 > t148 || t148 > (uintptr_t)t146) gm_trap_slice(t147, t148, t146, gm_srcruugaa9g5kd5, 756, 49);
                        uint64_t t149 = ((uintptr_t)t146) - (uintptr_t)((uint64_t)2ULL);
                        gm_b16_8 t150;
                        GM_ST(void *, (uint8_t *)&t150, (void *)(((uint8_t *)t145 + (uintptr_t)((uint64_t)2ULL) * 152)));
                        GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(t149));
                        gm_tl874t2atnlh3 t151 = gm_l2;
                        gm_th1g69d7vpipg t152;
                        GM_ST(uint8_t, (uint8_t *)&t152 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t152 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t152 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t152 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t152 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&t152 + 32, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)1ULL));
                        GM_ST(void *, ((uint8_t *)&t152 + 8), t143);
                        void * t153 = gm_f_build_write_k6dcf8r((void *)NULL, cx, NULL, t142, &t152, t144, t150, t151);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t153;
                        goto gm_fret;
                    }
                    gm_l24 = ((void *)0);
                    goto gm_lb17;
                }
gm_lb18:;
                void * t154 = gm_l0;
                void * t155 = GM_LD(void *, ((uint8_t *)t154));
                gm_tl874t2atnlh3 t156 = gm_l2;
                void * t157 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t155, t156);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t157;
                goto gm_fret;
                gm_l24 = ((void *)0);
            }
gm_lb17:;
            void * t158 = gm_l24;
            gm_l23 = t158;
            goto gm_lb15;
        }
gm_lb16:;
        void * t159 = gm_l0;
        void * t160 = GM_LD(void *, ((uint8_t *)t159));
        gm_tl874t2atnlh3 t161 = gm_l2;
        void * t162 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t160, t161);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t162;
        goto gm_fret;
        gm_l23 = ((void *)0);
    }
gm_lb15:;
    void * t163 = gm_l23;
    F.ret = t163;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
