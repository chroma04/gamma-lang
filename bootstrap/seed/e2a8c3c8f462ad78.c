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
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; } gm_t4q2b5ibsrdik;
typedef struct { int64_t a[4]; } gm_t767tucha9lsh;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; int32_t v1; } f1; } gm_tsoiri44d0i6q;
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
typedef struct gm_cssufuop7ld70p { gm_cs6mnftt383dnt f0; } gm_cssufuop7ld70p;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; int64_t v1; } f1; } gm_t11mbkfrj7jag;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t4q2b5ibsrdik) == 6 && _Alignof(gm_t4q2b5ibsrdik) == 1 && offsetof(gm_t4q2b5ibsrdik, f0) == 0 && offsetof(gm_t4q2b5ibsrdik, f1) == 1 && offsetof(gm_t4q2b5ibsrdik, f2) == 2 && offsetof(gm_t4q2b5ibsrdik, f3) == 3 && offsetof(gm_t4q2b5ibsrdik, f4) == 4 && offsetof(gm_t4q2b5ibsrdik, f5) == 5, "layout of `OpenOptions`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
typedef struct { gm_t4ce0jd3tdro4 f0; uint8_t f1; uint8_t pe[7]; } gm_t6ie8iajlnpt1;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
_Static_assert(sizeof(gm_t767tucha9lsh) == 32 && _Alignof(gm_t767tucha9lsh) == 8 && offsetof(gm_t767tucha9lsh, a) == 0, "layout of `[4]i64`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; uint64_t f1; } gm_te0mgnjdphs16;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tsoiri44d0i6q v1; } f1; } gm_tlmjd3nndlf3r;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_tsoiri44d0i6q f0; uint8_t f1; uint8_t pe[3]; } gm_tqnlpelep1582;
_Static_assert(sizeof(gm_tsoiri44d0i6q) == 8 && _Alignof(gm_tsoiri44d0i6q) == 4 && offsetof(gm_tsoiri44d0i6q, f0) == 0 && offsetof(gm_tsoiri44d0i6q, f1) == 4, "layout of `ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; uint16_t v1; } f1; } gm_tvcqs9u9iqpct;
_Static_assert(sizeof(gm_cssufuop7ld70p) == 16 && _Alignof(gm_cssufuop7ld70p) == 8 && offsetof(gm_cssufuop7ld70p, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t11mbkfrj7jag) == 16 && _Alignof(gm_t11mbkfrj7jag) == 8 && offsetof(gm_t11mbkfrj7jag, f0) == 0 && offsetof(gm_t11mbkfrj7jag, f1) == 8, "layout of `IoError!i64`");
typedef struct { gm_t617vr72bd7b3 f0; uint8_t f1; uint8_t pe[7]; } gm_t11t9d8s5diq9;
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; uint8_t p3[5]; gm_th2lqbo77pvsc f3; gm_b16_8 f4; uint8_t f5; uint8_t f6; uint8_t p7[6]; gm_th2lqbo77pvsc f7; } gm_t32dckm4jfarl;
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
_Static_assert(sizeof(gm_t6ie8iajlnpt1) == 16 && _Alignof(gm_t6ie8iajlnpt1) == 8 && offsetof(gm_t6ie8iajlnpt1, f0) == 0 && offsetof(gm_t6ie8iajlnpt1, f1) == 8, "layout of `?Duration`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_te0mgnjdphs16) == 16 && _Alignof(gm_te0mgnjdphs16) == 8 && offsetof(gm_te0mgnjdphs16, f0) == 0 && offsetof(gm_te0mgnjdphs16, f1) == 8, "layout of `Chunk`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_tb40qn7hk0tl9 f0; uint8_t f1; uint8_t pe[7]; } gm_th6bh7gc364t4;
typedef struct { gm_te0mgnjdphs16 f0; uint8_t f1; uint8_t pe[7]; } gm_thdrvp9q0u7b5;
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
_Static_assert(sizeof(gm_tlmjd3nndlf3r) == 12 && _Alignof(gm_tlmjd3nndlf3r) == 4 && offsetof(gm_tlmjd3nndlf3r, f0) == 0 && offsetof(gm_tlmjd3nndlf3r, f1) == 4, "layout of `IoError!ExitStatus`");
_Static_assert(sizeof(gm_tqnlpelep1582) == 12 && _Alignof(gm_tqnlpelep1582) == 4 && offsetof(gm_tqnlpelep1582, f0) == 0 && offsetof(gm_tqnlpelep1582, f1) == 8, "layout of `?ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tqnlpelep1582 v1; } f1; } gm_tr6norheal11n;
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
_Static_assert(sizeof(gm_tvcqs9u9iqpct) == 12 && _Alignof(gm_tvcqs9u9iqpct) == 4 && offsetof(gm_tvcqs9u9iqpct, f0) == 0 && offsetof(gm_tvcqs9u9iqpct, f1) == 4, "layout of `IoError!u16`");
_Static_assert(sizeof(gm_t11t9d8s5diq9) == 24 && _Alignof(gm_t11t9d8s5diq9) == 8 && offsetof(gm_t11t9d8s5diq9, f0) == 0 && offsetof(gm_t11t9d8s5diq9, f1) == 16, "layout of `?DirEntry`");
_Static_assert(sizeof(gm_t32dckm4jfarl) == 80 && _Alignof(gm_t32dckm4jfarl) == 8 && offsetof(gm_t32dckm4jfarl, f0) == 0 && offsetof(gm_t32dckm4jfarl, f1) == 1 && offsetof(gm_t32dckm4jfarl, f2) == 2 && offsetof(gm_t32dckm4jfarl, f3) == 8 && offsetof(gm_t32dckm4jfarl, f4) == 32 && offsetof(gm_t32dckm4jfarl, f5) == 48 && offsetof(gm_t32dckm4jfarl, f6) == 49 && offsetof(gm_t32dckm4jfarl, f7) == 56, "layout of `SpawnOptions`");
_Static_assert(sizeof(gm_th6bh7gc364t4) == 48 && _Alignof(gm_th6bh7gc364t4) == 8 && offsetof(gm_th6bh7gc364t4, f0) == 0 && offsetof(gm_th6bh7gc364t4, f1) == 40, "layout of `?SourceLocation`");
_Static_assert(sizeof(gm_thdrvp9q0u7b5) == 24 && _Alignof(gm_thdrvp9q0u7b5) == 8 && offsetof(gm_thdrvp9q0u7b5, f0) == 0 && offsetof(gm_thdrvp9q0u7b5, f1) == 16, "layout of `?Chunk`");
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t11t9d8s5diq9 v1; } f1; } gm_tiuq7k5hm0kak;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_thdrvp9q0u7b5 v1; } f1; } gm_tlbmih0s72in3;
_Static_assert(sizeof(gm_tr6norheal11n) == 16 && _Alignof(gm_tr6norheal11n) == 4 && offsetof(gm_tr6norheal11n, f0) == 0 && offsetof(gm_tr6norheal11n, f1) == 4, "layout of `IoError!?ExitStatus`");
typedef struct { uint64_t f0; gm_th6bh7gc364t4 f1; } gm_ts5u7codfocvn;
_Static_assert(sizeof(gm_tiuq7k5hm0kak) == 32 && _Alignof(gm_tiuq7k5hm0kak) == 8 && offsetof(gm_tiuq7k5hm0kak, f0) == 0 && offsetof(gm_tiuq7k5hm0kak, f1) == 8, "layout of `IoError!?DirEntry`");
typedef struct { gm_ts5u7codfocvn f0; uint8_t f1; uint8_t pe[7]; } gm_tl9turq9ndgsc;
_Static_assert(sizeof(gm_tlbmih0s72in3) == 32 && _Alignof(gm_tlbmih0s72in3) == 8 && offsetof(gm_tlbmih0s72in3, f0) == 0 && offsetof(gm_tlbmih0s72in3, f1) == 8, "layout of `IoError!?Chunk`");
_Static_assert(sizeof(gm_ts5u7codfocvn) == 56 && _Alignof(gm_ts5u7codfocvn) == 8 && offsetof(gm_ts5u7codfocvn, f0) == 0 && offsetof(gm_ts5u7codfocvn, f1) == 8, "layout of `LiveBlock`");
_Static_assert(sizeof(gm_tl9turq9ndgsc) == 64 && _Alignof(gm_tl9turq9ndgsc) == 8 && offsetof(gm_tl9turq9ndgsc, f0) == 0 && offsetof(gm_tl9turq9ndgsc, f1) == 56, "layout of `?LiveBlock`");
struct gm_fr_accept_15vn1a6 {
    gm_frame h;
    gm_t62ebbi2i5rkd ret;
};
struct gm_fr_canonical_t3snlrj {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_chars_232hkk6 {
    gm_frame h;
    uint64_t l1; /* n */
    uint64_t ret;
    gm_b0_1 w0;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_close_11nl66l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_53k6vs5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_dir_0e8mp6u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_in_eo0irk1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_close_listener_b6ukjmt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_connect_36meuhq {
    gm_frame h;
    gm_t62ebbi2i5rkd ret;
};
struct gm_fr_current_6okgms6 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_current_onsc2ss {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_current_u1p43u2 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_cwd_ngpjv66 {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_default_alloc_ebarq44 {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_exhausted_3grjusa {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_5lc78et {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_exhausted_s2p2nkr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fill_22aga7m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_vnrhqrs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_get_ptr_o6r20s1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_heap_alloc_3fj7sbi {
    gm_frame h;
    void * ret;
};
struct gm_fr_heap_allocator_gihki37 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_heap_free_5m809t7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_heap_remap_c8h22n9 {
    gm_frame h;
    void * ret;
};
struct gm_fr_heap_resize_493jqcr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_io_error_h43olo2 {
    gm_frame h;
    gm_toe5fmr3vvf4d ret;
};
struct gm_fr_io_result_olh5erq {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_io_unit_ugl1g10 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_io_value_j2n57b1 {
    gm_frame h;
    gm_t11mbkfrj7jag ret;
};
struct gm_fr_kill_8v899g8 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_kind_from_3c6rbh2 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_listen_kl9dnd4 {
    gm_frame h;
    gm_t62ebbi2i5rkd ret;
};
struct gm_fr_local_port_fd8s6j8 {
    gm_frame h;
    gm_tvcqs9u9iqpct ret;
};
struct gm_fr_lstat_hbg7r6g {
    gm_frame h;
    gm_tih6h4avv5nrb ret;
};
struct gm_fr_make_dir_1t4arv4 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_next_entry_n3gkt81 {
    gm_frame h;
    gm_tiuq7k5hm0kak ret;
};
struct gm_fr_now_p8vlouj {
    gm_frame h;
    gm_t4ce0jd3tdro4 ret;
};
struct gm_fr_open_dir_ceoapj6 {
    gm_frame h;
    gm_t62ebbi2i5rkd ret;
};
struct gm_fr_open_gbhh6fh {
    gm_frame h;
    gm_t62ebbi2i5rkd ret;
};
struct gm_fr_peer_5rs296h {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_read_b2n9j42 {
    gm_frame h;
    gm_tlbmih0s72in3 ret;
};
struct gm_fr_read_f09j3qc {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_read_fk6a98u {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_read_link_0d4u7dl {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_recv_41ep4iu {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_remove_76fgbp0 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_remove_dir_nhpml3g {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_rename_dqa4bml {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_runes_5kk1v3e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_seek_11cdbc9 {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_send_699ggsa {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_set_mode_kk3v98r {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_set_modified_7gijlha {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_set_timeouts_8l0b8ji {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_shutdown_e50f32k {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_sleep_rf5gk7e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_spawn_7o8nvfp {
    gm_frame h;
    gm_t32dckm4jfarl l2; /* o */
    gm_t62ebbi2i5rkd ret;
};
struct gm_fr_stat_6bqg3dt {
    gm_frame h;
    gm_tih6h4avv5nrb ret;
};
struct gm_fr_stdio_flags_p5ii4hd {
    gm_frame h;
    gm_t32dckm4jfarl l0; /* o */
    uint32_t ret;
};
struct gm_fr_symlink_fhj1h12 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_sync_m3pjvgu {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_system_io_mcjcl9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_system_output_eg72lom {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_system_terminal_4teh9i3 {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_tag_78nb3u9 {
    gm_frame h;
    gm_tb40qn7hk0tl9 l2; /* site */
    gm_b0_1 ret;
};
struct gm_fr_terminal_7m6t6lt {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_terminal_mitngoh {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_terminal_r947s1t {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_timeout_ns_khm4a6r {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_too_large_vf5v1e4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_track_alloc_ef9b553 {
    gm_frame h;
    void * ret;
    gm_b0_1 w0;
};
struct gm_fr_track_free_n3n5osq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_track_resize_3vjj8df {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trapping_6oah7tu {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_truncate_u77h8g8 {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_try_wait_t5gcjs5 {
    gm_frame h;
    gm_tr6norheal11n ret;
};
struct gm_fr_wait_1di9pr0 {
    gm_frame h;
    gm_tlmjd3nndlf3r ret;
};
struct gm_fr_wall_dv4sh0r {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_write_2rmcpm1 {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
struct gm_fr_write_c68fv28 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_gon8k32 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_i4br0hj {
    gm_frame h;
    gm_thf5kr0is9u9i ret;
};
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_accept_15vn1a6(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_canonical_t3snlrj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_11nl66l(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_53k6vs5(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_dir_0e8mp6u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_in_eo0irk1(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_listener_b6ukjmt(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_connect_36meuhq(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_6okgms6(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_onsc2ss(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_u1p43u2(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_cwd_ngpjv66(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_default_alloc_ebarq44(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_3grjusa(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_5lc78et(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_rvvnnor(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_s2p2nkr(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fill_22aga7m(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_58mj7o5(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vnrhqrs(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
inline __attribute__((aligned(4))) void * gm_f_get_ptr_o6r20s1(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void * gm_f_heap_alloc_3fj7sbi(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_heap_allocator_gihki37(void);
inline __attribute__((aligned(4))) void gm_f_heap_free_5m809t7(void * a0, void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) void * gm_f_heap_remap_c8h22n9(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) uint8_t gm_f_heap_resize_493jqcr(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_toe5fmr3vvf4d gm_f_io_error_h43olo2(int64_t a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_io_result_olh5erq(int64_t a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_io_unit_ugl1g10(int64_t a0);
inline __attribute__((aligned(4))) gm_t11mbkfrj7jag gm_f_io_value_j2n57b1(int64_t a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_kill_8v899g8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_kind_from_3c6rbh2(int64_t a0);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_listen_kl9dnd4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint16_t a2);
__attribute__((aligned(4))) gm_tvcqs9u9iqpct gm_f_local_port_fd8s6j8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) void gm_f_lstat_hbg7r6g(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_make_dir_1t4arv4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_next_entry_n3gkt81(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t4ce0jd3tdro4 gm_f_now_p8vlouj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_open_dir_ceoapj6(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_open_gbhh6fh(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_t4q2b5ibsrdik a2);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_peer_5rs296h(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_6kg1l5a(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) void gm_f_read_b2n9j42(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_f09j3qc(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_fk6a98u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_link_0d4u7dl(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_recv_41ep4iu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_76fgbp0(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_dir_nhpml3g(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_remove_f5r5ejv(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_rename_dqa4bml(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_runes_5kk1v3e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_runes_5kk1v3e_s5d70om(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_seek_11cdbc9(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, int64_t a2, gm_t9qkh0rsooc8d a3);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_send_699ggsa(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_mode_kk3v98r(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_modified_7gijlha(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, int64_t a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_timeouts_8l0b8ji(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t6ie8iajlnpt1 a2, gm_t6ie8iajlnpt1 a3);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_shutdown_e50f32k(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sleep_rf5gk7e(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_spawn_7o8nvfp(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_stat_6bqg3dt(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_stdio_flags_p5ii4hd(const void * a0);
__attribute__((aligned(4))) uint32_t gm_f_stdio_flags_p5ii4hd_c(gm_t32dckm4jfarl a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_symlink_fhj1h12(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_sync_m3pjvgu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_io_mcjcl9m(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_output_eg72lom(void);
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_system_terminal_4teh9i3(int32_t a0);
__attribute__((aligned(4))) void gm_f_tag_78nb3u9(void * a0, gm_cs6mnftt383dnt a1, const void * a2);
__attribute__((aligned(4))) void gm_f_tag_78nb3u9_c(void * a0, gm_cs6mnftt383dnt a1, gm_tb40qn7hk0tl9 a2);
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_7m6t6lt(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_mitngoh(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_r947s1t(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_timeout_ns_khm4a6r(gm_t6ie8iajlnpt1 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_too_large_vf5v1e4(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_too_large_vf5v1e4_s6gdnl4(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void * gm_f_track_alloc_ef9b553(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_track_free_n3n5osq(void * a0, void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) uint8_t gm_f_track_resize_3vjj8df(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_truncate_u77h8g8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, uint64_t a2);
__attribute__((aligned(4))) gm_tr6norheal11n gm_f_try_wait_t5gcjs5(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
__attribute__((aligned(4))) gm_tlmjd3nndlf3r gm_f_wait_1di9pr0(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) int64_t gm_f_wall_dv4sh0r(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_2rmcpm1(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_c68fv28(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gon8k32(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_i4br0hj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
extern uint8_t gm_cf807b860br[32] __attribute__((aligned(8)));
extern uint8_t gm_cgd1khc5sal[32] __attribute__((aligned(8)));
extern void *const gm_hd3vv13rje3f[];
extern const uint8_t gm_s1okgcsikv9p1[38];
extern const uint8_t gm_sidpdvffdra02[14];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcgr7vbgb5cqmg[];
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_canonical_t3snlrj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_canonical_t3snlrj F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_canonical((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_src2ah81i3aa8hm, 660, 70);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t2cmv53p8kr8d t4;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t4 + 0), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_11nl66l(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_11nl66l F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_net_close(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_53k6vs5(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_53k6vs5 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_fs_close(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_dir_0e8mp6u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_dir_0e8mp6u F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* d */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_fs_close_dir(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_in_eo0irk1(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_in_eo0irk1 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_proc_close_in(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_listener_b6ukjmt(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_close_listener_b6ukjmt F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* l */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_net_close(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_6okgms6(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0) {
    struct gm_fr_current_6okgms6 F;
    gm_t2cmv53p8kr8d gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3mf58gv9kf3n t2 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)&gm_l0));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_onsc2ss(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0) {
    struct gm_fr_current_onsc2ss F;
    gm_t2cmv53p8kr8d gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3mf58gv9kf3n t2 = GM_LD(gm_t3mf58gv9kf3n, ((uint8_t *)&gm_l0));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_u1p43u2(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_u1p43u2 F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3mf58gv9kf3n t2 = gm_l0;
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_cwd_ngpjv66(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_cwd_ngpjv66 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_cwd((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_thf5kr0is9u9i t4 = gm_f_io_result_olh5erq(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_default_alloc_ebarq44(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_default_alloc_ebarq44 F;
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_heap_allocator_gihki37());
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
gm_fprop:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_3grjusa(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_3grjusa F;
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
    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), gm_src2ah81i3aa8hm, 642, 37);
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_5lc78et(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_5lc78et F;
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
    if (!pn4) gm_trap("no handler installed for effect `Alloc`", gm_src2ah81i3aa8hm, 633, 37);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_s2p2nkr(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_s2p2nkr F;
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
    gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), gm_src2ah81i3aa8hm, 657, 37);
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fill_22aga7m(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_fill_22aga7m F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_rand_fill((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vnrhqrs(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_for_body_vnrhqrs F;
    uint32_t gm_l0; /* <item> */
    GM_STACK_CHECK_SHALLOW(&F, 20u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_chars_232hkk6 *)((&F.h)->up))->l1));
            uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
            if (o6) gm_trap("integer overflow in `+`", gm_srcgr7vbgb5cqmg, 206, 25);
            uint64_t t7 = r5;
            GM_ST(uint64_t, ((uint8_t *)&((struct gm_fr_chars_232hkk6 *)((&F.h)->up))->l1), t7);
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcgr7vbgb5cqmg, 206, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_get_ptr_o6r20s1(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ptr_o6r20s1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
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
    gm_tf5srh4mp4b3i t4 = gm_f_find_58mj7o5(t2, t3);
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
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbsc23is03ttm, 150, 13);
    void * t11 = (void *)((((uint8_t *)t8) + (uintptr_t)t10 * 72) + 16);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_heap_alloc_3fj7sbi(void * a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_alloc_3fj7sbi F;
    void * gm_l0; /* data */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    if ((t3) == 0 || ((t3) & ((t3) - 1)) != 0) gm_trap("allocation alignment is not a power of two", gm_src2ah81i3aa8hm, 678, 65);
    void * t4 = gm_heap_alloc(t2, t3);
    void * t5 = t4;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_heap_allocator_gihki37(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_allocator_gihki37 F;
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = (void *)((uint8_t *)gm_cgd1khc5sal);
    void * t3 = (void *)((uint8_t *)gm_cgd1khc5sal);
    gm_t3mf58gv9kf3n t4;
    GM_ST(void *, ((uint8_t *)&t4 + 0), t2);
    GM_ST(void *, ((uint8_t *)&t4 + 8), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_heap_free_5m809t7(void * a0, void * a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_free_5m809t7 F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l1;
    uint64_t t3 = gm_l2;
    uint64_t t4 = gm_l3;
    gm_heap_free(t2, t3, t4, gm_src2ah81i3aa8hm, 683, 5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void * gm_f_heap_remap_c8h22n9(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_remap_c8h22n9 F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* old */
    uint64_t gm_l3; /* new */
    uint64_t gm_l4; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l1;
    uint64_t t3 = gm_l2;
    uint64_t t4 = gm_l3;
    uint64_t t5 = gm_l4;
    void * t6 = gm_heap_remap(t2, t3, t4, t5);
    void * t7 = t6;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_heap_resize_493jqcr(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heap_resize_493jqcr F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* old */
    uint64_t gm_l3; /* new */
    uint64_t gm_l4; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_io_result_olh5erq(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_result_olh5erq F;
    int64_t gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((int64_t)0LL));
    if (t3) {
        int64_t t4 = gm_l0;
        if (!((int64_t)(t4) >= 0)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 230, 24);
        uint64_t t5 = (uint64_t)t4;
        gm_thf5kr0is9u9i t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        ((uint8_t *)&t6)[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
        F.ret = t6;
        goto gm_fret;
    }
    int64_t t7 = gm_l0;
    gm_toe5fmr3vvf4d t8 = gm_f_io_error_h43olo2(t7);
    gm_thf5kr0is9u9i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    ((uint8_t *)&t9)[0] = 1;
    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t9 + 8), t8);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_io_unit_ugl1g10(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_unit_ugl1g10 F;
    int64_t gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t11mbkfrj7jag gm_l1;
    int64_t t2 = gm_l0;
    gm_t11mbkfrj7jag t3 = gm_f_io_value_j2n57b1(t2);
    gm_l1 = t3;
    uint8_t t4 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t4) {
    } else {
        gm_toe5fmr3vvf4d t5 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l1) + 8));
        gm_ttln0d0hd70en t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        ((uint8_t *)&t6)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t6 + 4), t5);
        F.ret = t6;
        goto gm_fret;
    }
    int64_t t7 = GM_LD(int64_t, (((uint8_t *)&gm_l1) + 8));
    gm_ttln0d0hd70en t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 8, 0);
    ((uint8_t *)&t8)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t8 + 4), GM_ZERO(gm_b0_1));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t11mbkfrj7jag gm_f_io_value_j2n57b1(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_value_j2n57b1 F;
    int64_t gm_l0; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((int64_t)0LL));
    if (t3) {
        int64_t t4 = gm_l0;
        gm_t11mbkfrj7jag t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
        ((uint8_t *)&t5)[0] = 0;
        GM_ST(int64_t, ((uint8_t *)&t5 + 8), t4);
        F.ret = t5;
        goto gm_fret;
    }
    int64_t t6 = gm_l0;
    gm_toe5fmr3vvf4d t7 = gm_f_io_error_h43olo2(t6);
    gm_t11mbkfrj7jag t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    ((uint8_t *)&t8)[0] = 1;
    GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t8 + 8), t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_kill_8v899g8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_kill_8v899g8 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_proc_kill(t2);
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_make_dir_1t4arv4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_make_dir_1t4arv4 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_make_dir((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t4ce0jd3tdro4 gm_f_now_p8vlouj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_now_p8vlouj F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_clock_now();
    gm_t4ce0jd3tdro4 t3;
    GM_ST(uint64_t, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_peer_5rs296h(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_peer_5rs296h F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_net_peer(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_f09j3qc(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_read_f09j3qc F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* buf */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_sys_read((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_thf5kr0is9u9i t4 = gm_f_io_result_olh5erq(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_fk6a98u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_read_fk6a98u F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_read(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_link_0d4u7dl(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_read_link_0d4u7dl F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_read_link((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_recv_41ep4iu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_recv_41ep4iu F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_b16_8 gm_l2; /* buf */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_net_recv(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_76fgbp0(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_remove_76fgbp0 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_remove((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_dir_nhpml3g(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_remove_dir_nhpml3g F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_remove_dir((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_rename_dqa4bml(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_rename_dqa4bml F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* from */
    gm_b16_8 gm_l2; /* to */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_rename((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_send_699ggsa(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_send_699ggsa F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_b16_8 gm_l2; /* bytes */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_net_send(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_mode_kk3v98r(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_set_mode_kk3v98r F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    uint32_t gm_l2; /* mode */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    uint32_t t3 = gm_l2;
    int64_t t4 = gm_fs_set_mode((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), t3);
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_modified_7gijlha(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, int64_t a2) {
    struct gm_fr_set_modified_7gijlha F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    int64_t gm_l2; /* ns */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_l2;
    int64_t t4 = gm_fs_set_modified((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), t3);
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_timeouts_8l0b8ji(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t6ie8iajlnpt1 a2, gm_t6ie8iajlnpt1 a3) {
    struct gm_fr_set_timeouts_8l0b8ji F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_t6ie8iajlnpt1 gm_l2; /* recv */
    gm_t6ie8iajlnpt1 gm_l3; /* send */
    GM_STACK_CHECK(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_t6ie8iajlnpt1 t3 = gm_l2;
    uint64_t t4 = gm_f_timeout_ns_khm4a6r(t3);
    gm_t6ie8iajlnpt1 t5 = gm_l3;
    uint64_t t6 = gm_f_timeout_ns_khm4a6r(t5);
    int64_t t7 = gm_net_set_timeouts(t2, t4, t6);
    gm_ttln0d0hd70en t8 = gm_f_io_unit_ugl1g10(t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_shutdown_e50f32k(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_shutdown_e50f32k F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* s */
    gm_t9qkh0rsooc8d gm_l2; /* how */
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_t9qkh0rsooc8d t3 = gm_l2;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)&t3));
    uint32_t t5 = (uint32_t)t4;
    int64_t t6 = gm_net_shutdown(t2, t5);
    gm_ttln0d0hd70en t7 = gm_f_io_unit_ugl1g10(t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sleep_rf5gk7e(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_sleep_rf5gk7e F;
    gm_b0_1 gm_l0; /* self */
    gm_t4ce0jd3tdro4 gm_l1; /* d */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    gm_clock_sleep(t2);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_symlink_fhj1h12(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_symlink_fhj1h12 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* target */
    gm_b16_8 gm_l2; /* path */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_symlink((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_sync_m3pjvgu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_sync_m3pjvgu F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_fs_sync(t2);
    gm_ttln0d0hd70en t4 = gm_f_io_unit_ugl1g10(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_io_mcjcl9m(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_system_io_mcjcl9m F;
    GM_STACK_CHECK_SHALLOW(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_system_output_eg72lom(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_system_output_eg72lom F;
    GM_STACK_CHECK_SHALLOW(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_system_terminal_4teh9i3(int32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_system_terminal_4teh9i3 F;
    int32_t gm_l0; /* fd */
    int64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int32_t t2 = gm_l0;
    int64_t t3 = gm_term_size(t2);
    gm_l1 = t3;
    int64_t t4 = gm_l1;
    uint8_t t5 = (t4 < ((int64_t)0LL));
    if (t5) {
        gm_t736djc66po0l t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    int64_t t7 = gm_l1;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)32ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "i64", gm_src2ah81i3aa8hm, 271, 31);
    int64_t t9 = (int64_t)(t7 >> (int)n8);
    uint32_t t10 = (uint32_t)t9;
    int64_t t11 = gm_l1;
    int64_t t12 = (int64_t)(t11 & ((int64_t)4294967295LL));
    uint32_t t13 = (uint32_t)t12;
    gm_tcc1rq4n1avb2 t14;
    GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t10);
    GM_ST(uint32_t, ((uint8_t *)&t14 + 4), t13);
    gm_t736djc66po0l t15;
    GM_ST(uint8_t, (uint8_t *)&t15 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 10, 0);
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t15), t14);
    ((uint8_t *)&t15)[8] = 1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_7m6t6lt(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_terminal_7m6t6lt F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t736djc66po0l t2 = gm_f_system_terminal_4teh9i3(((int32_t)1LL));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_mitngoh(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_terminal_mitngoh F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t736djc66po0l t2 = gm_f_system_terminal_4teh9i3(((int32_t)2LL));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_r947s1t(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_terminal_r947s1t F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t736djc66po0l t2 = gm_f_system_terminal_4teh9i3(((int32_t)0LL));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_timeout_ns_khm4a6r(gm_t6ie8iajlnpt1 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_timeout_ns_khm4a6r F;
    gm_t6ie8iajlnpt1 gm_l0; /* d */
    gm_t4ce0jd3tdro4 gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l0))[8] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_t4ce0jd3tdro4 t5 = GM_LD(gm_t4ce0jd3tdro4, ((uint8_t *)&gm_l0));
            gm_l1 = t5;
            uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
            uint64_t t7 = (t6 > ((uint64_t)1ULL) ? t6 : ((uint64_t)1ULL));
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = ((uint64_t)0ULL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_too_large_vf5v1e4(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_too_large_vf5v1e4 F;
    uint64_t gm_l0; /* align */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_src2ah81i3aa8hm, 663, 55);
    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn3->clauses[1])(pn3->env, pn3->hctx, pn3, ((uint64_t)18446744073709551615ULL), t2);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_too_large_vf5v1e4_s6gdnl4(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_too_large_vf5v1e4 F;
    uint64_t gm_l0; /* align */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_f_exhausted_rvvnnor(cx->env, cx->hctx, cx, ((uint64_t)18446744073709551615ULL), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_track_resize_3vjj8df(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_track_resize_3vjj8df F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* old */
    uint64_t gm_l3; /* new */
    uint64_t gm_l4; /* align */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trapping_6oah7tu F;
    gm_t3mf58gv9kf3n gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_t3mf58gv9kf3n, a0);
    gm_t3mf58gv9kf3n t2 = gm_l0;
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
gm_fprop:
    return GM_CONV(gm_cssufuop7ld70p, F.ret);
}
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_truncate_u77h8g8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, uint64_t a2) {
    struct gm_fr_truncate_u77h8g8 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    uint64_t gm_l2; /* size */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    uint64_t t3 = gm_l2;
    int64_t t4 = gm_fs_truncate(t2, t3);
    gm_ttln0d0hd70en t5 = gm_f_io_unit_ugl1g10(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int64_t gm_f_wall_dv4sh0r(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0) {
    struct gm_fr_wall_dv4sh0r F;
    gm_b0_1 gm_l0; /* self */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t t2 = gm_clock_wall();
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_2rmcpm1(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_write_2rmcpm1 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    gm_b16_8 gm_l2; /* bytes */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_proc_write_in(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_c68fv28(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_write_c68fv28 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* bytes */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_sys_write(((int32_t)2LL), (void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_gon8k32(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_write_gon8k32 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* bytes */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_sys_write(((int32_t)1LL), (void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_i4br0hj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_write_i4br0hj F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    gm_b16_8 gm_l2; /* bytes */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_write(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_thf5kr0is9u9i t5 = gm_f_io_result_olh5erq(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_accept_15vn1a6(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_accept_15vn1a6 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* l */
    int64_t gm_l2; /* h */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t11mbkfrj7jag gm_l3;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_net_accept(t2);
    gm_t11mbkfrj7jag t4 = gm_f_io_value_j2n57b1(t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t5) {
    } else {
        gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l3) + 8));
        gm_t62ebbi2i5rkd t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t7 + 8), t6);
        F.ret = t7;
        goto gm_fret;
    }
    int64_t t8 = GM_LD(int64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l2 = t8;
    int64_t t9 = gm_l2;
    gm_tm98ap4112hee t10;
    GM_ST(int64_t, ((uint8_t *)&t10 + 0), t9);
    gm_t62ebbi2i5rkd t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
    ((uint8_t *)&t11)[0] = 0;
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t11 + 8), t10);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_canonical_t3snlrj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_close_11nl66l(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_close_53k6vs5(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_close_dir_0e8mp6u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_close_in_eo0irk1(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_close_listener_b6ukjmt(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_connect_36meuhq(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint16_t a2) {
    struct gm_fr_connect_36meuhq F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* host */
    uint16_t gm_l2; /* port */
    int64_t gm_l3; /* h */
    GM_STACK_CHECK(&F, 181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t11mbkfrj7jag gm_l4;
    gm_b16_8 t2 = gm_l1;
    uint16_t t3 = gm_l2;
    int64_t t4 = gm_net_connect((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), t3);
    gm_t11mbkfrj7jag t5 = gm_f_io_value_j2n57b1(t4);
    gm_l4 = t5;
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t6) {
    } else {
        gm_toe5fmr3vvf4d t7 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l4) + 8));
        gm_t62ebbi2i5rkd t8;
        GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
        ((uint8_t *)&t8)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t8 + 8), t7);
        F.ret = t8;
        goto gm_fret;
    }
    int64_t t9 = GM_LD(int64_t, (((uint8_t *)&gm_l4) + 8));
    gm_l3 = t9;
    int64_t t10 = gm_l3;
    gm_tm98ap4112hee t11;
    GM_ST(int64_t, ((uint8_t *)&t11 + 0), t10);
    gm_t62ebbi2i5rkd t12;
    GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
    ((uint8_t *)&t12)[0] = 0;
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t12 + 8), t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_6okgms6(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
extern __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_onsc2ss(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
extern __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_u1p43u2(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_cwd_ngpjv66(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_default_alloc_ebarq44(void);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_3grjusa(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_5lc78et(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_s2p2nkr(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0, uint64_t a1, uint64_t a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fill_22aga7m(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) void * gm_f_heap_alloc_3fj7sbi(void * a0, uint64_t a1, uint64_t a2);
extern __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_heap_allocator_gihki37(void);
extern __attribute__((aligned(4))) void gm_f_heap_free_5m809t7(void * a0, void * a1, uint64_t a2, uint64_t a3);
extern __attribute__((aligned(4))) void * gm_f_heap_remap_c8h22n9(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
extern __attribute__((aligned(4))) uint8_t gm_f_heap_resize_493jqcr(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_toe5fmr3vvf4d gm_f_io_error_h43olo2(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_io_error_h43olo2 F;
    int64_t gm_l0; /* n */
    gm_toe5fmr3vvf4d gm_l1; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 313u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l2;
    int64_t t16 = gm_l0;
    uint8_t t17 = (t16 <= ((int64_t)-1000LL));
    if (t17) {
        int64_t t18 = gm_l0;
        int64_t r19; bool o20 = __builtin_sub_overflow(((int64_t)-1000LL), t18, &r19);
        if (o20) gm_trap("integer overflow in `-`", gm_src2ah81i3aa8hm, 243, 36);
        int64_t t21 = r19;
        if (!((int64_t)(t21) >= -2147483647LL - 1 && (int64_t)(t21) <= 2147483647LL)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 243, 35);
        int32_t t22 = (int32_t)t21;
        gm_toe5fmr3vvf4d t23;
        GM_ST(uint8_t, (uint8_t *)&t23 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t23 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)13ULL));
        GM_ST(int32_t, ((uint8_t *)&t23 + 4), t22);
        F.ret = t23;
        goto gm_fret;
    }
    int64_t t24 = gm_l0;
    int64_t r25; bool o26 = __builtin_sub_overflow(((int64_t)-1LL), t24, &r25);
    if (o26) gm_trap("integer overflow in `-`", gm_src2ah81i3aa8hm, 244, 24);
    int64_t t27 = r25;
    gm_l2 = t27;
    {
        {
            int64_t t28 = gm_l2;
            uint8_t t29 = ((t28 == ((int64_t)0LL)));
            if (!t29) {
                goto gm_lb2;
            }
            gm_toe5fmr3vvf4d t30;
            GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
            gm_l1 = t30;
            goto gm_lb1;
        }
gm_lb2:;
        {
            int64_t t31 = gm_l2;
            uint8_t t32 = ((t31 == ((int64_t)1LL)));
            if (!t32) {
                goto gm_lb3;
            }
            gm_toe5fmr3vvf4d t33;
            GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)1ULL));
            gm_l1 = t33;
            goto gm_lb1;
        }
gm_lb3:;
        {
            int64_t t34 = gm_l2;
            uint8_t t35 = ((t34 == ((int64_t)2LL)));
            if (!t35) {
                goto gm_lb4;
            }
            gm_toe5fmr3vvf4d t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)2ULL));
            gm_l1 = t36;
            goto gm_lb1;
        }
gm_lb4:;
        {
            int64_t t37 = gm_l2;
            uint8_t t38 = ((t37 == ((int64_t)3LL)));
            if (!t38) {
                goto gm_lb5;
            }
            gm_toe5fmr3vvf4d t39;
            GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)3ULL));
            gm_l1 = t39;
            goto gm_lb1;
        }
gm_lb5:;
        {
            int64_t t40 = gm_l2;
            uint8_t t41 = ((t40 == ((int64_t)4LL)));
            if (!t41) {
                goto gm_lb6;
            }
            gm_toe5fmr3vvf4d t42;
            GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)4ULL));
            gm_l1 = t42;
            goto gm_lb1;
        }
gm_lb6:;
        {
            int64_t t43 = gm_l2;
            uint8_t t44 = ((t43 == ((int64_t)5LL)));
            if (!t44) {
                goto gm_lb7;
            }
            gm_toe5fmr3vvf4d t45;
            GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)5ULL));
            gm_l1 = t45;
            goto gm_lb1;
        }
gm_lb7:;
        {
            int64_t t46 = gm_l2;
            uint8_t t47 = ((t46 == ((int64_t)6LL)));
            if (!t47) {
                goto gm_lb8;
            }
            gm_toe5fmr3vvf4d t48;
            GM_ST(uint8_t, (uint8_t *)&t48 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t48 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t48 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)6ULL));
            gm_l1 = t48;
            goto gm_lb1;
        }
gm_lb8:;
        {
            int64_t t49 = gm_l2;
            uint8_t t50 = ((t49 == ((int64_t)7LL)));
            if (!t50) {
                goto gm_lb9;
            }
            gm_toe5fmr3vvf4d t51;
            GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)7ULL));
            gm_l1 = t51;
            goto gm_lb1;
        }
gm_lb9:;
        {
            int64_t t52 = gm_l2;
            uint8_t t53 = ((t52 == ((int64_t)8LL)));
            if (!t53) {
                goto gm_lb10;
            }
            gm_toe5fmr3vvf4d t54;
            GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)8ULL));
            gm_l1 = t54;
            goto gm_lb1;
        }
gm_lb10:;
        {
            int64_t t55 = gm_l2;
            uint8_t t56 = ((t55 == ((int64_t)9LL)));
            if (!t56) {
                goto gm_lb11;
            }
            gm_toe5fmr3vvf4d t57;
            GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)9ULL));
            gm_l1 = t57;
            goto gm_lb1;
        }
gm_lb11:;
        {
            int64_t t58 = gm_l2;
            uint8_t t59 = ((t58 == ((int64_t)10LL)));
            if (!t59) {
                goto gm_lb12;
            }
            gm_toe5fmr3vvf4d t60;
            GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t60 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)10ULL));
            gm_l1 = t60;
            goto gm_lb1;
        }
gm_lb12:;
        {
            int64_t t61 = gm_l2;
            uint8_t t62 = ((t61 == ((int64_t)11LL)));
            if (!t62) {
                goto gm_lb13;
            }
            gm_toe5fmr3vvf4d t63;
            GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)11ULL));
            gm_l1 = t63;
            goto gm_lb1;
        }
gm_lb13:;
        {
            gm_toe5fmr3vvf4d t64;
            GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)12ULL));
            gm_l1 = t64;
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_src2ah81i3aa8hm, 244, 18);
    }
gm_lb1:;
    gm_toe5fmr3vvf4d t65 = gm_l1;
    F.ret = t65;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_io_result_olh5erq(int64_t a0);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_io_unit_ugl1g10(int64_t a0);
extern __attribute__((aligned(4))) gm_t11mbkfrj7jag gm_f_io_value_j2n57b1(int64_t a0);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_kill_8v899g8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_kind_from_3c6rbh2(int64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_from_3c6rbh2 F;
    int64_t gm_l0; /* code */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    {
        {
            int64_t t7 = gm_l0;
            uint8_t t8 = ((t7 == ((int64_t)0LL)));
            if (!t8) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t9;
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
            gm_l1 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        {
            int64_t t10 = gm_l0;
            uint8_t t11 = ((t10 == ((int64_t)1LL)));
            if (!t11) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)1ULL));
            gm_l1 = t12;
            goto gm_lb1;
        }
gm_lb3:;
        {
            int64_t t13 = gm_l0;
            uint8_t t14 = ((t13 == ((int64_t)2LL)));
            if (!t14) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
            gm_l1 = t15;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_t9qkh0rsooc8d t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)3ULL));
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src2ah81i3aa8hm, 292, 12);
    }
gm_lb1:;
    gm_t9qkh0rsooc8d t17 = gm_l1;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_listen_kl9dnd4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint16_t a2) {
    struct gm_fr_listen_kl9dnd4 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* host */
    uint16_t gm_l2; /* port */
    int64_t gm_l3; /* h */
    GM_STACK_CHECK(&F, 181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t11mbkfrj7jag gm_l4;
    gm_b16_8 t2 = gm_l1;
    uint16_t t3 = gm_l2;
    int64_t t4 = gm_net_listen((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), t3);
    gm_t11mbkfrj7jag t5 = gm_f_io_value_j2n57b1(t4);
    gm_l4 = t5;
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t6) {
    } else {
        gm_toe5fmr3vvf4d t7 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l4) + 8));
        gm_t62ebbi2i5rkd t8;
        GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
        ((uint8_t *)&t8)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t8 + 8), t7);
        F.ret = t8;
        goto gm_fret;
    }
    int64_t t9 = GM_LD(int64_t, (((uint8_t *)&gm_l4) + 8));
    gm_l3 = t9;
    int64_t t10 = gm_l3;
    gm_tm98ap4112hee t11;
    GM_ST(int64_t, ((uint8_t *)&t11 + 0), t10);
    gm_t62ebbi2i5rkd t12;
    GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
    ((uint8_t *)&t12)[0] = 0;
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t12 + 8), t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tvcqs9u9iqpct gm_f_local_port_fd8s6j8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_local_port_fd8s6j8 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* l */
    uint64_t gm_l2; /* p */
    GM_STACK_CHECK(&F, 139u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_thf5kr0is9u9i gm_l3;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_net_local_port(t2);
    gm_thf5kr0is9u9i t4 = gm_f_io_result_olh5erq(t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t5) {
    } else {
        gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l3) + 8));
        gm_tvcqs9u9iqpct t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t7 + 4), t6);
        F.ret = t7;
        goto gm_fret;
    }
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l2 = t8;
    uint64_t t9 = gm_l2;
    if (!((uint64_t)(t9) <= 65535ULL)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 372, 16);
    uint16_t t10 = (uint16_t)t9;
    gm_tvcqs9u9iqpct t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 8, 0);
    ((uint8_t *)&t11)[0] = 0;
    GM_ST(uint16_t, ((uint8_t *)&t11 + 4), t10);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_lstat_hbg7r6g(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_lstat_hbg7r6g F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    gm_t767tucha9lsh gm_l2; /* out */
    GM_STACK_CHECK(&F, 230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t11mbkfrj7jag gm_l3;
    gm_b16_8 t2 = gm_l1;
    void * t3 = (void *)((uint8_t *)&gm_l2);
    uint64_t t4 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(t4));
    int64_t t6 = gm_fs_lstat((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t5)), GM_LD(uintptr_t, ((uint8_t *)&t5) + 8));
    gm_t11mbkfrj7jag t7 = gm_f_io_value_j2n57b1(t6);
    gm_l3 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t8) {
    } else {
        gm_toe5fmr3vvf4d t9 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l3) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out))[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 8), t9);
        goto gm_fdone;
    }
    int64_t t10 = GM_LD(int64_t, (((uint8_t *)&gm_l3) + 8));
    {
        int64_t t11 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)0ULL) * 8));
        if (!((int64_t)(t11) >= 0)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 333, 31);
        uint64_t t12 = (uint64_t)t11;
        int64_t t13 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)1ULL) * 8));
        gm_t9qkh0rsooc8d t14 = gm_f_kind_from_3c6rbh2(t13);
        int64_t t15 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)2ULL) * 8));
        int64_t t16 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)3ULL) * 8));
        if (!((int64_t)(t16) >= 0 && (int64_t)(t16) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 333, 96);
        uint32_t t17 = (uint32_t)t16;
        gm_t5j14m8ru132p t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
        GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t12);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 8), t14);
        GM_ST(int64_t, ((uint8_t *)&t18 + 16), t15);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 24), t17);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out))[0] = 0;
        GM_ST(gm_t5j14m8ru132p, ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 8), t18);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_make_dir_1t4arv4(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_next_entry_n3gkt81(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_next_entry_n3gkt81 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* d */
    gm_b16_8 gm_l2; /* buf */
    int64_t gm_l3; /* r */
    GM_STACK_CHECK(&F, 203u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_fs_next_entry(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_l3 = t4;
    int64_t t5 = gm_l3;
    uint8_t t6 = (t5 < ((int64_t)0LL));
    if (t6) {
        int64_t t7 = gm_l3;
        gm_toe5fmr3vvf4d t8 = gm_f_io_error_h43olo2(t7);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out))[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    int64_t t9 = gm_l3;
    uint8_t t10 = ((t9 == ((int64_t)0LL)));
    if (t10) {
        gm_t11t9d8s5diq9 t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out))[0] = 0;
        GM_ST(gm_t11t9d8s5diq9, ((uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 8), t11);
        goto gm_fdone;
    }
    {
        int64_t t12 = gm_l3;
        int64_t t13 = (int64_t)(t12 & ((int64_t)4294967295LL));
        uint64_t t14 = (uint64_t)t13;
        int64_t t15 = gm_l3;
        unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
        if (n16 >= 64) gm_trap_shift((uint64_t)n16, "i64", gm_src2ah81i3aa8hm, 348, 77);
        int64_t t17 = (int64_t)(t15 >> (int)n16);
        gm_t9qkh0rsooc8d t18 = gm_f_kind_from_3c6rbh2(t17);
        gm_t617vr72bd7b3 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), t14);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t19 + 8), t18);
        gm_t11t9d8s5diq9 t20;
        GM_ST(uint8_t, (uint8_t *)&t20 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t20 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 20, 0);
        GM_ST(gm_t617vr72bd7b3, ((uint8_t *)&t20), t19);
        ((uint8_t *)&t20)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out))[0] = 0;
        GM_ST(gm_t11t9d8s5diq9, ((uint8_t *)&(*(gm_tiuq7k5hm0kak *)gm_out) + 8), t20);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) gm_t4ce0jd3tdro4 gm_f_now_p8vlouj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
inline __attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_open_dir_ceoapj6(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_open_dir_ceoapj6 F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    int64_t gm_l2; /* h */
    GM_STACK_CHECK(&F, 177u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t11mbkfrj7jag gm_l3;
    gm_b16_8 t2 = gm_l1;
    int64_t t3 = gm_fs_open_dir((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8));
    gm_t11mbkfrj7jag t4 = gm_f_io_value_j2n57b1(t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t5) {
    } else {
        gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l3) + 8));
        gm_t62ebbi2i5rkd t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t7 + 8), t6);
        F.ret = t7;
        goto gm_fret;
    }
    int64_t t8 = GM_LD(int64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l2 = t8;
    int64_t t9 = gm_l2;
    gm_tm98ap4112hee t10;
    GM_ST(int64_t, ((uint8_t *)&t10 + 0), t9);
    gm_t62ebbi2i5rkd t11;
    GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
    ((uint8_t *)&t11)[0] = 0;
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t11 + 8), t10);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_open_gbhh6fh(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_t4q2b5ibsrdik a2) {
    struct gm_fr_open_gbhh6fh F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    gm_t4q2b5ibsrdik gm_l2; /* o */
    uint32_t gm_l3; /* flags */
    int64_t gm_l4; /* h */
    GM_STACK_CHECK(&F, 245u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t11mbkfrj7jag gm_l5;
    gm_l3 = ((uint32_t)0ULL);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
    if (t2) {
        uint32_t t3 = gm_l3;
        uint32_t t4 = (uint32_t)(t3 | ((uint32_t)1ULL));
        gm_l3 = t4;
    }
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 1));
    if (t5) {
        uint32_t t6 = gm_l3;
        uint32_t t7 = (uint32_t)(t6 | ((uint32_t)2ULL));
        gm_l3 = t7;
    }
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 2));
    if (t8) {
        uint32_t t9 = gm_l3;
        uint32_t t10 = (uint32_t)(t9 | ((uint32_t)4ULL));
        gm_l3 = t10;
    }
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 3));
    if (t11) {
        uint32_t t12 = gm_l3;
        uint32_t t13 = (uint32_t)(t12 | ((uint32_t)8ULL));
        gm_l3 = t13;
    }
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 4));
    if (t14) {
        uint32_t t15 = gm_l3;
        uint32_t t16 = (uint32_t)(t15 | ((uint32_t)16ULL));
        gm_l3 = t16;
    }
    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 5));
    if (t17) {
        uint32_t t18 = gm_l3;
        uint32_t t19 = (uint32_t)(t18 | ((uint32_t)32ULL));
        gm_l3 = t19;
    }
    gm_b16_8 t20 = gm_l1;
    uint32_t t21 = gm_l3;
    int64_t t22 = gm_fs_open((void *)GM_LD(void *, ((uint8_t *)&t20)), GM_LD(uintptr_t, ((uint8_t *)&t20) + 8), t21);
    gm_t11mbkfrj7jag t23 = gm_f_io_value_j2n57b1(t22);
    gm_l5 = t23;
    uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t24) {
    } else {
        gm_toe5fmr3vvf4d t25 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l5) + 8));
        gm_t62ebbi2i5rkd t26;
        GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
        ((uint8_t *)&t26)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t26 + 8), t25);
        F.ret = t26;
        goto gm_fret;
    }
    int64_t t27 = GM_LD(int64_t, (((uint8_t *)&gm_l5) + 8));
    gm_l4 = t27;
    int64_t t28 = gm_l4;
    gm_tm98ap4112hee t29;
    GM_ST(int64_t, ((uint8_t *)&t29 + 0), t28);
    gm_t62ebbi2i5rkd t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
    ((uint8_t *)&t30)[0] = 0;
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t30 + 8), t29);
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_peer_5rs296h(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_read_b2n9j42(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2) {
    struct gm_fr_read_b2n9j42 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    gm_b16_8 gm_l2; /* buf */
    int64_t gm_l3; /* n */
    gm_t9qkh0rsooc8d gm_l4; /* from */
    GM_STACK_CHECK(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t11mbkfrj7jag gm_l5;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    gm_b16_8 t3 = gm_l2;
    int64_t t4 = gm_proc_read_out(t2, (void *)GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8));
    gm_t11mbkfrj7jag t5 = gm_f_io_value_j2n57b1(t4);
    gm_l5 = t5;
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t6) {
    } else {
        gm_toe5fmr3vvf4d t7 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l5) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out))[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 8), t7);
        goto gm_fdone;
    }
    int64_t t8 = GM_LD(int64_t, (((uint8_t *)&gm_l5) + 8));
    gm_l3 = t8;
    int64_t t9 = gm_l3;
    uint8_t t10 = ((t9 == ((int64_t)0LL)));
    if (t10) {
        gm_thdrvp9q0u7b5 t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out))[0] = 0;
        GM_ST(gm_thdrvp9q0u7b5, ((uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 8), t11);
        goto gm_fdone;
    }
    int64_t t12 = gm_l3;
    unsigned __int128 n13 = (unsigned __int128)((uint64_t)32ULL);
    if (n13 >= 64) gm_trap_shift((uint64_t)n13, "i64", gm_src2ah81i3aa8hm, 411, 28);
    int64_t t14 = (int64_t)(t12 >> (int)n13);
    uint8_t t15 = ((t14 == ((int64_t)0LL)));
    if (t15) {
        gm_t9qkh0rsooc8d t16;
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
        gm_l4 = t16;
    } else {
        gm_t9qkh0rsooc8d t17;
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)1ULL));
        gm_l4 = t17;
    }
    {
        gm_t9qkh0rsooc8d t18 = gm_l4;
        int64_t t19 = gm_l3;
        int64_t t20 = (int64_t)(t19 & ((int64_t)4294967295LL));
        if (!((int64_t)(t20) >= 0)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 412, 39);
        uint64_t t21 = (uint64_t)t20;
        gm_te0mgnjdphs16 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t22 + 0), t18);
        GM_ST(uint64_t, ((uint8_t *)&t22 + 8), t21);
        gm_thdrvp9q0u7b5 t23;
        GM_ST(uint8_t, (uint8_t *)&t23 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t23 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t23 + 20, 0);
        GM_ST(gm_te0mgnjdphs16, ((uint8_t *)&t23), t22);
        ((uint8_t *)&t23)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out))[0] = 0;
        GM_ST(gm_thdrvp9q0u7b5, ((uint8_t *)&(*(gm_tlbmih0s72in3 *)gm_out) + 8), t23);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_f09j3qc(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_fk6a98u(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_read_link_0d4u7dl(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_recv_41ep4iu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_76fgbp0(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_dir_nhpml3g(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_rename_dqa4bml(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_runes_5kk1v3e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_runes_5kk1v3e F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint8_t gm_l2; /* b */
    uint64_t gm_l3; /* n */
    uint8_t gm_l4; /* lo */
    uint8_t gm_l5; /* hi */
    uint32_t gm_l6; /* c */
    uint64_t gm_l7; /* k */
    uint8_t gm_l8; /* d */
    GM_STACK_CHECK(&F, 345u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l9;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l1;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t19 = gm_l1;
                uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                gm_l2 = t20;
                uint8_t t21 = gm_l2;
                uint8_t t22 = (t21 < ((uint8_t)128ULL));
                if (t22) {
                    uint8_t t23 = gm_l2;
                    uint32_t t24 = (uint32_t)t23;
                    gm_node *pn25 = gm_find(cx, 78927826);
                    if (!pn25) gm_trap("no handler installed for effect `Yield`", gm_src2ah81i3aa8hm, 555, 13);
                    gm_b0_1 t26;
                    t26 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))pn25->clauses[0])(pn25->env, pn25->hctx, pn25, t24);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t27 = gm_l1;
                    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                    if (o29) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 556, 13);
                    uint64_t t30 = r28;
                    gm_l1 = t30;
                    goto gm_lb3;
                }
                gm_l3 = ((uint64_t)0ULL);
                gm_l4 = ((uint8_t)128ULL);
                gm_l5 = ((uint8_t)191ULL);
                gm_l6 = ((uint32_t)0ULL);
                {
                    {
                        uint8_t t31 = gm_l2;
                        uint8_t t32 = (t31 >= ((uint8_t)194ULL));
                        if (!t32) {
                            goto gm_lb5;
                        }
                        uint8_t t33 = gm_l2;
                        uint8_t t34 = (t33 <= ((uint8_t)223ULL));
                        if (!t34) {
                            goto gm_lb5;
                        }
                        gm_l3 = ((uint64_t)1ULL);
                        uint8_t t35 = gm_l2;
                        uint8_t t36 = (uint8_t)(t35 & ((uint8_t)31ULL));
                        uint32_t t37 = (uint32_t)t36;
                        gm_l6 = t37;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            uint8_t t38 = gm_l2;
                            uint8_t t39 = (t38 >= ((uint8_t)224ULL));
                            if (!t39) {
                                goto gm_lb7;
                            }
                            uint8_t t40 = gm_l2;
                            uint8_t t41 = (t40 <= ((uint8_t)239ULL));
                            if (!t41) {
                                goto gm_lb7;
                            }
                            gm_l3 = ((uint64_t)2ULL);
                            uint8_t t42 = gm_l2;
                            uint8_t t43 = (uint8_t)(t42 & ((uint8_t)15ULL));
                            uint32_t t44 = (uint32_t)t43;
                            gm_l6 = t44;
                            uint8_t t45 = gm_l2;
                            uint8_t t46 = ((t45 == ((uint8_t)224ULL)));
                            if (t46) {
                                gm_l4 = ((uint8_t)160ULL);
                            }
                            uint8_t t47 = gm_l2;
                            uint8_t t48 = ((t47 == ((uint8_t)237ULL)));
                            if (t48) {
                                gm_l5 = ((uint8_t)159ULL);
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            {
                                uint8_t t49 = gm_l2;
                                uint8_t t50 = (t49 >= ((uint8_t)240ULL));
                                if (!t50) {
                                    goto gm_lb9;
                                }
                                uint8_t t51 = gm_l2;
                                uint8_t t52 = (t51 <= ((uint8_t)244ULL));
                                if (!t52) {
                                    goto gm_lb9;
                                }
                                gm_l3 = ((uint64_t)3ULL);
                                uint8_t t53 = gm_l2;
                                uint8_t t54 = (uint8_t)(t53 & ((uint8_t)7ULL));
                                uint32_t t55 = (uint32_t)t54;
                                gm_l6 = t55;
                                uint8_t t56 = gm_l2;
                                uint8_t t57 = ((t56 == ((uint8_t)240ULL)));
                                if (t57) {
                                    gm_l4 = ((uint8_t)144ULL);
                                }
                                uint8_t t58 = gm_l2;
                                uint8_t t59 = ((t58 == ((uint8_t)244ULL)));
                                if (t59) {
                                    gm_l5 = ((uint8_t)143ULL);
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_node *pn60 = gm_find(cx, 78927826);
                            if (!pn60) gm_trap("no handler installed for effect `Yield`", gm_src2ah81i3aa8hm, 578, 13);
                            gm_b0_1 t61;
                            t61 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))pn60->clauses[0])(pn60->env, pn60->hctx, pn60, ((uint32_t)65533ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t62 = gm_l1;
                            uint64_t r63; bool o64 = __builtin_add_overflow(t62, ((uint64_t)1ULL), &r63);
                            if (o64) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 579, 13);
                            uint64_t t65 = r63;
                            gm_l1 = t65;
                            goto gm_lb3;
                        }
gm_lb8:;
                    }
gm_lb6:;
                }
gm_lb4:;
                gm_l7 = ((uint64_t)1ULL);
                {
                    for (;;) {
                        uint64_t t66 = gm_l7;
                        uint64_t t67 = gm_l3;
                        uint8_t t68 = (t66 <= t67);
                        if (!t68) {
                            goto gm_lb10;
                        }
                        {
                            uint64_t t69 = gm_l1;
                            uint64_t t70 = gm_l7;
                            uint64_t r71; bool o72 = __builtin_add_overflow(t69, t70, &r71);
                            if (o72) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 584, 16);
                            uint64_t t73 = r71;
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t75 = (t73 >= t74);
                            if (t75) {
                                goto gm_lb10;
                            }
                            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t78 = gm_l1;
                            uint64_t t79 = gm_l7;
                            uint64_t r80; bool o81 = __builtin_add_overflow(t78, t79, &r80);
                            if (o81) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 585, 20);
                            uint64_t t82 = r80;
                            if ((uintptr_t)t82 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t82, t77, gm_src2ah81i3aa8hm, 585, 18);
                            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)t76) + (uintptr_t)t82 * 1));
                            gm_l8 = t83;
                            uint8_t t84 = gm_l8;
                            uint8_t t85 = gm_l4;
                            uint8_t t86 = (t84 < t85);
                            if (t86) {
                                gm_l9 = ((uint8_t)1);
                            } else {
                                uint8_t t87 = gm_l8;
                                uint8_t t88 = gm_l5;
                                uint8_t t89 = (t87 > t88);
                                gm_l9 = t89;
                            }
                            uint8_t t90 = gm_l9;
                            if (t90) {
                                goto gm_lb10;
                            }
                            uint32_t t91 = gm_l6;
                            unsigned __int128 n92 = (unsigned __int128)((uint64_t)6ULL);
                            if (n92 >= 32) gm_trap_shift((uint64_t)n92, "u32", gm_src2ah81i3aa8hm, 587, 18);
                            uint32_t r93 = (uint32_t)((uint32_t)t91 << (int)n92);
                            bool o94 = (uint32_t)(r93 >> (int)n92) != t91;
                            if (o94) gm_trap("integer overflow in `<<`", gm_src2ah81i3aa8hm, 587, 18);
                            uint32_t t95 = r93;
                            uint8_t t96 = gm_l8;
                            uint8_t t97 = (uint8_t)(t96 & ((uint8_t)63ULL));
                            uint32_t t98 = (uint32_t)t97;
                            uint32_t t99 = (uint32_t)(t95 | t98);
                            gm_l6 = t99;
                            gm_l4 = ((uint8_t)128ULL);
                            gm_l5 = ((uint8_t)191ULL);
                            uint64_t t100 = gm_l7;
                            uint64_t r101; bool o102 = __builtin_add_overflow(t100, ((uint64_t)1ULL), &r101);
                            if (o102) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 590, 13);
                            uint64_t t103 = r101;
                            gm_l7 = t103;
                        }
gm_lb12:;
                    }
                }
gm_lb10:;
                uint64_t t104 = gm_l7;
                uint64_t t105 = gm_l3;
                uint8_t t106 = (t104 > t105);
                if (t106) {
                    uint32_t t107 = gm_l6;
                    gm_node *pn108 = gm_find(cx, 78927826);
                    if (!pn108) gm_trap("no handler installed for effect `Yield`", gm_src2ah81i3aa8hm, 593, 13);
                    gm_b0_1 t109;
                    t109 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))pn108->clauses[0])(pn108->env, pn108->hctx, pn108, t107);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    gm_node *pn110 = gm_find(cx, 78927826);
                    if (!pn110) gm_trap("no handler installed for effect `Yield`", gm_src2ah81i3aa8hm, 595, 13);
                    gm_b0_1 t111;
                    t111 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint32_t))pn110->clauses[0])(pn110->env, pn110->hctx, pn110, ((uint32_t)65533ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t112 = gm_l1;
                uint64_t t113 = gm_l7;
                uint64_t r114; bool o115 = __builtin_add_overflow(t112, t113, &r114);
                if (o115) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 597, 9);
                uint64_t t116 = r114;
                gm_l1 = t116;
            }
gm_lb3:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_runes_5kk1v3e_s5d70om(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_runes_5kk1v3e F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint8_t gm_l2; /* b */
    uint64_t gm_l3; /* n */
    uint8_t gm_l4; /* lo */
    uint8_t gm_l5; /* hi */
    uint32_t gm_l6; /* c */
    uint64_t gm_l7; /* k */
    uint8_t gm_l8; /* d */
    GM_STACK_CHECK(&F, 345u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l9;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l1;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t19 = gm_l1;
                uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                gm_l2 = t20;
                uint8_t t21 = gm_l2;
                uint8_t t22 = (t21 < ((uint8_t)128ULL));
                if (t22) {
                    uint8_t t23 = gm_l2;
                    uint32_t t24 = (uint32_t)t23;
                    gm_b0_1 t25 = gm_f_for_body_vnrhqrs(cx->env, cx->hctx, cx, t24);
                    uint64_t t26 = gm_l1;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                    if (o28) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 556, 13);
                    uint64_t t29 = r27;
                    gm_l1 = t29;
                    goto gm_lb3;
                }
                gm_l3 = ((uint64_t)0ULL);
                gm_l4 = ((uint8_t)128ULL);
                gm_l5 = ((uint8_t)191ULL);
                gm_l6 = ((uint32_t)0ULL);
                {
                    {
                        uint8_t t30 = gm_l2;
                        uint8_t t31 = (t30 >= ((uint8_t)194ULL));
                        if (!t31) {
                            goto gm_lb5;
                        }
                        uint8_t t32 = gm_l2;
                        uint8_t t33 = (t32 <= ((uint8_t)223ULL));
                        if (!t33) {
                            goto gm_lb5;
                        }
                        gm_l3 = ((uint64_t)1ULL);
                        uint8_t t34 = gm_l2;
                        uint8_t t35 = (uint8_t)(t34 & ((uint8_t)31ULL));
                        uint32_t t36 = (uint32_t)t35;
                        gm_l6 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            uint8_t t37 = gm_l2;
                            uint8_t t38 = (t37 >= ((uint8_t)224ULL));
                            if (!t38) {
                                goto gm_lb7;
                            }
                            uint8_t t39 = gm_l2;
                            uint8_t t40 = (t39 <= ((uint8_t)239ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            gm_l3 = ((uint64_t)2ULL);
                            uint8_t t41 = gm_l2;
                            uint8_t t42 = (uint8_t)(t41 & ((uint8_t)15ULL));
                            uint32_t t43 = (uint32_t)t42;
                            gm_l6 = t43;
                            uint8_t t44 = gm_l2;
                            uint8_t t45 = ((t44 == ((uint8_t)224ULL)));
                            if (t45) {
                                gm_l4 = ((uint8_t)160ULL);
                            }
                            uint8_t t46 = gm_l2;
                            uint8_t t47 = ((t46 == ((uint8_t)237ULL)));
                            if (t47) {
                                gm_l5 = ((uint8_t)159ULL);
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            {
                                uint8_t t48 = gm_l2;
                                uint8_t t49 = (t48 >= ((uint8_t)240ULL));
                                if (!t49) {
                                    goto gm_lb9;
                                }
                                uint8_t t50 = gm_l2;
                                uint8_t t51 = (t50 <= ((uint8_t)244ULL));
                                if (!t51) {
                                    goto gm_lb9;
                                }
                                gm_l3 = ((uint64_t)3ULL);
                                uint8_t t52 = gm_l2;
                                uint8_t t53 = (uint8_t)(t52 & ((uint8_t)7ULL));
                                uint32_t t54 = (uint32_t)t53;
                                gm_l6 = t54;
                                uint8_t t55 = gm_l2;
                                uint8_t t56 = ((t55 == ((uint8_t)240ULL)));
                                if (t56) {
                                    gm_l4 = ((uint8_t)144ULL);
                                }
                                uint8_t t57 = gm_l2;
                                uint8_t t58 = ((t57 == ((uint8_t)244ULL)));
                                if (t58) {
                                    gm_l5 = ((uint8_t)143ULL);
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_b0_1 t59 = gm_f_for_body_vnrhqrs(cx->env, cx->hctx, cx, ((uint32_t)65533ULL));
                            uint64_t t60 = gm_l1;
                            uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                            if (o62) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 579, 13);
                            uint64_t t63 = r61;
                            gm_l1 = t63;
                            goto gm_lb3;
                        }
gm_lb8:;
                    }
gm_lb6:;
                }
gm_lb4:;
                gm_l7 = ((uint64_t)1ULL);
                {
                    for (;;) {
                        uint64_t t64 = gm_l7;
                        uint64_t t65 = gm_l3;
                        uint8_t t66 = (t64 <= t65);
                        if (!t66) {
                            goto gm_lb10;
                        }
                        {
                            uint64_t t67 = gm_l1;
                            uint64_t t68 = gm_l7;
                            uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                            if (o70) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 584, 16);
                            uint64_t t71 = r69;
                            uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t73 = (t71 >= t72);
                            if (t73) {
                                goto gm_lb10;
                            }
                            void * t74 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t76 = gm_l1;
                            uint64_t t77 = gm_l7;
                            uint64_t r78; bool o79 = __builtin_add_overflow(t76, t77, &r78);
                            if (o79) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 585, 20);
                            uint64_t t80 = r78;
                            if ((uintptr_t)t80 >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)t80, t75, gm_src2ah81i3aa8hm, 585, 18);
                            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t74) + (uintptr_t)t80 * 1));
                            gm_l8 = t81;
                            uint8_t t82 = gm_l8;
                            uint8_t t83 = gm_l4;
                            uint8_t t84 = (t82 < t83);
                            if (t84) {
                                gm_l9 = ((uint8_t)1);
                            } else {
                                uint8_t t85 = gm_l8;
                                uint8_t t86 = gm_l5;
                                uint8_t t87 = (t85 > t86);
                                gm_l9 = t87;
                            }
                            uint8_t t88 = gm_l9;
                            if (t88) {
                                goto gm_lb10;
                            }
                            uint32_t t89 = gm_l6;
                            unsigned __int128 n90 = (unsigned __int128)((uint64_t)6ULL);
                            if (n90 >= 32) gm_trap_shift((uint64_t)n90, "u32", gm_src2ah81i3aa8hm, 587, 18);
                            uint32_t r91 = (uint32_t)((uint32_t)t89 << (int)n90);
                            bool o92 = (uint32_t)(r91 >> (int)n90) != t89;
                            if (o92) gm_trap("integer overflow in `<<`", gm_src2ah81i3aa8hm, 587, 18);
                            uint32_t t93 = r91;
                            uint8_t t94 = gm_l8;
                            uint8_t t95 = (uint8_t)(t94 & ((uint8_t)63ULL));
                            uint32_t t96 = (uint32_t)t95;
                            uint32_t t97 = (uint32_t)(t93 | t96);
                            gm_l6 = t97;
                            gm_l4 = ((uint8_t)128ULL);
                            gm_l5 = ((uint8_t)191ULL);
                            uint64_t t98 = gm_l7;
                            uint64_t r99; bool o100 = __builtin_add_overflow(t98, ((uint64_t)1ULL), &r99);
                            if (o100) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 590, 13);
                            uint64_t t101 = r99;
                            gm_l7 = t101;
                        }
gm_lb12:;
                    }
                }
gm_lb10:;
                uint64_t t102 = gm_l7;
                uint64_t t103 = gm_l3;
                uint8_t t104 = (t102 > t103);
                if (t104) {
                    uint32_t t105 = gm_l6;
                    gm_b0_1 t106 = gm_f_for_body_vnrhqrs(cx->env, cx->hctx, cx, t105);
                } else {
                    gm_b0_1 t107 = gm_f_for_body_vnrhqrs(cx->env, cx->hctx, cx, ((uint32_t)65533ULL));
                }
                uint64_t t108 = gm_l1;
                uint64_t t109 = gm_l7;
                uint64_t r110; bool o111 = __builtin_add_overflow(t108, t109, &r110);
                if (o111) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 597, 9);
                uint64_t t112 = r110;
                gm_l1 = t112;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_seek_11cdbc9(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, int64_t a2, gm_t9qkh0rsooc8d a3) {
    struct gm_fr_seek_11cdbc9 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* f */
    int64_t gm_l2; /* offset */
    gm_t9qkh0rsooc8d gm_l3; /* from */
    int64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t11mbkfrj7jag gm_l5;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_l2;
    gm_t9qkh0rsooc8d t4 = gm_l3;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&t4));
    uint32_t t6 = (uint32_t)t5;
    int64_t t7 = gm_fs_seek(t2, t3, t6);
    gm_t11mbkfrj7jag t8 = gm_f_io_value_j2n57b1(t7);
    gm_l5 = t8;
    uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t9) {
    } else {
        gm_toe5fmr3vvf4d t10 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l5) + 8));
        gm_thf5kr0is9u9i t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        ((uint8_t *)&t11)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t11 + 8), t10);
        F.ret = t11;
        goto gm_fret;
    }
    int64_t t12 = GM_LD(int64_t, (((uint8_t *)&gm_l5) + 8));
    gm_l4 = t12;
    int64_t t13 = gm_l4;
    if (!((int64_t)(t13) >= 0)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 323, 16);
    uint64_t t14 = (uint64_t)t13;
    gm_thf5kr0is9u9i t15;
    GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
    ((uint8_t *)&t15)[0] = 0;
    GM_ST(uint64_t, ((uint8_t *)&t15 + 8), t14);
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_send_699ggsa(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_mode_kk3v98r(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, uint32_t a2);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_modified_7gijlha(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, int64_t a2);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_set_timeouts_8l0b8ji(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t6ie8iajlnpt1 a2, gm_t6ie8iajlnpt1 a3);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_shutdown_e50f32k(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_t9qkh0rsooc8d a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_sleep_rf5gk7e(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_t62ebbi2i5rkd gm_f_spawn_7o8nvfp(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_spawn_7o8nvfp F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* argv */
    gm_b16_8 gm_l3; /* dir */
    gm_b16_8 gm_l4; /* program */
    int64_t gm_l5; /* h */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_t11mbkfrj7jag gm_l6;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_toe5fmr3vvf4d t4;
        GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)7ULL));
        gm_t62ebbi2i5rkd t5;
        GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
        ((uint8_t *)&t5)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t5 + 8), t4);
        F.ret = t5;
        goto gm_fret;
    }
    uint8_t t6 = (uint8_t)(((((uint8_t *)&F.l2) + 8))[16] != 0);
    if (t6) {
        gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_l3 = t7;
    } else {
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(0));
        gm_l3 = t8;
    }
    uint8_t t9 = (uint8_t)(((((uint8_t *)&F.l2) + 56))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 56));
        gm_l4 = t10;
    } else {
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(0));
        gm_l4 = t11;
    }
    gm_b16_8 t12 = gm_l1;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
    gm_b16_8 t14 = gm_l3;
    gm_b16_8 t15 = gm_l4;
    uint32_t t16 = gm_f_stdio_flags_p5ii4hd(&(*(gm_t32dckm4jfarl *)((uint8_t *)&F.l2)));
    int64_t t17 = gm_proc_launch((void *)GM_LD(void *, ((uint8_t *)&t12)), GM_LD(uintptr_t, ((uint8_t *)&t12) + 8), (void *)GM_LD(void *, ((uint8_t *)&t13)), GM_LD(uintptr_t, ((uint8_t *)&t13) + 8), (void *)GM_LD(void *, ((uint8_t *)&t14)), GM_LD(uintptr_t, ((uint8_t *)&t14) + 8), (void *)GM_LD(void *, ((uint8_t *)&t15)), GM_LD(uintptr_t, ((uint8_t *)&t15) + 8), t16);
    gm_t11mbkfrj7jag t18 = gm_f_io_value_j2n57b1(t17);
    gm_l6 = t18;
    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t19) {
    } else {
        gm_toe5fmr3vvf4d t20 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l6) + 8));
        gm_t62ebbi2i5rkd t21;
        GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
        ((uint8_t *)&t21)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t21 + 8), t20);
        F.ret = t21;
        goto gm_fret;
    }
    int64_t t22 = GM_LD(int64_t, (((uint8_t *)&gm_l6) + 8));
    gm_l5 = t22;
    int64_t t23 = gm_l5;
    gm_tm98ap4112hee t24;
    GM_ST(int64_t, ((uint8_t *)&t24 + 0), t23);
    gm_t62ebbi2i5rkd t25;
    GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t25 + 4, 0);
    ((uint8_t *)&t25)[0] = 0;
    GM_ST(gm_tm98ap4112hee, ((uint8_t *)&t25 + 8), t24);
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_stat_6bqg3dt(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1) {
    struct gm_fr_stat_6bqg3dt F;
    gm_b0_1 gm_l0; /* self */
    gm_b16_8 gm_l1; /* path */
    gm_t767tucha9lsh gm_l2; /* out */
    GM_STACK_CHECK(&F, 230u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t11mbkfrj7jag gm_l3;
    gm_b16_8 t2 = gm_l1;
    void * t3 = (void *)((uint8_t *)&gm_l2);
    uint64_t t4 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(t4));
    int64_t t6 = gm_fs_stat((void *)GM_LD(void *, ((uint8_t *)&t2)), GM_LD(uintptr_t, ((uint8_t *)&t2) + 8), (void *)GM_LD(void *, ((uint8_t *)&t5)), GM_LD(uintptr_t, ((uint8_t *)&t5) + 8));
    gm_t11mbkfrj7jag t7 = gm_f_io_value_j2n57b1(t6);
    gm_l3 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t8) {
    } else {
        gm_toe5fmr3vvf4d t9 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l3) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out))[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 8), t9);
        goto gm_fdone;
    }
    int64_t t10 = GM_LD(int64_t, (((uint8_t *)&gm_l3) + 8));
    {
        int64_t t11 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)0ULL) * 8));
        if (!((int64_t)(t11) >= 0)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 328, 31);
        uint64_t t12 = (uint64_t)t11;
        int64_t t13 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)1ULL) * 8));
        gm_t9qkh0rsooc8d t14 = gm_f_kind_from_3c6rbh2(t13);
        int64_t t15 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)2ULL) * 8));
        int64_t t16 = GM_LD(int64_t, (((uint8_t *)&gm_l2) + (uintptr_t)((uint64_t)3ULL) * 8));
        if (!((int64_t)(t16) >= 0 && (int64_t)(t16) <= 4294967295LL)) gm_trap("integer conversion out of range", gm_src2ah81i3aa8hm, 328, 96);
        uint32_t t17 = (uint32_t)t16;
        gm_t5j14m8ru132p t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 28, 0);
        GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t12);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 8), t14);
        GM_ST(int64_t, ((uint8_t *)&t18 + 16), t15);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 24), t17);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out))[0] = 0;
        GM_ST(gm_t5j14m8ru132p, ((uint8_t *)&(*(gm_tih6h4avv5nrb *)gm_out) + 8), t18);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_stdio_flags_p5ii4hd(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stdio_flags_p5ii4hd F;
    uint32_t gm_l1; /* flags */
    GM_STACK_CHECK_SHALLOW(&F, 79u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)a0));
    uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)&t5));
    uint32_t t7 = (uint32_t)t6;
    gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 1));
    uint8_t t9 = GM_LD(uint8_t, ((uint8_t *)&t8));
    uint32_t t10 = (uint32_t)t9;
    unsigned __int128 n11 = (unsigned __int128)((uint64_t)2ULL);
    if (n11 >= 32) gm_trap_shift((uint64_t)n11, "u32", gm_src2ah81i3aa8hm, 391, 41);
    uint32_t r12 = (uint32_t)((uint32_t)t10 << (int)n11);
    bool o13 = (uint32_t)(r12 >> (int)n11) != t10;
    if (o13) gm_trap("integer overflow in `<<`", gm_src2ah81i3aa8hm, 391, 41);
    uint32_t t14 = r12;
    uint32_t t15 = (uint32_t)(t7 | t14);
    gm_t9qkh0rsooc8d t16 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 2));
    uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&t16));
    uint32_t t18 = (uint32_t)t17;
    unsigned __int128 n19 = (unsigned __int128)((uint64_t)4ULL);
    if (n19 >= 32) gm_trap_shift((uint64_t)n19, "u32", gm_src2ah81i3aa8hm, 391, 75);
    uint32_t r20 = (uint32_t)((uint32_t)t18 << (int)n19);
    bool o21 = (uint32_t)(r20 >> (int)n19) != t18;
    if (o21) gm_trap("integer overflow in `<<`", gm_src2ah81i3aa8hm, 391, 75);
    uint32_t t22 = r20;
    uint32_t t23 = (uint32_t)(t15 | t22);
    gm_l1 = t23;
    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)a0) + 48));
    if (t24) {
        uint32_t t25 = gm_l1;
        uint32_t t26 = (uint32_t)(t25 | ((uint32_t)64ULL));
        gm_l1 = t26;
    }
    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)a0) + 49));
    if (t27) {
        uint32_t t28 = gm_l1;
        uint32_t t29 = (uint32_t)(t28 | ((uint32_t)128ULL));
        gm_l1 = t29;
    }
    {
        {
            uint8_t t30 = (uint8_t)(((((uint8_t *)a0) + 56))[16] != 0);
            if (t30) {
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
        gm_trap("no match arm matched the scrutinee", gm_src2ah81i3aa8hm, 394, 8);
    }
gm_lb1:;
    uint8_t t31 = gm_l2;
    if (t31) {
        uint32_t t32 = gm_l1;
        uint32_t t33 = (uint32_t)(t32 | ((uint32_t)256ULL));
        gm_l1 = t33;
    }
    uint32_t t34 = gm_l1;
    F.ret = t34;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint32_t gm_f_stdio_flags_p5ii4hd_c(gm_t32dckm4jfarl a0) { return gm_f_stdio_flags_p5ii4hd(&a0); }
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_symlink_fhj1h12(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_sync_m3pjvgu(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_system_io_mcjcl9m(void);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_system_output_eg72lom(void);
extern __attribute__((aligned(4))) gm_t736djc66po0l gm_f_system_terminal_4teh9i3(int32_t a0);
inline __attribute__((aligned(4))) void gm_f_tag_78nb3u9(void * a0, gm_cs6mnftt383dnt a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tag_78nb3u9 F;
    void * gm_l0; /* raw */
    gm_t3mf58gv9kf3n gm_l1; /* a */
    void * gm_l3; /* t */
    void * gm_l4; /* b */
    GM_STACK_CHECK(&F, 298u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t3mf58gv9kf3n, a1);
    void * gm_l5;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
    void * t6 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
    void * t7 = t6;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)a2));
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)a2) + 16));
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)a2) + 20));
    void * t11 = GM_LD(void *, (((uint8_t *)&gm_l1) + 8));
    void * t12 = t11;
    void * t13 = (void *)((uint8_t *)gm_cf807b860br);
    void * t14 = t13;
    uint8_t t15 = ((t12 == t14));
    if (t15) {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
        if ((uintptr_t)t16 % 8 != 0) gm_trap_misaligned((uintptr_t)t16, 8, gm_src2ah81i3aa8hm, 707, 14);
        void * t17 = t16;
        gm_l3 = t17;
        {
            {
                void * t18 = gm_l3;
                void * t19 = (void *)(((uint8_t *)t18) + 24);
                void * t20 = gm_l0;
                uint64_t t21 = (uintptr_t)t20;
                void * t22 = gm_f_get_ptr_o6r20s1(t19, t21);
                gm_l5 = t22;
                uint8_t t23 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t23) {
                    goto gm_lb2;
                }
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t24;
                {
                    void * t25 = gm_l4;
                    gm_tb40qn7hk0tl9 t26 = GM_LD(gm_tb40qn7hk0tl9, ((uint8_t *)a2));
                    gm_th6bh7gc364t4 t27;
                    GM_ST(uint8_t, (uint8_t *)&t27 + 41, 0);
                    GM_ST(uint16_t, (uint8_t *)&t27 + 42, 0);
                    GM_ST(uint32_t, (uint8_t *)&t27 + 44, 0);
                    GM_ST(gm_tb40qn7hk0tl9, ((uint8_t *)&t27), t26);
                    ((uint8_t *)&t27)[40] = 1;
                    GM_ST(gm_th6bh7gc364t4, (((uint8_t *)t25) + 8), t27);
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) void gm_f_tag_78nb3u9_c(void * a0, gm_cs6mnftt383dnt a1, gm_tb40qn7hk0tl9 a2) { gm_f_tag_78nb3u9(a0, a1, &a2); }
extern __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_7m6t6lt(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
extern __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_mitngoh(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
extern __attribute__((aligned(4))) gm_t736djc66po0l gm_f_terminal_r947s1t(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
extern __attribute__((aligned(4))) uint64_t gm_f_timeout_ns_khm4a6r(gm_t6ie8iajlnpt1 a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_too_large_vf5v1e4(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_too_large_vf5v1e4_s6gdnl4(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void * gm_f_track_alloc_ef9b553(void * a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_track_alloc_ef9b553 F;
    void * gm_l0; /* data */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    void * gm_l3; /* t */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l5;
    void * t3 = gm_l0;
    if ((uintptr_t)t3 % 8 != 0) gm_trap_misaligned((uintptr_t)t3, 8, gm_src2ah81i3aa8hm, 873, 10);
    void * t4 = t3;
    gm_l3 = t4;
    void * t5 = gm_l3;
    void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 8) + 8));
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = gm_l3;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
    uint64_t t10 = gm_l1;
    uint64_t t11 = gm_l2;
    void * t12 = t7;
    void * t13;
    t13 = ((void * (*)(void *, uint64_t, uint64_t))GM_PTR_UNTAG(t12))(t9, t10, t11);
    gm_l5 = t13;
    uint8_t t14 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
    if (t14) {
        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l5));
        gm_l4 = t15;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t16 = gm_l3;
    void * t17 = gm_l3;
    uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)t17));
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_add_overflow(t18, t19, &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_src2ah81i3aa8hm, 875, 5);
    uint64_t t22 = r20;
    GM_ST(uint64_t, ((uint8_t *)t16), t22);
    {
        void * t23 = gm_l3;
        gm_t3mf58gv9kf3n t24 = GM_LD(gm_t3mf58gv9kf3n, (((uint8_t *)t23) + 8));
        gm_t2cmv53p8kr8d t25 = GM_CONV(gm_t2cmv53p8kr8d, gm_f_trapping_6oah7tu(GM_CONV(gm_cs6mnftt383dnt, t24)));
        gm_t2cmv53p8kr8d t26 = t25;
        gm_node wn27 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3vv13rje3f, .env = (void *)&t26, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        void * t30 = gm_l3;
        void * t31 = (void *)(((uint8_t *)t30) + 24);
        void * t32 = gm_l4;
        uint64_t t33 = (uintptr_t)t32;
        uint64_t t34 = gm_l1;
        gm_th6bh7gc364t4 t35;
        memset(&t35, 0, sizeof t35);
        gm_ts5u7codfocvn t36;
        GM_ST(uint64_t, ((uint8_t *)&t36 + 0), t34);
        GM_ST(gm_th6bh7gc364t4, ((uint8_t *)&t36 + 8), t35);
        gm_b0_1 t37 = gm_f_put_6kg1l5a((void *)NULL, (&wn27), NULL, t31, t33, &t36);
        if (gm_unw.kind) {
            goto gm_ll29;
        }
    }
    goto gm_ls38;
gm_ll29:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) { gm_unw.kind = GM_NONE; goto we28; }
    goto gm_lad;
gm_ls38:;
gm_lb1:;
we28:;
    void * t39 = gm_l4;
    F.ret = t39;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_track_free_n3n5osq(void * a0, void * a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_track_free_n3n5osq F;
    void * gm_l0; /* data */
    void * gm_l1; /* p */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* t */
    GM_STACK_CHECK(&F, 264u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    if ((uintptr_t)t2 % 8 != 0) gm_trap_misaligned((uintptr_t)t2, 8, gm_src2ah81i3aa8hm, 883, 10);
    void * t3 = t2;
    gm_l4 = t3;
    void * t4 = gm_l4;
    void * t5 = gm_l4;
    uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)t5));
    uint64_t t7 = gm_l2;
    uint64_t r8; bool o9 = __builtin_sub_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `-`", gm_src2ah81i3aa8hm, 884, 5);
    uint64_t t10 = r8;
    GM_ST(uint64_t, ((uint8_t *)t4), t10);
    void * t11 = gm_l4;
    void * t12 = (void *)(((uint8_t *)t11) + 24);
    void * t13 = gm_l1;
    uint64_t t14 = (uintptr_t)t13;
    gm_tl9turq9ndgsc t15;
    gm_f_remove_f5r5ejv((void *)&t15, t12, t14);
    void * t16 = gm_l4;
    void * t17 = GM_LD(void *, ((((uint8_t *)t16) + 8) + 8));
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 16));
    void * t19 = gm_l4;
    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 8));
    void * t21 = gm_l1;
    uint64_t t22 = gm_l2;
    uint64_t t23 = gm_l3;
    void * t24 = t18;
    gm_b0_1 t25;
    ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t24))(t20, t21, t22, t23);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) uint8_t gm_f_track_resize_3vjj8df(void * a0, void * a1, uint64_t a2, uint64_t a3, uint64_t a4);
extern __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0);
extern __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_truncate_u77h8g8(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_tr6norheal11n gm_f_try_wait_t5gcjs5(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_try_wait_t5gcjs5 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    int64_t gm_l2; /* n */
    gm_tsoiri44d0i6q gm_l3; /* status */
    GM_STACK_CHECK(&F, 291u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t11mbkfrj7jag gm_l4;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_proc_try_wait(t2);
    gm_t11mbkfrj7jag t4 = gm_f_io_value_j2n57b1(t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t5) {
    } else {
        gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l4) + 8));
        gm_tr6norheal11n t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 12, 0);
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t7 + 4), t6);
        F.ret = t7;
        goto gm_fret;
    }
    int64_t t8 = GM_LD(int64_t, (((uint8_t *)&gm_l4) + 8));
    gm_l2 = t8;
    int64_t t9 = gm_l2;
    unsigned __int128 n10 = (unsigned __int128)((uint64_t)33ULL);
    if (n10 >= 64) gm_trap_shift((uint64_t)n10, "i64", gm_src2ah81i3aa8hm, 421, 13);
    int64_t t11 = (int64_t)(t9 >> (int)n10);
    uint8_t t12 = (!(t11 == ((int64_t)0LL)));
    if (t12) {
        gm_tqnlpelep1582 t13;
        memset(&t13, 0, sizeof t13);
        gm_tr6norheal11n t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        ((uint8_t *)&t14)[0] = 0;
        GM_ST(gm_tqnlpelep1582, ((uint8_t *)&t14 + 4), t13);
        F.ret = t14;
        goto gm_fret;
    }
    int64_t t15 = gm_l2;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "i64", gm_src2ah81i3aa8hm, 422, 34);
    int64_t t17 = (int64_t)(t15 >> (int)n16);
    uint8_t t18 = ((t17 == ((int64_t)0LL)));
    if (t18) {
        int64_t t19 = gm_l2;
        int64_t t20 = (int64_t)(t19 & ((int64_t)4294967295LL));
        uint32_t t21 = (uint32_t)t20;
        gm_tsoiri44d0i6q t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t22 + 4), t21);
        gm_l3 = t22;
    } else {
        int64_t t23 = gm_l2;
        int64_t t24 = (int64_t)(t23 & ((int64_t)4294967295LL));
        int32_t t25 = (int32_t)t24;
        gm_tsoiri44d0i6q t26;
        GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)1ULL));
        GM_ST(int32_t, ((uint8_t *)&t26 + 4), t25);
        gm_l3 = t26;
    }
    gm_tsoiri44d0i6q t27 = gm_l3;
    gm_tqnlpelep1582 t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t28 + 10, 0);
    GM_ST(gm_tsoiri44d0i6q, ((uint8_t *)&t28), t27);
    ((uint8_t *)&t28)[8] = 1;
    gm_tr6norheal11n t29;
    GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
    ((uint8_t *)&t29)[0] = 0;
    GM_ST(gm_tqnlpelep1582, ((uint8_t *)&t29 + 4), t28);
    F.ret = t29;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tlmjd3nndlf3r gm_f_wait_1di9pr0(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1) {
    struct gm_fr_wait_1di9pr0 F;
    gm_b0_1 gm_l0; /* self */
    gm_tm98ap4112hee gm_l1; /* c */
    int64_t gm_l2; /* n */
    gm_tsoiri44d0i6q gm_l3; /* status */
    GM_STACK_CHECK(&F, 218u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t11mbkfrj7jag gm_l4;
    int64_t t2 = GM_LD(int64_t, ((uint8_t *)&gm_l1));
    int64_t t3 = gm_proc_wait(t2);
    gm_t11mbkfrj7jag t4 = gm_f_io_value_j2n57b1(t3);
    gm_l4 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t5) {
    } else {
        gm_toe5fmr3vvf4d t6 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&gm_l4) + 8));
        gm_tlmjd3nndlf3r t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        ((uint8_t *)&t7)[0] = 1;
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t7 + 4), t6);
        F.ret = t7;
        goto gm_fret;
    }
    int64_t t8 = GM_LD(int64_t, (((uint8_t *)&gm_l4) + 8));
    gm_l2 = t8;
    int64_t t9 = gm_l2;
    unsigned __int128 n10 = (unsigned __int128)((uint64_t)32ULL);
    if (n10 >= 64) gm_trap_shift((uint64_t)n10, "i64", gm_src2ah81i3aa8hm, 416, 34);
    int64_t t11 = (int64_t)(t9 >> (int)n10);
    uint8_t t12 = ((t11 == ((int64_t)0LL)));
    if (t12) {
        int64_t t13 = gm_l2;
        int64_t t14 = (int64_t)(t13 & ((int64_t)4294967295LL));
        uint32_t t15 = (uint32_t)t14;
        gm_tsoiri44d0i6q t16;
        GM_ST(uint8_t, (uint8_t *)&t16 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t16 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t16 + 4), t15);
        gm_l3 = t16;
    } else {
        int64_t t17 = gm_l2;
        int64_t t18 = (int64_t)(t17 & ((int64_t)4294967295LL));
        int32_t t19 = (int32_t)t18;
        gm_tsoiri44d0i6q t20;
        GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
        GM_ST(int32_t, ((uint8_t *)&t20 + 4), t19);
        gm_l3 = t20;
    }
    gm_tsoiri44d0i6q t21 = gm_l3;
    gm_tlmjd3nndlf3r t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
    ((uint8_t *)&t22)[0] = 0;
    GM_ST(gm_tsoiri44d0i6q, ((uint8_t *)&t22 + 4), t21);
    F.ret = t22;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) int64_t gm_f_wall_dv4sh0r(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0);
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_2rmcpm1(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_write_c68fv28(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_write_gon8k32(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_thf5kr0is9u9i gm_f_write_i4br0hj(void *env, gm_node *cx, gm_node *inst, gm_b0_1 a0, gm_tm98ap4112hee a1, gm_b16_8 a2);
