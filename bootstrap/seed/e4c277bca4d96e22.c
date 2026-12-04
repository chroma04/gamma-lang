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
typedef struct { uint64_t f0; void * f1; } gm_t22qobfhrnoif;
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
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint16_t f0; uint16_t f1; } gm_tuqvtbj0p3v9c;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t22qobfhrnoif) == 16 && _Alignof(gm_t22qobfhrnoif) == 8 && offsetof(gm_t22qobfhrnoif, f0) == 0 && offsetof(gm_t22qobfhrnoif, f1) == 8, "layout of `(i: usize, x: ^Pat)`");
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { uint8_t f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t p5[3]; uint32_t f5; gm_t9805qtonbsag f6; gm_t9qkh0rsooc8d f7; uint8_t pe[3]; } gm_t7g88i52rrtm5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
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
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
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
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; void * v1; } f1; } gm_tq7s98ihonkju;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_tuqvtbj0p3v9c) == 4 && _Alignof(gm_tuqvtbj0p3v9c) == 2 && offsetof(gm_tuqvtbj0p3v9c, f0) == 0 && offsetof(gm_tuqvtbj0p3v9c, f1) == 2, "layout of `(u16, u16)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint64_t f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; uint64_t f6; uint8_t f7; uint8_t f8; uint8_t pe[6]; } gm_t4j35k4k4pvmb;
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tiilmfd16v3fc v1; } f1; } gm_t716e5hdn64ba;
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t7g88i52rrtm5) == 24 && _Alignof(gm_t7g88i52rrtm5) == 4 && offsetof(gm_t7g88i52rrtm5, f0) == 0 && offsetof(gm_t7g88i52rrtm5, f1) == 1 && offsetof(gm_t7g88i52rrtm5, f2) == 2 && offsetof(gm_t7g88i52rrtm5, f3) == 3 && offsetof(gm_t7g88i52rrtm5, f4) == 4 && offsetof(gm_t7g88i52rrtm5, f5) == 8 && offsetof(gm_t7g88i52rrtm5, f6) == 12 && offsetof(gm_t7g88i52rrtm5, f7) == 20, "layout of `FmtSpec`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tabb710d9mq2e) == 24 && _Alignof(gm_tabb710d9mq2e) == 8 && offsetof(gm_tabb710d9mq2e, f0) == 0 && offsetof(gm_tabb710d9mq2e, f1) == 8, "layout of `AllocError![]u8`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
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
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_t0mglksrkfa5e f0; uint8_t f1; uint8_t pe[7]; } gm_tnpj2jtv1r8pa;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
typedef struct { gm_th2lqbo77pvsc f0; void * f1; } gm_tpouv9r7lrri2;
_Static_assert(sizeof(gm_tq7s98ihonkju) == 16 && _Alignof(gm_tq7s98ihonkju) == 8 && offsetof(gm_tq7s98ihonkju, f0) == 0 && offsetof(gm_tq7s98ihonkju, f1) == 8, "layout of `AllocError!^HandlerDecl`");
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tbgd14esf0jvi v1; } f1; } gm_ts5t31j0bugq1;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4j35k4k4pvmb) == 152 && _Alignof(gm_t4j35k4k4pvmb) == 8 && offsetof(gm_t4j35k4k4pvmb, f0) == 0 && offsetof(gm_t4j35k4k4pvmb, f1) == 16 && offsetof(gm_t4j35k4k4pvmb, f2) == 32 && offsetof(gm_t4j35k4k4pvmb, f3) == 48 && offsetof(gm_t4j35k4k4pvmb, f4) == 56 && offsetof(gm_t4j35k4k4pvmb, f5) == 96 && offsetof(gm_t4j35k4k4pvmb, f6) == 136 && offsetof(gm_t4j35k4k4pvmb, f7) == 144 && offsetof(gm_t4j35k4k4pvmb, f8) == 145, "layout of `ArgBinder`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t716e5hdn64ba) == 32 && _Alignof(gm_t716e5hdn64ba) == 8 && offsetof(gm_t716e5hdn64ba, f0) == 0 && offsetof(gm_t716e5hdn64ba, f1) == 8, "layout of `EffectNamed`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
typedef struct { gm_ts5t31j0bugq1 f0; uint8_t f1; uint8_t pe[7]; } gm_tck5nas0nf5v8;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(i: usize, x: ParamInfo)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t419mo45g7j0a v0; void * v1; } f1; } gm_th1g69d7vpipg;
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; } gm_tioi3jh9v22g5;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { gm_t716e5hdn64ba f0; uint8_t f1; uint8_t pe[7]; } gm_tlbrdhah49ci5;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tnpj2jtv1r8pa) == 48 && _Alignof(gm_tnpj2jtv1r8pa) == 8 && offsetof(gm_tnpj2jtv1r8pa, f0) == 0 && offsetof(gm_tnpj2jtv1r8pa, f1) == 40, "layout of `?FieldDef`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_tpouv9r7lrri2) == 32 && _Alignof(gm_tpouv9r7lrri2) == 8 && offsetof(gm_tpouv9r7lrri2, f0) == 0 && offsetof(gm_tpouv9r7lrri2, f1) == 24, "layout of `SpreadPart`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; uint64_t f2; gm_b16_8 f3; gm_t88rcucg1b7uk f4; uint8_t p5[4]; gm_tnpifv20irnph f5; gm_b16_8 f6; gm_tqu3m2l3n8mnc f7; uint8_t f8; uint8_t pe[7]; } gm_tqqhoivahirr0;
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts5t31j0bugq1) == 40 && _Alignof(gm_ts5t31j0bugq1) == 8 && offsetof(gm_ts5t31j0bugq1, f0) == 0 && offsetof(gm_ts5t31j0bugq1, f1) == 8, "layout of `Packed`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
typedef struct { gm_th1g69d7vpipg f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; void * f4; } gm_t150deeftog49;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tck5nas0nf5v8) == 48 && _Alignof(gm_tck5nas0nf5v8) == 8 && offsetof(gm_tck5nas0nf5v8, f0) == 0 && offsetof(gm_tck5nas0nf5v8, f1) == 40, "layout of `?Packed`");
_Static_assert(sizeof(gm_th1g69d7vpipg) == 40 && _Alignof(gm_th1g69d7vpipg) == 8 && offsetof(gm_th1g69d7vpipg, f0) == 0 && offsetof(gm_th1g69d7vpipg, f1) == 8, "layout of `WriteSink`");
_Static_assert(sizeof(gm_tioi3jh9v22g5) == 56 && _Alignof(gm_tioi3jh9v22g5) == 8 && offsetof(gm_tioi3jh9v22g5, f0) == 0 && offsetof(gm_tioi3jh9v22g5, f1) == 8 && offsetof(gm_tioi3jh9v22g5, f2) == 48, "layout of `ElseExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tlbrdhah49ci5) == 40 && _Alignof(gm_tlbrdhah49ci5) == 8 && offsetof(gm_tlbrdhah49ci5, f0) == 0 && offsetof(gm_tlbrdhah49ci5, f1) == 32, "layout of `?EffectNamed`");
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tqqhoivahirr0) == 136 && _Alignof(gm_tqqhoivahirr0) == 8 && offsetof(gm_tqqhoivahirr0, f0) == 0 && offsetof(gm_tqqhoivahirr0, f1) == 16 && offsetof(gm_tqqhoivahirr0, f2) == 32 && offsetof(gm_tqqhoivahirr0, f3) == 40 && offsetof(gm_tqqhoivahirr0, f4) == 56 && offsetof(gm_tqqhoivahirr0, f5) == 64 && offsetof(gm_tqqhoivahirr0, f6) == 80 && offsetof(gm_tqqhoivahirr0, f7) == 96 && offsetof(gm_tqqhoivahirr0, f8) == 128, "layout of `FnSig`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tioi3jh9v22g5 v11; void * v12; void * v13; void * v14; gm_t3mf58gv9kf3n v15; void * v16; gm_tlljg61a2ctgq v17; gm_t3mf58gv9kf3n v18; gm_tao63pk3r18v5 v19; gm_tioie2ju3q4ul v20; gm_tupk62cr6lbdu v21; void * v22; gm_tgtub0v94d5u5 v23; gm_tgtub0v94d5u5 v24; gm_tgtub0v94d5u5 v25; gm_t3mf58gv9kf3n v26; gm_t3mf58gv9kf3n v27; void * v28; void * v29; void * v30; void * v31; void * v32; gm_tpe1hv3fekn05 v33; void * v34; void * v35; gm_tibupt4dmcqai v36; void * v37; void * v38; void * v39; void * v40; void * v41; gm_t79rbdv4rafe5 v42; void * v43; gm_tchr52g0ema53 v44; gm_t1s75i08qtptd v45; gm_t3mf58gv9kf3n v46; gm_tet9guhev5r4u v47; } f1; } gm_tu7bkdkp87id4;
_Static_assert(sizeof(gm_t150deeftog49) == 96 && _Alignof(gm_t150deeftog49) == 8 && offsetof(gm_t150deeftog49, f0) == 0 && offsetof(gm_t150deeftog49, f1) == 40 && offsetof(gm_t150deeftog49, f2) == 56 && offsetof(gm_t150deeftog49, f3) == 72 && offsetof(gm_t150deeftog49, f4) == 88, "layout of `WriteExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tkhefsnf04npe v0; } f1; } gm_t3874q2h2pnn3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tu7bkdkp87id4 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tcgeu322d6b2e;
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; gm_tiilmfd16v3fc v3; gm_tnpifv20irnph v4; uint32_t v5; gm_tcc1rq4n1avb2 v6; gm_t88rcucg1b7uk v7; gm_tkhefsnf04npe v8; uint64_t v9; gm_t88rcucg1b7uk v10; } f1; } gm_tp38dar543rag;
_Static_assert(sizeof(gm_tu7bkdkp87id4) == 64 && _Alignof(gm_tu7bkdkp87id4) == 8 && offsetof(gm_tu7bkdkp87id4, f0) == 0 && offsetof(gm_tu7bkdkp87id4, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t3874q2h2pnn3) == 112 && _Alignof(gm_t3874q2h2pnn3) == 8 && offsetof(gm_t3874q2h2pnn3, f0) == 0 && offsetof(gm_t3874q2h2pnn3, f1) == 8, "layout of `UntypedResult`");
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
typedef struct { gm_tcgeu322d6b2e f0; uint8_t f1; uint8_t pe[7]; } gm_tbiuh1hvlb0td;
_Static_assert(sizeof(gm_tcgeu322d6b2e) == 88 && _Alignof(gm_tcgeu322d6b2e) == 8 && offsetof(gm_tcgeu322d6b2e, f0) == 0 && offsetof(gm_tcgeu322d6b2e, f1) == 8 && offsetof(gm_tcgeu322d6b2e, f2) == 72, "layout of `Expr`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
typedef struct { gm_t3874q2h2pnn3 f0; uint8_t f1; uint8_t pe[7]; } gm_tjvtk3opk6qek;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t08olq97rscn3 f0; gm_tcgeu322d6b2e f1; } gm_tnv8opid9s8jb;
_Static_assert(sizeof(gm_tp38dar543rag) == 112 && _Alignof(gm_tp38dar543rag) == 8 && offsetof(gm_tp38dar543rag, f0) == 0 && offsetof(gm_tp38dar543rag, f1) == 8, "layout of `DeclValue`");
typedef struct { gm_ta6d02vm4prht f0; uint8_t f1; uint8_t pe[7]; } gm_trf21hcupcc4r;
_Static_assert(sizeof(gm_tbiuh1hvlb0td) == 96 && _Alignof(gm_tbiuh1hvlb0td) == 8 && offsetof(gm_tbiuh1hvlb0td, f0) == 0 && offsetof(gm_tbiuh1hvlb0td, f1) == 88, "layout of `?Expr`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_tjvtk3opk6qek) == 120 && _Alignof(gm_tjvtk3opk6qek) == 8 && offsetof(gm_tjvtk3opk6qek, f0) == 0 && offsetof(gm_tjvtk3opk6qek, f1) == 112, "layout of `?UntypedResult`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcgeu322d6b2e v0; gm_tnv8opid9s8jb v1; gm_tcgeu322d6b2e v2; } f1; } gm_tnt0hbcfpa0qo;
_Static_assert(sizeof(gm_tnv8opid9s8jb) == 120 && _Alignof(gm_tnv8opid9s8jb) == 8 && offsetof(gm_tnv8opid9s8jb, f0) == 0 && offsetof(gm_tnv8opid9s8jb, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_trf21hcupcc4r) == 120 && _Alignof(gm_trf21hcupcc4r) == 8 && offsetof(gm_trf21hcupcc4r, f0) == 0 && offsetof(gm_trf21hcupcc4r, f1) == 112, "layout of `?LocalBinding`");
typedef struct { gm_tnt0hbcfpa0qo f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t3lki7dtjncns;
_Static_assert(sizeof(gm_tnt0hbcfpa0qo) == 128 && _Alignof(gm_tnt0hbcfpa0qo) == 8 && offsetof(gm_tnt0hbcfpa0qo, f0) == 0 && offsetof(gm_tnt0hbcfpa0qo, f1) == 8, "layout of `ArgKind`");
_Static_assert(sizeof(gm_t3lki7dtjncns) == 144 && _Alignof(gm_t3lki7dtjncns) == 8 && offsetof(gm_t3lki7dtjncns, f0) == 0 && offsetof(gm_t3lki7dtjncns, f1) == 128, "layout of `Arg`");
struct gm_fr_arg_value_gavegdu {
    gm_frame h;
    gm_tcgeu322d6b2e l3; /* lit */
    gm_trqfvmjtt4sij l4; /* pre */
    void * ret;
};
struct gm_fr_argument_order_jhg33u8 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* order */
    gm_t3lki7dtjncns l6; /* a */
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_assert__dllohqd {
    gm_frame h;
    gm_t3lki7dtjncns l5; /* a */
    gm_tcgeu322d6b2e l6; /* c */
    gm_tcgeu322d6b2e l8; /* x */
    gm_trqfvmjtt4sij l10; /* both */
    void * ret;
};
struct gm_fr_bind_args_dnih8ih {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* named_here */
    gm_t3lki7dtjncns l9; /* a */
    gm_trqfvmjtt4sij l11; /* positional */
    gm_t5v0c8ia6a5mo l15; /* p */
    gm_ts5t31j0bugq1 l18; /* packed */
    gm_trqfvmjtt4sij l22; /* out */
    gm_t4j35k4k4pvmb l28; /* b */
    gm_trqfvmjtt4sij l31; /* stmts */
    gm_trqfvmjtt4sij l32; /* written */
    gm_t3lki7dtjncns l35; /* a */
    gm_tcgeu322d6b2e l36; /* e */
    gm_tcgeu322d6b2e l40; /* e */
    gm_tcgeu322d6b2e l43; /* e */
    gm_ttu09lij36f8c ret;
};
struct gm_fr_bind_spread_parts_lmknlmc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_call_decl_sj6f05u {
    gm_frame h;
    void * ret;
};
struct gm_fr_call_fn_2prsqv9 {
    gm_frame h;
    gm_tqqhoivahirr0 l4; /* sig */
    gm_trqfvmjtt4sij l10; /* vals */
    gm_t3lki7dtjncns l13; /* a */
    void * ret;
};
struct gm_fr_call_l10ebge {
    gm_frame h;
    gm_tcgeu322d6b2e l6; /* a */
    gm_t3874q2h2pnn3 l8; /* r */
    gm_tkhefsnf04npe l9; /* v */
    gm_ta6d02vm4prht l22; /* b */
    void * ret;
};
struct gm_fr_call_value_t2nv21i {
    gm_frame h;
    gm_tddtjfggdat0d l5; /* f */
    gm_tddtjfggdat0d l6; /* f */
    gm_tddtjfggdat0d l7; /* sig */
    gm_trqfvmjtt4sij l8; /* params */
    gm_trqfvmjtt4sij l14; /* stmts */
    void * ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_construct_optional_cffo1ol {
    gm_frame h;
    gm_tcgeu322d6b2e l5; /* x */
    void * ret;
};
struct gm_fr_conversion_2qjq323 {
    gm_frame h;
    gm_tpautr4br7h3l l6; /* def */
    gm_tcgeu322d6b2e l10; /* x */
    gm_tnpj2jtv1r8pa l11; /* found */
    gm_t0mglksrkfa5e l14; /* f */
    gm_t0mglksrkfa5e l15; /* f */
    gm_trqfvmjtt4sij l17; /* one */
    gm_tcgeu322d6b2e l26; /* x */
    gm_t3874q2h2pnn3 l29; /* r */
    gm_tkhefsnf04npe l30; /* u */
    void * ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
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
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_he774nl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_moftl2f {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qm5tp1g {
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
struct gm_fr_expect_eq_iu4ojmi {
    gm_frame h;
    gm_tcgeu322d6b2e l3; /* a */
    gm_tcgeu322d6b2e l4; /* b */
    gm_trqfvmjtt4sij l15; /* one */
    gm_trqfvmjtt4sij l17; /* pieces */
    gm_trqfvmjtt4sij l18; /* specs */
    gm_trqfvmjtt4sij l19; /* vals */
    gm_trqfvmjtt4sij l23; /* stop_args */
    gm_trqfvmjtt4sij l25; /* fail_stmts */
    gm_trqfvmjtt4sij l27; /* cond */
    gm_trqfvmjtt4sij l29; /* stmts */
    void * ret;
};
struct gm_fr_extend_gig5o6g {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_fill_defaults_3fq5ut6 {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* out */
    gm_t6j6smj7qoctu ret;
};
struct gm_fr_format_10ctmcq {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_458q1b3 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_8fudcr8 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_9ijbt7j {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_b4oiuht {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_bvitrsu {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_c8qq9n9 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_cqv4884 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_hqkpc5s {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_i1v5tqv {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_ivju6qo {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_jaikcua {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_kub2tep {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_lc07prd {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_mq9dnpb {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_q8r21un {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_qjdh7n5 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_qk20moi {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_t3u5vlm {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hoist_prefix_r1mevpl {
    gm_frame h;
    void * ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_is_const_ref_arg_s0f37he {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_literal_tree_om58rum {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_plain_data_ej4mh2m {
    gm_frame h;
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
struct gm_fr_list_084fcd6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_af74s0q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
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
struct gm_fr_list_qtk22f3 {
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
struct gm_fr_list_v5d1o9b_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_never_ty_b949mgo {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_next_positional_t5fspc1 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_one_expr_q6kn0hn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_param_default_h93ci1m {
    gm_frame h;
    void * ret;
};
struct gm_fr_param_index_78k4iut {
    gm_frame h;
    gm_t5v0c8ia6a5mo l5; /* p */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_print_bhebp9d {
    gm_frame h;
    gm_t3lki7dtjncns l6; /* a */
    gm_tcgeu322d6b2e l7; /* template */
    gm_trqfvmjtt4sij l10; /* one */
    void * ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d1r4h19 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_th7vjdre624ls l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_eb7kbhp_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_nbmosph {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_o8u01sh {
    gm_frame h;
    gm_t5v0c8ia6a5mo l1; /* x */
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
struct gm_fr_recursive_without_ret_48l31rm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_4bta8ne_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_7sj41hq {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_a6uf79v {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_emnjbt3 {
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
struct gm_fr_regrow_j7fb9h1 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_m244brh {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_report_eardf07 {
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
struct gm_fr_string_ty_j74ff0o {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_tir_literal_oh960hv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trap_t21p26s {
    gm_frame h;
    gm_tcgeu322d6b2e l3; /* m */
    void * ret;
};
struct gm_fr_u8_ty_afkvj25 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unsupported_r3r7qdh {
    gm_frame h;
    void * ret;
};
struct gm_fr_variadic_arg_dfdnlo3 {
    gm_frame h;
    gm_tcgeu322d6b2e l2; /* e */
    void * ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq5307j5k9ms(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b);
inline bool gm_equ1rt9sffme(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_arg_value_gavegdu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_argument_order_jhg33u8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_array_as_slice_gvflfg2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_assert__dllohqd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_bind_args_dnih8ih(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4, gm_b16_8 a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_spread_parts_lmknlmc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_l1kjtap(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_build_write_k6dcf8r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_builtin_type_64h714c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_call_decl_sj6f05u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_call_fn_2prsqv9(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_call_l10ebge(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_call_value_t2nv21i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_deprecated_j3dq26t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_construct_array_qkofm98(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tkn42u7na3t81 a1, gm_tf5srh4mp4b3i a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construct_enum_array_d7cisuu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construct_optional_cffo1ol(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_construct_param_array_btk60nl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_construct_struct_ve6tb88(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_construct_tuple_6ee5ejf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_conversion_2qjq323(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_default_spec_9ntjq2s(void *gm_out);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_effect_named_b8afdbp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_effect_set_vtcpipr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_moftl2f(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_equalize_ni1r5ra(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expect_bool_cdo5g1q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_expect_eq_iu4ojmi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_gig5o6g(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fill_defaults_3fq5ut6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_format_10ctmcq(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_2kt92vg(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_458q1b3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_8fudcr8(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_9ijbt7j(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_b4oiuht(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_bvitrsu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_c8qq9n9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_cqv4884(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_fdoda7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_hqkpc5s(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_i1v5tqv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_ivju6qo(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_jaikcua(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_kub2tep(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_lc07prd(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_mq9dnpb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_q8r21un(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_qjdh7n5(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_qk20moi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_roumpdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_rqlkk21(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_t3u5vlm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void * gm_f_generic_call_2tlofdi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_hoist_prefix_r1mevpl(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_hoists_13k2a2s(void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_const_ref_arg_s0f37he(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_literal_tree_om58rum(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_data_ej4mh2m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_n60iihm(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_site_8sr7vam(void * a0);
__attribute__((aligned(4))) void gm_f_iterator_arg_r0if28f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_iterator_call_as_value_00i5mch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qtk22f3(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_looks_like_type_ho5qv1k(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_module_name_cukfp7t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_method_call_hebo20o(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_member_5fd2qm9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2, uint64_t a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_module_of_n0d5f6n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_never_ty_b949mgo(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tq7s98ihonkju gm_f_new_2pnaa87(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_next_positional_t5fspc1(void * a0);
__attribute__((aligned(4))) void gm_f_note_fixed_by_ev84og7(void * a0, void * a1, gm_csguankko4lmhd a2, gm_cseahvg8v7p0vs a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_pack_rest_args_cknfrfl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void * gm_f_param_default_h93ci1m(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_param_index_78k4iut(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_perform_named_h7gr9vi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_perform_op_1nih4r3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_place_iter_pre_qn5c5b5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) void * gm_f_prefix_operand_3n5jchh(void * a0);
__attribute__((aligned(4))) void gm_f_prelude_effect_gilrmm5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_print_bhebp9d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_3ef746b(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7koe9lk(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d1r4h19(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d6c76ud_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_push_down_hge098p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_eb7kbhp_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_nbmosph(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_push_o4ckdr1(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_o8u01sh(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_r2k6rjf(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_ucgmlo2(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_vd1290p(void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_effects_0eel5vu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_recursive_without_ret_48l31rm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_0jmnnpk(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_4bta8ne_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_7sj41hq(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_a6uf79v(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_emnjbt3(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h08har5_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_hkmvuvc(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j7fb9h1(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_k4j2gj3(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_m244brh(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_raw_4ag1s1i(void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_ty_uk6c1lp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_settle_h9ikvs5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_source_location_nc1oola(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void gm_f_spread_parts_e62q2l2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_strip_wrappers_e5thpib(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_tir_literal_oh960hv(void * a0);
__attribute__((aligned(4))) void * gm_f_trap_t21p26s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_try_untyped_8j8up35(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_of_name_oqtujpn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_type_param_3av4r8i(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_uninit_message_u2c3peu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_unsupported_r3r7qdh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_unsupported_t7lgvp9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_untyped_literal_pfu1ft4(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_variadic_arg_dfdnlo3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
extern uint8_t gm_kq6v1s2hmvh[40] __attribute__((aligned(8)));
extern const uint8_t gm_s0uum3co6vapt[23];
extern const uint8_t gm_s1cbu3jc19u4t[36];
extern const uint8_t gm_s1ekjot5tdpje[67];
extern const uint8_t gm_s2hut6059od59[42];
extern const uint8_t gm_s2r7keqsravo0[6];
extern const uint8_t gm_s3231a310mran[10];
extern const uint8_t gm_s4g2k7ups3ui6[6];
extern const uint8_t gm_s75gqsar0656b[50];
extern const uint8_t gm_s8vts15kskc6n[11];
extern const uint8_t gm_s9659cpb4brmg[36];
extern const uint8_t gm_s98peh781o3et[51];
extern const uint8_t gm_s99ra887gkc8u[39];
extern const uint8_t gm_s9ur7sj9r0g63[7];
extern const uint8_t gm_sa9e77lq9q04p[16];
extern const uint8_t gm_sbs1lj6q8rfiu[44];
extern const uint8_t gm_scgahod5hue9b[56];
extern const uint8_t gm_sdm98dp52j8ep[16];
extern const uint8_t gm_sej6t944fna3a[61];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sgnvdmoebn4i7[16];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_sijukd7vsocnt[68];
extern const uint8_t gm_sinmpfqtbo9in[5];
extern const uint8_t gm_sj4n6nvsgq2jn[43];
extern const uint8_t gm_sk30fte1u6en9[33];
extern const uint8_t gm_sk8r2qbdun3l0[35];
extern const uint8_t gm_slj7i6lishtfg[47];
extern const uint8_t gm_smadkict0htlf[38];
extern const uint8_t gm_sn937bfucthvg[4];
extern const uint8_t gm_so4gnucc3fl4v[7];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_sodq0gu838ini[139];
extern const uint8_t gm_sp6qfs9r7ep2n[75];
extern const uint8_t gm_spi8n2atkg603[17];
extern const uint8_t gm_sq0dqiq83b924[9];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcg82mujgottmf[];
extern const char gm_srch6h8rdicu443[];
extern const char gm_srcl43af23eher3[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srg30626j66d1[140];
extern const uint8_t gm_srgp1m0q2ut8m[12];
extern const uint8_t gm_srqehfttj6ngk[4];
extern const uint8_t gm_ss6g2koqn63bf[5];
extern const uint8_t gm_ss7dlauv50bt8[81];
extern const uint8_t gm_ssi8bk0pvfr56[22];
extern const uint8_t gm_ssqmni9f9s44u[34];
extern const uint8_t gm_sue9kqmk98bh9[34];
extern const uint8_t gm_svg70al9ibq8e[56];
extern const gm_tmpl gm_tpl2btkd0vtln0o;
extern const gm_tmpl gm_tpl2fb8qlpeqlet;
extern const gm_tmpl gm_tpl335dut97l9dl;
extern const gm_tmpl gm_tpl34tavcs9635o;
extern const gm_tmpl gm_tpl4ht4dp62es1n;
extern const gm_tmpl gm_tpl5kgb1tfsut02;
extern const gm_tmpl gm_tpl84r77qupuujj;
extern const gm_tmpl gm_tpl87nh31l9js4u;
extern const gm_tmpl gm_tpl9vu8tqcv1d9s;
extern const gm_tmpl gm_tplbn5t5stpvru2;
extern const gm_tmpl gm_tplc2ir650ohv3d;
extern const gm_tmpl gm_tplcttkqubjcaqf;
extern const gm_tmpl gm_tplff72i6ku4gld;
extern const gm_tmpl gm_tplm2m182mt5ljj;
extern const gm_tmpl gm_tplod6iso1fh3co;
extern const gm_tmpl gm_tpls4d1lh9jd2u8;
extern const gm_tmpl gm_tplu2tisf3oaee8;
extern const gm_tmpl gm_tplvcuursopmobk;
extern const gm_tmpl gm_tplvklr3jhlo8m3;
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
inline bool gm_eq5307j5k9ms(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_equ1rt9sffme(a, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eq9oqmmiu8qc(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint16_t, a) == GM_LD(uint16_t, b);
}
inline bool gm_equ1rt9sffme(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_he774nl F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lmbdkhb_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_moftl2f(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_moftl2f F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qm5tp1g F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_gig5o6g(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_extend_gig5o6g F;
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
        gm_tftb1odc739t5 t15 = gm_f_regrow_61fb705_2(t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t20 + (uintptr_t)t21 * 88)));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
        gm_b16_8 t29 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t28)), GM_LD(void *, ((uint8_t *)&t29)), GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) * 88);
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
    GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t32 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
inline __attribute__((aligned(4))) void gm_f_format_10ctmcq(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_10ctmcq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sej6t944fna3a));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplff72i6ku4gld), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_458q1b3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_458q1b3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp6qfs9r7ep2n));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(74));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4ht4dp62es1n), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_8fudcr8(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8fudcr8 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssi8bk0pvfr56));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(21));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplcttkqubjcaqf), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_9ijbt7j(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9ijbt7j F;
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sodq0gu838ini));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(138));
    gm_t0uuhaljsf410 t3 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)a0));
    gm_f_format_rqlkk21((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl335dut97l9dl), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_b4oiuht(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_b4oiuht F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9659cpb4brmg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_t3877pk7lv748 t3 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)a0));
    gm_f_format_2kt92vg((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl34tavcs9635o), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_bvitrsu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bvitrsu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2hut6059od59));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplvcuursopmobk), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_c8qq9n9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_c8qq9n9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss7dlauv50bt8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(80));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplm2m182mt5ljj), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_cqv4884(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cqv4884 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svg70al9ibq8e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl84r77qupuujj), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_hqkpc5s(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hqkpc5s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s99ra887gkc8u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2btkd0vtln0o), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_i1v5tqv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i1v5tqv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s75gqsar0656b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplu2tisf3oaee8), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_ivju6qo(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ivju6qo F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sk8r2qbdun3l0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(34));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplod6iso1fh3co), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_jaikcua(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jaikcua F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sk30fte1u6en9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplc2ir650ohv3d), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_kub2tep(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kub2tep F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srg30626j66d1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(139));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplvklr3jhlo8m3), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_lc07prd(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lc07prd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0uum3co6vapt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl9vu8tqcv1d9s), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_mq9dnpb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mq9dnpb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssqmni9f9s44u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl87nh31l9js4u), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_q8r21un(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_q8r21un F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdm98dp52j8ep));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(15));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpls4d1lh9jd2u8), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_qjdh7n5(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qjdh7n5 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sue9kqmk98bh9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_t3877pk7lv748 t3 = GM_LD(gm_t3877pk7lv748, ((uint8_t *)a0));
    gm_f_format_2kt92vg((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl2fb8qlpeqlet), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_t3u5vlm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_t3u5vlm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slj7i6lishtfg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5kgb1tfsut02), t3);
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
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_error_8k27gd1(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_qtk22f3(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qtk22f3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_moftl2f();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb_2();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_one_expr_q6kn0hn F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l2;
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
        gm_tftb1odc739t5 t5 = gm_f_push_d943vgp_2(t3, &(*(gm_th7vjdre624ls *)((uint8_t *)t4)));
        gm_l2 = t5;
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (!t6) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l2) + 1, gm_srcg82mujgottmf, 140, 5);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7koe9lk(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_emnjbt3(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 48), ((uint8_t *)&F.l1), 48);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d1r4h19(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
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
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_m244brh(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 24), ((uint8_t *)&gm_l1), 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d6c76ud_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_h08har5_2(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 32), ((uint8_t *)&gm_l1), 32);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_eb7kbhp_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_eb7kbhp_2 F;
    void * gm_l0; /* l */
    gm_tlr9dp305htm7 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_4bta8ne_2(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 24), ((uint8_t *)&gm_l1), 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_nbmosph(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_nbmosph F;
    void * gm_l0; /* l */
    gm_t7g88i52rrtm5 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_moftl2f();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_a6uf79v(t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_o8u01sh(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_7sj41hq(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 56), ((uint8_t *)&F.l1), 56);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_recursive_without_ret_48l31rm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_recursive_without_ret_48l31rm F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tabb710d9mq2e gm_l3;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l2;
    gm_b16_8 t4 = gm_l1;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_f_format_c8qq9n9((void *)&gm_l3, (void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (!t6) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l3) + 8, gm_srcl43af23eher3, 280, 20);
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b0_1 t9 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t2, t3, t8);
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_4bta8ne_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_4bta8ne_2 F;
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_7sj41hq(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_7sj41hq F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_a6uf79v(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_a6uf79v F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)4ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_emnjbt3(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_emnjbt3 F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_m244brh(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_m244brh F;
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
__attribute__((aligned(4))) void * gm_f_arg_value_gavegdu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_arg_value_gavegdu F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l5; /* v */
    void * gm_l6; /* v */
    GM_STACK_CHECK(&F, 791u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tbiuh1hvlb0td gm_l7;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = gm_l1;
                gm_t88rcucg1b7uk t6 = gm_l2;
                gm_f_iterator_arg_r0if28f((void *)&gm_l7, (void *)NULL, cx, NULL, t4, t5, t6);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l7))[88] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l7), 88);
            }
            {
                void * t8 = gm_l0;
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t8) + 1224), 40);
            }
            {
                void * t9 = gm_l0;
                gm_trqfvmjtt4sij t10;
                gm_f_list_ir0h3tc_2((void *)&t10, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t9) + 1224), t10);
            }
            void * t11 = gm_l0;
            void * t12 = (void *)((uint8_t *)&F.l3);
            gm_t88rcucg1b7uk t13 = gm_l2;
            void * t14 = gm_f_arg_value_gavegdu((void *)NULL, cx, NULL, t11, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t14;
            {
                void * t15 = gm_l0;
                memmove((((uint8_t *)t15) + 1224), ((uint8_t *)&F.l4), 40);
            }
            void * t16 = gm_l5;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t17 = gm_l1;
        uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
        uint8_t t19 = (uint8_t)((t18 == ((uint8_t)5ULL)));
        gm_tu7bkdkp87id4 t20 = GM_LD(gm_tu7bkdkp87id4, (((uint8_t *)t17) + 8));
        gm_tu7bkdkp87id4 t21;
        memset(&t21, 0, sizeof t21);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)5ULL));
        if (t19) {
            void * t22 = gm_l0;
            gm_t88rcucg1b7uk t23 = gm_l2;
            uint8_t t24 = gm_f_is_plain_data_ej4mh2m((void *)NULL, cx, NULL, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t25 = (uint8_t)!t24;
            if (t25) {
                void * t26 = gm_l0;
                void * t27 = gm_l1;
                gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t27) + 72));
                void * t29 = gm_l0;
                void * t30 = GM_LD(void *, ((uint8_t *)t29));
                gm_t88rcucg1b7uk t31 = gm_l2;
                gm_b16_8 t32 = gm_f_uninit_message_u2c3peu((void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t33 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t26, t28, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_t88rcucg1b7uk t34 = gm_l2;
            void * t35 = gm_l1;
            gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 72));
            gm_tmun1frmr8p8u t37;
            memset(&t37, 0, sizeof t37);
            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)7ULL));
            void * t38 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t34, &t37, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t38;
            goto gm_fret;
        }
    }
    void * t39 = gm_l0;
    void * t40 = gm_l0;
    void * t41 = GM_LD(void *, ((uint8_t *)t40));
    void * t42 = gm_l1;
    gm_t88rcucg1b7uk t43 = gm_l2;
    uint8_t t44 = gm_f_is_const_ref_arg_s0f37he((void *)NULL, cx, NULL, t41, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (((uint8_t *)t39) + 536), t44);
    void * t45 = gm_l0;
    void * t46 = gm_l1;
    gm_t88rcucg1b7uk t47 = gm_l2;
    gm_tkn42u7na3t81 t48;
    GM_ST(uint8_t, (uint8_t *)&t48 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t48 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t48), t47);
    ((uint8_t *)&t48)[4] = 1;
    void * t49 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t45, t46, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t49;
    void * t50 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t50) + 536), ((uint8_t)0));
    void * t51 = gm_l0;
    void * t52 = gm_l1;
    void * t53 = gm_l6;
    gm_t88rcucg1b7uk t54 = gm_l2;
    uint8_t t55 = gm_f_iterator_call_as_value_00i5mch((void *)NULL, cx, NULL, t51, t52, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t55) {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, ((uint8_t *)t56));
        void * t58 = gm_l1;
        gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t58) + 72));
        void * t60 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t57, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t60;
        goto gm_fret;
    }
    void * t61 = gm_l0;
    void * t62 = gm_l6;
    gm_t88rcucg1b7uk t63 = gm_l2;
    void * t64 = gm_f_array_as_slice_gvflfg2((void *)NULL, cx, NULL, t61, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t64;
    void * t65 = gm_l0;
    void * t66 = gm_l6;
    gm_t88rcucg1b7uk t67 = gm_l2;
    void * t68 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t65, t66, t67);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t68;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_argument_order_jhg33u8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_argument_order_jhg33u8 F;
    gm_b16_8 gm_l0; /* params */
    gm_b16_8 gm_l1; /* args */
    uint8_t gm_l2; /* has_spread */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t08olq97rscn3 gm_l7; /* n */
    uint64_t gm_l8; /* i */
    uint8_t gm_l9; /* spreading */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* k */
    GM_STACK_CHECK(&F, 495u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tftb1odc739t5 gm_l13;
    gm_tf5srh4mp4b3i gm_l14;
    gm_tftb1odc739t5 gm_l15;
    gm_l2 = ((uint8_t)0);
    gm_trqfvmjtt4sij t18;
    gm_f_list_5dhgg4i((void *)&t18, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t18;
    gm_b16_8 t19 = gm_l1;
    gm_l4 = t19;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l5;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t25 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t23) + (uintptr_t)t25 * 144), 144);
                        {
                            {
                                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                void * t28 = (void *)((uint8_t *)&F.l3);
                                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                gm_tftb1odc739t5 t30 = gm_f_push_ucgmlo2(t28, t29);
                                gm_l13 = t30;
                                uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                                if (!t31) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l13) + 1, gm_srch6h8rdicu443, 289, 31);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)1ULL));
                                if (!t33) {
                                    goto gm_lb8;
                                }
                                memmove(((uint8_t *)&gm_l7), (((uint8_t *)&F.l6) + 8), 32);
                                {
                                    {
                                        gm_b16_8 t34 = gm_l0;
                                        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                                        gm_tf5srh4mp4b3i t36 = gm_f_param_index_78k4iut(t34, t35);
                                        gm_l14 = t36;
                                        uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l14))[8] != 0);
                                        if (!t37) {
                                            goto gm_lb10;
                                        }
                                        uint64_t t38 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                                        gm_l8 = t38;
                                        void * t39 = (void *)((uint8_t *)&F.l3);
                                        uint64_t t40 = gm_l8;
                                        gm_tftb1odc739t5 t41 = gm_f_push_ucgmlo2(t39, t40);
                                        gm_l15 = t41;
                                        uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                        if (!t42) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srch6h8rdicu443, 291, 55);
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)2ULL));
                                if (!t44) {
                                    goto gm_lb11;
                                }
                                gm_l2 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 288, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 287, 5);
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
    uint8_t t49 = gm_l2;
    gm_l9 = t49;
    gm_l11 = ((uint64_t)1ULL);
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint64_t t51 = (t50 > ((uint64_t)1ULL) ? t50 : ((uint64_t)1ULL));
    gm_l10 = t51;
    {
        for (;;) {
            uint64_t t52 = gm_l11;
            uint64_t t53 = gm_l10;
            uint8_t t54 = (t52 < t53);
            if (!t54) {
                goto gm_lb12;
            }
            {
                {
                    {
                        uint64_t t55 = gm_l11;
                        gm_l12 = t55;
                        void * t56 = GM_LD(void *, ((uint8_t *)&F.l3));
                        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        uint64_t t58 = gm_l12;
                        uint64_t r59; bool o60 = __builtin_sub_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `-`", gm_srch6h8rdicu443, 298, 18);
                        uint64_t t61 = r59;
                        if ((uintptr_t)t61 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t61, t57, gm_srch6h8rdicu443, 298, 12);
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t56) + (uintptr_t)t61 * 8));
                        void * t63 = GM_LD(void *, ((uint8_t *)&F.l3));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                        uint64_t t65 = gm_l12;
                        if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srch6h8rdicu443, 298, 27);
                        uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t63) + (uintptr_t)t65 * 8));
                        uint8_t t67 = (t62 > t66);
                        if (t67) {
                            gm_l9 = ((uint8_t)1);
                        }
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 297, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t68 = gm_l11;
            uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
            uint64_t t71 = r69;
            gm_l11 = t71;
        }
    }
gm_lb12:;
    uint8_t t72 = gm_l2;
    uint8_t t73 = gm_l9;
    gm_tqs5p4n2tq19v t74;
    GM_ST(uint8_t, ((uint8_t *)&t74 + 0), t72);
    GM_ST(uint8_t, ((uint8_t *)&t74 + 1), t73);
    F.ret = t74;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_assert__dllohqd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_assert__dllohqd F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l7; /* cond */
    void * gm_l9; /* m */
    GM_STACK_CHECK(&F, 1047u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    void * gm_l14;
    gm_tftb1odc739t5 gm_l15;
    gm_tftb1odc739t5 gm_l16;
    gm_b16_8 t14 = gm_l1;
    gm_l3 = t14;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l4;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t20 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t18) + (uintptr_t)t20 * 144), 144);
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_l13 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l13 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 536, 12);
                        }
gm_lb6:;
                        uint8_t t23 = gm_l13;
                        if (t23) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint8_t t25 = (t24 > ((uint64_t)2ULL));
                            gm_l12 = t25;
                        }
                        uint8_t t26 = gm_l12;
                        if (t26) {
                            gm_l11 = ((uint8_t)1);
                        } else {
                            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint8_t t28 = ((t27 == ((uint64_t)0ULL)));
                            gm_l11 = t28;
                        }
                        uint8_t t29 = gm_l11;
                        if (t29) {
                            void * t30 = gm_l0;
                            gm_tl874t2atnlh3 t31 = gm_l2;
                            gm_b16_8 t32;
                            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s98peh781o3et));
                            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(50));
                            gm_b0_1 t33 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t30, t31, t32);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t34 = gm_l0;
                            void * t35 = GM_LD(void *, ((uint8_t *)t34));
                            gm_tl874t2atnlh3 t36 = gm_l2;
                            void * t37 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t35, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t37;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 535, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t38 = gm_l4;
            uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
            uint64_t t41 = r39;
            gm_l4 = t41;
        }
    }
gm_lb1:;
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t43 = ((t42 == ((uint64_t)0ULL)));
    if (t43) {
        void * t44 = gm_l0;
        gm_tl874t2atnlh3 t45 = gm_l2;
        gm_b16_8 t46;
        GM_ST(void *, (uint8_t *)&t46, (void *)(gm_s98peh781o3et));
        GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(50));
        gm_b0_1 t47 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t44, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, ((uint8_t *)t48));
        gm_tl874t2atnlh3 t50 = gm_l2;
        void * t51 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t51;
        goto gm_fret;
    }
    {
        {
            {
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t53, gm_srch6h8rdicu443, 545, 23);
                uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)0ULL));
                if (!t55) {
                    goto gm_lb10;
                }
                memmove(((uint8_t *)&F.l6), ((((uint8_t *)t52) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 88);
            }
            void * t56 = gm_l0;
            void * t57 = (void *)((uint8_t *)&F.l6);
            void * t58 = gm_l0;
            void * t59 = GM_LD(void *, ((uint8_t *)t58));
            void * t60 = (void *)(((uint8_t *)t59) + 8);
            gm_t88rcucg1b7uk t61 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tkn42u7na3t81 t62;
            GM_ST(uint8_t, (uint8_t *)&t62 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t62 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t62), t61);
            ((uint8_t *)&t62)[4] = 1;
            void * t63 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t56, t57, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t63;
            void * t64 = gm_l0;
            void * t65 = gm_l7;
            void * t66 = gm_f_expect_bool_cdo5g1q((void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t66;
            uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t68 = ((t67 == ((uint64_t)2ULL)));
            if (t68) {
                {
                    {
                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t70, gm_srch6h8rdicu443, 549, 27);
                        uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t69) + (uintptr_t)((uint64_t)1ULL) * 144) + 0));
                        uint8_t t72 = (uint8_t)(t71 == ((uint8_t)0ULL));
                        if (!t72) {
                            goto gm_lb12;
                        }
                        memmove(((uint8_t *)&F.l8), ((((uint8_t *)t69) + (uintptr_t)((uint64_t)1ULL) * 144) + 8), 88);
                        void * t73 = gm_l0;
                        void * t74 = gm_l0;
                        void * t75 = (void *)((uint8_t *)&F.l8);
                        void * t76 = gm_l0;
                        void * t77 = GM_LD(void *, ((uint8_t *)t76));
                        void * t78 = (void *)(((uint8_t *)t77) + 8);
                        gm_t88rcucg1b7uk t79 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t78);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tkn42u7na3t81 t80;
                        GM_ST(uint8_t, (uint8_t *)&t80 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t80 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t80), t79);
                        ((uint8_t *)&t80)[4] = 1;
                        void * t81 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t74, t75, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t82 = gm_l0;
                        void * t83 = GM_LD(void *, ((uint8_t *)t82));
                        void * t84 = (void *)(((uint8_t *)t83) + 8);
                        gm_t88rcucg1b7uk t85 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t86 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t73, t81, t85);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t86;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t87 = gm_l0;
                    void * t88 = GM_LD(void *, ((uint8_t *)t87));
                    gm_tl874t2atnlh3 t89 = gm_l2;
                    void * t90 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t88, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t90;
                    goto gm_fret;
                    gm_l14 = ((void *)0);
                }
gm_lb11:;
                void * t91 = gm_l14;
                gm_l9 = t91;
            } else {
                void * t92 = gm_l0;
                void * t93 = GM_LD(void *, ((uint8_t *)t92));
                void * t94 = (void *)(((uint8_t *)t93) + 8);
                gm_t88rcucg1b7uk t95 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t94);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t96;
                GM_ST(void *, (uint8_t *)&t96, (void *)(gm_spi8n2atkg603));
                GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(16));
                gm_tl874t2atnlh3 t97 = gm_l2;
                gm_tmun1frmr8p8u t98;
                memset(&t98, 0, sizeof t98);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)4ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 8), t96);
                void * t99 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t95, &t98, t97);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t99;
            }
            {
                gm_trqfvmjtt4sij t100;
                gm_f_list_vp1djv1_2((void *)&t100, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t100;
            }
            {
                void * t101 = (void *)((uint8_t *)&F.l10);
                void * t102 = gm_l7;
                gm_tftb1odc739t5 t103 = gm_f_push_d943vgp_2(t101, &(*(gm_th7vjdre624ls *)((uint8_t *)t102)));
                gm_l15 = t103;
            }
            uint8_t t104 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
            if (!t104) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srch6h8rdicu443, 555, 5);
            {
                void * t105 = (void *)((uint8_t *)&F.l10);
                void * t106 = gm_l9;
                gm_tftb1odc739t5 t107 = gm_f_push_d943vgp_2(t105, &(*(gm_th7vjdre624ls *)((uint8_t *)t106)));
                gm_l16 = t107;
            }
            uint8_t t108 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (!t108) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 1, gm_srch6h8rdicu443, 556, 5);
            {
                void * t109 = gm_l0;
                void * t110 = GM_LD(void *, ((uint8_t *)t109));
                void * t111 = (void *)(((uint8_t *)t110) + 8);
                gm_t88rcucg1b7uk t112 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_t8588ma2cr9d7 t114;
                GM_ST(uint8_t, (uint8_t *)&t114 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t114 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t114 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t114 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)63ULL));
                gm_t9q8lhljes74c t115;
                GM_ST(uint32_t, (uint8_t *)&t115 + 12, 0);
                GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t115 + 0), t114);
                GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t113);
                gm_tl874t2atnlh3 t116 = gm_l2;
                gm_tmun1frmr8p8u t117;
                GM_ST(uint8_t, (uint8_t *)&t117 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t117 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t117 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t117 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t117 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t117 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)32ULL));
                GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t117 + 8), t115);
                void * t118 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t112, &t117, t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t118;
                goto gm_fret;
            }
        }
gm_lb10:;
        void * t119 = gm_l0;
        void * t120 = GM_LD(void *, ((uint8_t *)t119));
        gm_tl874t2atnlh3 t121 = gm_l2;
        void * t122 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t120, t121);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t122;
        goto gm_fret;
    }
gm_lb9:;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_bind_args_dnih8ih(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4, gm_b16_8 a5) {
    struct gm_fr_bind_args_dnih8ih F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* params */
    uint64_t gm_l2; /* callee_module */
    gm_b16_8 gm_l3; /* args0 */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* what */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t08olq97rscn3 gm_l10; /* n */
    uint64_t gm_l12; /* max */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint8_t gm_l16; /* ok */
    gm_b16_8 gm_l17; /* args */
    gm_b16_8 gm_l19; /* a */
    gm_tl874t2atnlh3 gm_l20; /* sp */
    gm_b16_8 gm_l21; /* msg */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    gm_tqs5p4n2tq19v gm_l25; /* order */
    uint8_t gm_l26; /* has_spread */
    uint8_t gm_l27; /* spreading */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l37; /* i */
    void * gm_l38; /* v */
    gm_t08olq97rscn3 gm_l39; /* n */
    uint64_t gm_l41; /* i */
    void * gm_l42; /* v */
    gm_b16_8 gm_l44; /* parts */
    GM_STACK_CHECK(&F, 3015u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tftb1odc739t5 gm_l45;
    uint8_t gm_l46;
    gm_tftb1odc739t5 gm_l47;
    gm_tck5nas0nf5v8 gm_l48;
    gm_tftb1odc739t5 gm_l49;
    gm_tftb1odc739t5 gm_l50;
    gm_tftb1odc739t5 gm_l51;
    gm_tf5srh4mp4b3i gm_l52;
    gm_tabb710d9mq2e gm_l53;
    gm_tf5srh4mp4b3i gm_l54;
    gm_tabb710d9mq2e gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    uint8_t gm_l58;
    gm_tabb710d9mq2e gm_l59;
    gm_th2lqbo77pvsc gm_l60;
    {
        gm_trqfvmjtt4sij t41;
        gm_f_list_epvducg((void *)&t41, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t41;
        gm_b16_8 t42 = gm_l3;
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
                    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t48 = gm_l8;
                    {
                        {
                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t46) + (uintptr_t)t48 * 144), 144);
                            {
                                {
                                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)1ULL));
                                    if (!t50) {
                                        goto gm_lb7;
                                    }
                                    memmove(((uint8_t *)&gm_l10), (((uint8_t *)&F.l9) + 8), 32);
                                    void * t51 = (void *)((uint8_t *)&F.l6);
                                    gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                                    gm_tftb1odc739t5 t53 = gm_f_push_3ef746b(t51, t52);
                                    gm_l45 = t53;
                                    uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l45))[0] != 0);
                                    if (!t54) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l45) + 1, gm_srch6h8rdicu443, 207, 37);
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 206, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t55 = gm_l8;
                uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                uint64_t t58 = r56;
                gm_l8 = t58;
            }
        }
gm_lb1:;
        gm_trqfvmjtt4sij t59;
        gm_f_list_s83jn2q((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t59;
        gm_l12 = ((uint64_t)0ULL);
        gm_b16_8 t60 = gm_l1;
        gm_l13 = t60;
        gm_l14 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t61 = gm_l14;
                uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                uint8_t t63 = (t61 < t62);
                if (!t63) {
                    goto gm_lb8;
                }
                {
                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                    uint64_t t66 = gm_l14;
                    {
                        {
                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t64) + (uintptr_t)t66 * 56), 56);
                            void * t67 = (void *)((uint8_t *)&F.l15);
                            uint8_t t68 = gm_f_is_site_8sr7vam(t67);
                            uint8_t t69 = (uint8_t)!t68;
                            if (t69) {
                                gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                uint8_t t72 = 0;
                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t71) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t71))) + i * 16, ((uint8_t *)&t70))) { t72 = 1; break; }
                                uint8_t t73 = (uint8_t)(!t72);
                                gm_l46 = t73;
                            } else {
                                gm_l46 = ((uint8_t)0);
                            }
                            uint8_t t74 = gm_l46;
                            gm_l16 = t74;
                            void * t75 = (void *)((uint8_t *)&F.l11);
                            uint8_t t76 = gm_l16;
                            gm_tftb1odc739t5 t77 = gm_f_push_vd1290p(t75, t76);
                            gm_l47 = t77;
                            uint8_t t78 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                            if (!t78) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l47) + 1, gm_srch6h8rdicu443, 213, 9);
                            uint8_t t79 = gm_l16;
                            if (t79) {
                                uint64_t t80 = gm_l12;
                                uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
                                if (o82) gm_trap("integer overflow in `+`", gm_srch6h8rdicu443, 214, 17);
                                uint64_t t83 = r81;
                                gm_l12 = t83;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 211, 5);
                    }
gm_lb11:;
                }
gm_lb10:;
                uint64_t t84 = gm_l14;
                uint64_t r85; bool o86 = __builtin_add_overflow(t84, ((uint64_t)1ULL), &r85);
                uint64_t t87 = r85;
                gm_l14 = t87;
            }
        }
gm_lb8:;
    }
    {
        gm_b16_8 t88 = gm_l3;
        gm_l17 = t88;
        {
            {
                {
                    gm_b16_8 t89 = gm_l1;
                    gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                    gm_b16_8 t92 = gm_l3;
                    gm_tl874t2atnlh3 t93 = gm_l4;
                    gm_f_pack_rest_args_cknfrfl((void *)&gm_l48, (void *)NULL, cx, NULL, t89, t91, t92, t93);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l48))[40] != 0);
                if (!t94) {
                    goto gm_lb14;
                }
                {
                    memmove(((uint8_t *)&F.l18), ((uint8_t *)&gm_l48), 40);
                }
                {
                    {
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                        uint8_t t96 = (uint8_t)(t95 == ((uint8_t)0ULL));
                        if (!t96) {
                            goto gm_lb16;
                        }
                        gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&F.l18) + 8));
                        gm_l19 = t97;
                        gm_b16_8 t98 = gm_l19;
                        gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
                        gm_l17 = t99;
                        goto gm_lb15;
                    }
gm_lb16:;
                    {
                        uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                        uint8_t t101 = (uint8_t)(t100 == ((uint8_t)1ULL));
                        if (!t101) {
                            goto gm_lb17;
                        }
                        gm_tl874t2atnlh3 t102 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l18) + 8));
                        gm_l20 = t102;
                        gm_b16_8 t103 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l18) + 8) + 16));
                        gm_l21 = t103;
                        void * t104 = gm_l0;
                        gm_tl874t2atnlh3 t105 = gm_l20;
                        gm_b16_8 t106 = gm_l21;
                        gm_b0_1 t107 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t104, t105, t106);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_trqfvmjtt4sij t108;
                            gm_f_list_vp1djv1_2((void *)&t108, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l22 = t108;
                        }
                        gm_b16_8 t109 = gm_l1;
                        gm_l23 = t109;
                        gm_l24 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t110 = gm_l24;
                                uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                uint8_t t112 = (t110 < t111);
                                if (!t112) {
                                    goto gm_lb18;
                                }
                                {
                                    void * t113 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    uint64_t t115 = gm_l24;
                                    {
                                        {
                                            void * t116 = (void *)((uint8_t *)&F.l22);
                                            void * t117 = gm_l0;
                                            void * t118 = GM_LD(void *, ((uint8_t *)t117));
                                            gm_tl874t2atnlh3 t119 = gm_l4;
                                            void * t120 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t118, t119);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tftb1odc739t5 t121 = gm_f_push_d943vgp_2(t116, &(*(gm_th7vjdre624ls *)((uint8_t *)t120)));
                                            gm_l49 = t121;
                                            uint8_t t122 = (uint8_t)!((((uint8_t *)&gm_l49))[0] != 0);
                                            if (!t122) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l49) + 1, gm_srch6h8rdicu443, 223, 35);
                                            goto gm_lb21;
                                        }
gm_lb22:;
                                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 223, 17);
                                    }
gm_lb21:;
                                }
gm_lb20:;
                                uint64_t t123 = gm_l24;
                                uint64_t r124; bool o125 = __builtin_add_overflow(t123, ((uint64_t)1ULL), &r124);
                                uint64_t t126 = r124;
                                gm_l24 = t126;
                            }
                        }
gm_lb18:;
                        {
                            gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                            gm_b16_8 t128 = gm_f_empty_slice_vj3ckdj_2();
                            gm_t6j6smj7qoctu t129;
                            GM_ST(gm_b16_8, ((uint8_t *)&t129 + 0), t127);
                            GM_ST(gm_b16_8, ((uint8_t *)&t129 + 16), t128);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
                            GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t129);
                            ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
                            goto gm_fdone;
                        }
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 218, 9);
                }
gm_lb15:;
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
    }
    {
        gm_b16_8 t130 = gm_l1;
        gm_b16_8 t131 = gm_l17;
        gm_tqs5p4n2tq19v t132 = gm_f_argument_order_jhg33u8((void *)NULL, cx, NULL, t130, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l25 = t132;
        uint8_t t133 = GM_LD(uint8_t, ((uint8_t *)&gm_l25));
        gm_l26 = t133;
        uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 1));
        gm_l27 = t134;
        gm_b16_8 t135 = gm_l1;
        gm_b16_8 t136 = gm_l5;
        gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&t137));
        uint64_t t139 = gm_l12;
        gm_trqfvmjtt4sij t140;
        gm_f_list_pmp06kq((void *)&t140, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t141;
        gm_f_list_s83jn2q((void *)&t141, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4j35k4k4pvmb t142;
        GM_ST(uint16_t, (uint8_t *)&t142 + 146, 0);
        GM_ST(uint32_t, (uint8_t *)&t142 + 148, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 0), t135);
        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 16), t136);
        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 32), t138);
        GM_ST(uint64_t, ((uint8_t *)&t142 + 48), t139);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t142 + 56), t140);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t142 + 96), t141);
        GM_ST(uint64_t, ((uint8_t *)&t142 + 136), ((uint64_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t142 + 144), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t142 + 145), ((uint8_t)0));
        F.l28 = t142;
        gm_b16_8 t143 = gm_l1;
        gm_l29 = t143;
        gm_l30 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t144 = gm_l30;
                uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                uint8_t t146 = (t144 < t145);
                if (!t146) {
                    goto gm_lb23;
                }
                {
                    void * t147 = GM_LD(void *, ((uint8_t *)&gm_l29));
                    uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                    uint64_t t149 = gm_l30;
                    {
                        {
                            void * t150 = (void *)(((uint8_t *)&F.l28) + 56);
                            gm_tftb1odc739t5 t151 = gm_f_push_r2k6rjf(t150, ((void *)0));
                            gm_l50 = t151;
                            uint8_t t152 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
                            if (!t152) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l50) + 1, gm_srch6h8rdicu443, 233, 9);
                            void * t153 = (void *)(((uint8_t *)&F.l28) + 96);
                            gm_tftb1odc739t5 t154 = gm_f_push_vd1290p(t153, ((uint8_t)0));
                            gm_l51 = t154;
                            uint8_t t155 = (uint8_t)!((((uint8_t *)&gm_l51))[0] != 0);
                            if (!t155) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l51) + 1, gm_srch6h8rdicu443, 234, 9);
                            goto gm_lb26;
                        }
gm_lb27:;
                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 232, 5);
                    }
gm_lb26:;
                }
gm_lb25:;
                uint64_t t156 = gm_l30;
                uint64_t r157; bool o158 = __builtin_add_overflow(t156, ((uint64_t)1ULL), &r157);
                uint64_t t159 = r157;
                gm_l30 = t159;
            }
        }
gm_lb23:;
        gm_trqfvmjtt4sij t160;
        gm_f_list_ir0h3tc_2((void *)&t160, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l31 = t160;
        gm_trqfvmjtt4sij t161;
        gm_f_list_5dhgg4i((void *)&t161, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t161;
        gm_b16_8 t162 = gm_l17;
        gm_l33 = t162;
        gm_l34 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t163 = gm_l34;
                uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                uint8_t t165 = (t163 < t164);
                if (!t165) {
                    goto gm_lb28;
                }
                {
                    void * t166 = GM_LD(void *, ((uint8_t *)&gm_l33));
                    uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    uint64_t t168 = gm_l34;
                    {
                        {
                            memmove(((uint8_t *)&F.l35), (((uint8_t *)t166) + (uintptr_t)t168 * 144), 144);
                            {
                                {
                                    uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                    uint8_t t170 = (uint8_t)(t169 == ((uint8_t)0ULL));
                                    if (!t170) {
                                        goto gm_lb34;
                                    }
                                    memmove(((uint8_t *)&F.l36), (((uint8_t *)&F.l35) + 8), 88);
                                    uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&F.l28) + 144));
                                    if (t171) {
                                        void * t172 = gm_l0;
                                        gm_tl874t2atnlh3 t173 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l35) + 128));
                                        gm_b16_8 t174;
                                        GM_ST(void *, (uint8_t *)&t174, (void *)(gm_s1ekjot5tdpje));
                                        GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(66));
                                        gm_b0_1 t175 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t172, t173, t174);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t176 = (void *)((uint8_t *)&F.l28);
                                    gm_tf5srh4mp4b3i t177 = gm_f_next_positional_t5fspc1(t176);
                                    gm_l52 = t177;
                                    uint8_t t178 = (uint8_t)((((uint8_t *)&gm_l52))[8] != 0);
                                    if (t178) {
                                        uint64_t t179 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                        gm_l37 = t179;
                                    } else {
                                        {
                                            void * t180 = gm_l0;
                                            gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l35) + 128));
                                            gm_b16_8 t182 = gm_l5;
                                            uint64_t t183 = gm_l12;
                                            gm_t3877pk7lv748 t184;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t184 + 0), t182);
                                            GM_ST(uint64_t, ((uint8_t *)&t184 + 16), t183);
                                            gm_f_format_b4oiuht((void *)&gm_l53, (void *)NULL, cx, NULL, &t184);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t185 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                                            if (!t185) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l53) + 8, gm_srch6h8rdicu443, 243, 38);
                                            gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                            gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&t186));
                                            gm_b0_1 t188 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t180, t181, t187);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t189 = gm_l0;
                                        void * t190 = (void *)((uint8_t *)&F.l36);
                                        gm_tkn42u7na3t81 t191;
                                        memset(&t191, 0, sizeof t191);
                                        void * t192 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t189, t190, t191);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb30;
                                    }
                                    void * t193 = gm_l0;
                                    void * t194 = (void *)((uint8_t *)&F.l36);
                                    void * t195 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t197 = gm_l37;
                                    if ((uintptr_t)t197 >= (uintptr_t)(t196)) gm_trap_index((uintptr_t)t197, t196, gm_srch6h8rdicu443, 247, 39);
                                    gm_t88rcucg1b7uk t198 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t195) + (uintptr_t)t197 * 56) + 16));
                                    void * t199 = gm_f_arg_value_gavegdu((void *)NULL, cx, NULL, t193, t194, t198);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l38 = t199;
                                    uint8_t t200 = gm_l27;
                                    if (t200) {
                                        void * t201 = gm_l0;
                                        void * t202 = gm_l38;
                                        void * t203 = (void *)((uint8_t *)&F.l31);
                                        void * t204 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t201, t202, t203);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l38 = t204;
                                    }
                                    void * t205 = gm_l0;
                                    void * t206 = (void *)(((uint8_t *)&F.l28) + 56);
                                    void * t207 = (void *)((uint8_t *)&F.l32);
                                    uint64_t t208 = gm_l37;
                                    void * t209 = (void *)((uint8_t *)&F.l31);
                                    gm_b0_1 t210 = gm_f_place_iter_pre_qn5c5b5((void *)NULL, cx, NULL, t205, t206, t207, t208, t209);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t211 = GM_LD(void *, (((uint8_t *)&F.l28) + 56));
                                    uint64_t t212 = GM_LD(uint64_t, ((((uint8_t *)&F.l28) + 56) + 8));
                                    uint64_t t213 = gm_l37;
                                    if ((uintptr_t)t213 >= (uintptr_t)(t212)) gm_trap_index((uintptr_t)t213, t212, gm_srch6h8rdicu443, 250, 17);
                                    void * t214 = gm_l38;
                                    GM_ST(void *, (((uint8_t *)t211) + (uintptr_t)t213 * 8), t214);
                                    uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 136));
                                    uint64_t r216; bool o217 = __builtin_add_overflow(t215, ((uint64_t)1ULL), &r216);
                                    if (o217) gm_trap("integer overflow in `+`", gm_srch6h8rdicu443, 251, 17);
                                    uint64_t t218 = r216;
                                    GM_ST(uint64_t, (((uint8_t *)&F.l28) + 136), t218);
                                    goto gm_lb33;
                                }
gm_lb34:;
                                {
                                    uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                    uint8_t t220 = (uint8_t)(t219 == ((uint8_t)1ULL));
                                    if (!t220) {
                                        goto gm_lb35;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l39), (((uint8_t *)&F.l35) + 8), 32);
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l40), ((((uint8_t *)&F.l35) + 8) + 32), 88);
                                    }
                                    gm_b16_8 t221 = gm_l1;
                                    gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                                    gm_tf5srh4mp4b3i t223 = gm_f_param_index_78k4iut(t221, t222);
                                    gm_l54 = t223;
                                    uint8_t t224 = (uint8_t)((((uint8_t *)&gm_l54))[8] != 0);
                                    if (t224) {
                                        uint64_t t225 = GM_LD(uint64_t, ((uint8_t *)&gm_l54));
                                        gm_l41 = t225;
                                    } else {
                                        {
                                            void * t226 = gm_l0;
                                            gm_tl874t2atnlh3 t227 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l39) + 16));
                                            gm_b16_8 t228 = gm_l5;
                                            gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                                            gm_t6j6smj7qoctu t230;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t230 + 0), t228);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t230 + 16), t229);
                                            gm_f_format_ivju6qo((void *)&gm_l55, (void *)NULL, cx, NULL, &t230);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t231 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                            if (!t231) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l55) + 8, gm_srch6h8rdicu443, 255, 38);
                                            gm_b16_8 t232 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                            gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&t232));
                                            gm_b0_1 t234 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t226, t227, t233);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        void * t235 = gm_l0;
                                        void * t236 = (void *)((uint8_t *)&F.l40);
                                        gm_tkn42u7na3t81 t237;
                                        memset(&t237, 0, sizeof t237);
                                        void * t238 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t235, t236, t237);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb30;
                                    }
                                    void * t239 = GM_LD(void *, (((uint8_t *)&F.l28) + 96));
                                    uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)&F.l28) + 96) + 8));
                                    uint64_t t241 = gm_l41;
                                    if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srch6h8rdicu443, 259, 20);
                                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)t239) + (uintptr_t)t241 * 1));
                                    if (t242) {
                                        gm_l56 = ((uint8_t)1);
                                    } else {
                                        void * t243 = GM_LD(void *, (((uint8_t *)&F.l28) + 56));
                                        uint64_t t244 = GM_LD(uint64_t, ((((uint8_t *)&F.l28) + 56) + 8));
                                        uint64_t t245 = gm_l41;
                                        if ((uintptr_t)t245 >= (uintptr_t)(t244)) gm_trap_index((uintptr_t)t245, t244, gm_srch6h8rdicu443, 259, 38);
                                        {
                                            {
                                                uint8_t t246 = (uint8_t)(GM_LD(void *, (((uint8_t *)t243) + (uintptr_t)t245 * 8)) != 0);
                                                if (t246) {
                                                    goto gm_lb37;
                                                }
                                                gm_l58 = ((uint8_t)0);
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                            {
                                                gm_l58 = ((uint8_t)1);
                                                goto gm_lb36;
                                            }
gm_lb38:;
                                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 259, 38);
                                        }
gm_lb36:;
                                        uint8_t t247 = gm_l58;
                                        if (t247) {
                                            uint8_t t248 = gm_l26;
                                            uint8_t t249 = (uint8_t)!t248;
                                            gm_l57 = t249;
                                        } else {
                                            gm_l57 = ((uint8_t)0);
                                        }
                                        uint8_t t250 = gm_l57;
                                        gm_l56 = t250;
                                    }
                                    uint8_t t251 = gm_l56;
                                    if (t251) {
                                        void * t252 = gm_l0;
                                        gm_tl874t2atnlh3 t253 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l39) + 16));
                                        gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                                        gm_tnpifv20irnph t255;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t255 + 0), t254);
                                        gm_f_format_hqkpc5s((void *)&gm_l59, (void *)NULL, cx, NULL, t255);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t256 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                                        if (!t256) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l59) + 8, gm_srch6h8rdicu443, 260, 38);
                                        gm_b16_8 t257 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l59) + 8));
                                        gm_b16_8 t258 = GM_LD(gm_b16_8, ((uint8_t *)&t257));
                                        gm_b0_1 t259 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t252, t253, t258);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t260 = GM_LD(void *, (((uint8_t *)&F.l28) + 96));
                                    uint64_t t261 = GM_LD(uint64_t, ((((uint8_t *)&F.l28) + 96) + 8));
                                    uint64_t t262 = gm_l41;
                                    if ((uintptr_t)t262 >= (uintptr_t)(t261)) gm_trap_index((uintptr_t)t262, t261, gm_srch6h8rdicu443, 262, 17);
                                    GM_ST(uint8_t, (((uint8_t *)t260) + (uintptr_t)t262 * 1), ((uint8_t)1));
                                    void * t263 = gm_l0;
                                    void * t264 = (void *)((uint8_t *)&F.l40);
                                    void * t265 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    uint64_t t267 = gm_l41;
                                    if ((uintptr_t)t267 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t267, t266, gm_srch6h8rdicu443, 264, 39);
                                    gm_t88rcucg1b7uk t268 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t265) + (uintptr_t)t267 * 56) + 16));
                                    void * t269 = gm_f_arg_value_gavegdu((void *)NULL, cx, NULL, t263, t264, t268);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l42 = t269;
                                    uint8_t t270 = gm_l27;
                                    if (t270) {
                                        void * t271 = gm_l0;
                                        void * t272 = gm_l42;
                                        void * t273 = (void *)((uint8_t *)&F.l31);
                                        void * t274 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t271, t272, t273);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l42 = t274;
                                    }
                                    void * t275 = gm_l0;
                                    void * t276 = (void *)(((uint8_t *)&F.l28) + 56);
                                    void * t277 = (void *)((uint8_t *)&F.l32);
                                    uint64_t t278 = gm_l41;
                                    void * t279 = (void *)((uint8_t *)&F.l31);
                                    gm_b0_1 t280 = gm_f_place_iter_pre_qn5c5b5((void *)NULL, cx, NULL, t275, t276, t277, t278, t279);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t281 = GM_LD(void *, (((uint8_t *)&F.l28) + 56));
                                    uint64_t t282 = GM_LD(uint64_t, ((((uint8_t *)&F.l28) + 56) + 8));
                                    uint64_t t283 = gm_l41;
                                    if ((uintptr_t)t283 >= (uintptr_t)(t282)) gm_trap_index((uintptr_t)t283, t282, gm_srch6h8rdicu443, 267, 17);
                                    void * t284 = gm_l42;
                                    GM_ST(void *, (((uint8_t *)t281) + (uintptr_t)t283 * 8), t284);
                                    goto gm_lb33;
                                }
gm_lb35:;
                                {
                                    uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                    uint8_t t286 = (uint8_t)(t285 == ((uint8_t)2ULL));
                                    if (!t286) {
                                        goto gm_lb39;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l43), (((uint8_t *)&F.l35) + 8), 88);
                                    }
                                    {
                                        void * t287 = gm_l0;
                                        void * t288 = (void *)((uint8_t *)&F.l43);
                                        void * t289 = (void *)((uint8_t *)&F.l31);
                                        gm_f_spread_parts_e62q2l2((void *)&gm_l60, (void *)NULL, cx, NULL, t287, t288, t289);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t290 = (uint8_t)((((uint8_t *)&gm_l60))[16] != 0);
                                    if (t290) {
                                        gm_b16_8 t291 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l60));
                                        gm_l44 = t291;
                                    } else {
                                        GM_ST(uint8_t, (((uint8_t *)&F.l28) + 145), ((uint8_t)1));
                                        goto gm_lb30;
                                    }
                                    void * t292 = gm_l0;
                                    void * t293 = (void *)((uint8_t *)&F.l28);
                                    gm_b16_8 t294 = gm_l44;
                                    gm_b16_8 t295 = GM_LD(gm_b16_8, ((uint8_t *)&t294));
                                    gm_tl874t2atnlh3 t296 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l43) + 72));
                                    gm_b0_1 t297 = gm_f_bind_spread_parts_lmknlmc((void *)NULL, cx, NULL, t292, t293, t295, t296);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb33;
                                }
gm_lb39:;
                                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 239, 9);
                            }
gm_lb33:;
                            goto gm_lb31;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 238, 5);
                    }
gm_lb31:;
                }
gm_lb30:;
                uint64_t t298 = gm_l34;
                uint64_t r299; bool o300 = __builtin_add_overflow(t298, ((uint64_t)1ULL), &r299);
                uint64_t t301 = r299;
                gm_l34 = t301;
            }
        }
gm_lb28:;
    }
    {
        void * t302 = gm_l0;
        void * t303 = (void *)((uint8_t *)&F.l28);
        uint64_t t304 = gm_l2;
        gm_b16_8 t305 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
        gm_tl874t2atnlh3 t306 = gm_l4;
        gm_t6j6smj7qoctu t307;
        gm_f_fill_defaults_3fq5ut6((void *)&t307, (void *)NULL, cx, NULL, t302, t303, t304, t305, t306);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out) + 36, 0);
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out)), t307);
        ((uint8_t *)&(*(gm_ttu09lij36f8c *)gm_out))[32] = 1;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_bind_spread_parts_lmknlmc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_bind_spread_parts_lmknlmc F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_b16_8 gm_l2; /* parts */
    gm_tl874t2atnlh3 gm_l3; /* at */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_tpouv9r7lrri2 gm_l6; /* part */
    uint64_t gm_l7; /* i */
    gm_b16_8 gm_l8; /* n */
    uint64_t gm_l9; /* j */
    uint64_t gm_l10; /* j */
    GM_STACK_CHECK(&F, 1054u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tf5srh4mp4b3i gm_l11;
    gm_tabb710d9mq2e gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_tabb710d9mq2e gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    gm_tabb710d9mq2e gm_l17;
    gm_b16_8 t12 = gm_l2;
    gm_l4 = t12;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l5;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t18 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t16) + (uintptr_t)t18 * 32), 32);
                        gm_l7 = ((uint64_t)0ULL);
                        {
                            {
                                uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                                gm_l8 = t20;
                                void * t21 = gm_l1;
                                GM_ST(uint8_t, (((uint8_t *)t21) + 144), ((uint8_t)1));
                                void * t22 = gm_l1;
                                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)t22));
                                gm_b16_8 t24 = gm_l8;
                                gm_tf5srh4mp4b3i t25 = gm_f_param_index_78k4iut(t23, t24);
                                gm_l11 = t25;
                                uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                                if (t26) {
                                    uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                                    gm_l9 = t27;
                                } else {
                                    {
                                        void * t28 = gm_l0;
                                        gm_tl874t2atnlh3 t29 = gm_l3;
                                        void * t30 = gm_l1;
                                        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)t30) + 16));
                                        gm_b16_8 t32 = gm_l8;
                                        gm_t6j6smj7qoctu t33;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t31);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t32);
                                        gm_f_format_10ctmcq((void *)&gm_l12, (void *)NULL, cx, NULL, &t33);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                                        if (!t34) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 8, gm_srch6h8rdicu443, 311, 30);
                                        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
                                        gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                                        gm_b0_1 t37 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t28, t29, t36);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t38 = gm_l1;
                                    GM_ST(uint8_t, (((uint8_t *)t38) + 145), ((uint8_t)1));
                                    goto gm_lb1;
                                }
                                void * t39 = gm_l1;
                                void * t40 = GM_LD(void *, (((uint8_t *)t39) + 96));
                                uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 96) + 8));
                                uint64_t t42 = gm_l9;
                                if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srch6h8rdicu443, 315, 16);
                                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t40) + (uintptr_t)t42 * 1));
                                if (t43) {
                                    gm_l13 = ((uint8_t)1);
                                } else {
                                    void * t44 = gm_l1;
                                    void * t45 = GM_LD(void *, (((uint8_t *)t44) + 56));
                                    uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t44) + 56) + 8));
                                    uint64_t t47 = gm_l9;
                                    if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srch6h8rdicu443, 315, 33);
                                    {
                                        {
                                            uint8_t t48 = (uint8_t)(GM_LD(void *, (((uint8_t *)t45) + (uintptr_t)t47 * 8)) != 0);
                                            if (t48) {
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
                                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 315, 33);
                                    }
gm_lb8:;
                                    uint8_t t49 = gm_l14;
                                    gm_l13 = t49;
                                }
                                uint8_t t50 = gm_l13;
                                if (t50) {
                                    void * t51 = gm_l0;
                                    gm_tl874t2atnlh3 t52 = gm_l3;
                                    gm_b16_8 t53 = gm_l8;
                                    gm_tnpifv20irnph t54;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
                                    gm_f_format_hqkpc5s((void *)&gm_l15, (void *)NULL, cx, NULL, t54);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                    if (!t55) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 8, gm_srch6h8rdicu443, 316, 30);
                                    gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
                                    gm_b0_1 t58 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t51, t52, t57);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t59 = gm_l1;
                                    GM_ST(uint8_t, (((uint8_t *)t59) + 145), ((uint8_t)1));
                                    goto gm_lb1;
                                }
                                uint64_t t60 = gm_l9;
                                gm_l7 = t60;
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t61 = gm_l1;
                            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)t61) + 144));
                            if (t62) {
                                void * t63 = gm_l0;
                                gm_tl874t2atnlh3 t64 = gm_l3;
                                gm_b16_8 t65;
                                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s1ekjot5tdpje));
                                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(66));
                                gm_b0_1 t66 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t63, t64, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t67 = gm_l1;
                                GM_ST(uint8_t, (((uint8_t *)t67) + 145), ((uint8_t)1));
                                goto gm_lb1;
                            }
                            void * t68 = gm_l1;
                            gm_tf5srh4mp4b3i t69 = gm_f_next_positional_t5fspc1(t68);
                            gm_l16 = t69;
                            uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                            if (t70) {
                                uint64_t t71 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
                                gm_l10 = t71;
                            } else {
                                {
                                    void * t72 = gm_l0;
                                    gm_tl874t2atnlh3 t73 = gm_l3;
                                    void * t74 = gm_l1;
                                    gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)t74) + 16));
                                    void * t76 = gm_l1;
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)t76) + 48));
                                    gm_t3877pk7lv748 t78;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t75);
                                    GM_ST(uint64_t, ((uint8_t *)&t78 + 16), t77);
                                    gm_f_format_b4oiuht((void *)&gm_l17, (void *)NULL, cx, NULL, &t78);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t79 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                    if (!t79) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 8, gm_srch6h8rdicu443, 329, 30);
                                    gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
                                    gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&t80));
                                    gm_b0_1 t82 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t72, t73, t81);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t83 = gm_l1;
                                GM_ST(uint8_t, (((uint8_t *)t83) + 145), ((uint8_t)1));
                                goto gm_lb1;
                            }
                            uint64_t t84 = gm_l10;
                            gm_l7 = t84;
                            void * t85 = gm_l1;
                            void * t86 = gm_l1;
                            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)t86) + 136));
                            uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                            if (o89) gm_trap("integer overflow in `+`", gm_srch6h8rdicu443, 334, 13);
                            uint64_t t90 = r88;
                            GM_ST(uint64_t, (((uint8_t *)t85) + 136), t90);
                        }
gm_lb6:;
                        void * t91 = gm_l1;
                        void * t92 = GM_LD(void *, (((uint8_t *)t91) + 56));
                        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t91) + 56) + 8));
                        uint64_t t94 = gm_l7;
                        if ((uintptr_t)t94 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t94, t93, gm_srch6h8rdicu443, 336, 9);
                        void * t95 = gm_l0;
                        void * t96 = GM_LD(void *, (((uint8_t *)&gm_l6) + 24));
                        void * t97 = gm_l1;
                        void * t98 = GM_LD(void *, ((uint8_t *)t97));
                        uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)t97) + 8));
                        uint64_t t100 = gm_l7;
                        if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_srch6h8rdicu443, 336, 44);
                        gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t98) + (uintptr_t)t100 * 56) + 16));
                        void * t102 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t95, t96, t101);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(void *, (((uint8_t *)t92) + (uintptr_t)t94 * 8), t102);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 306, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t103 = gm_l5;
            uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
            uint64_t t106 = r104;
            gm_l5 = t106;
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
__attribute__((aligned(4))) void * gm_f_call_decl_sj6f05u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, void * a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_call_decl_sj6f05u F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* d */
    gm_b16_8 gm_l2; /* name */
    void * gm_l3; /* callee */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint32_t gm_l6; /* f */
    gm_t88rcucg1b7uk gm_l7; /* t */
    uint32_t gm_l8; /* eff */
    uint32_t gm_l9; /* op */
    GM_STACK_CHECK(&F, 675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tp38dar543rag gm_l10;
    gm_tabb710d9mq2e gm_l11;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    uint64_t t11 = gm_l1;
    gm_f_resolve_decl_pus042v((void *)&gm_l10, (void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)5ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
            gm_l6 = t14;
            void * t15 = gm_l0;
            uint32_t t16 = gm_l6;
            gm_b16_8 t17 = gm_l4;
            gm_tl874t2atnlh3 t18 = gm_l5;
            void * t19 = gm_f_call_fn_2prsqv9((void *)NULL, cx, NULL, t15, t16, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t19;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l10) + 8));
            gm_l7 = t22;
            void * t23 = gm_l0;
            gm_t88rcucg1b7uk t24 = gm_l7;
            gm_b16_8 t25 = gm_l4;
            gm_tl874t2atnlh3 t26 = gm_l5;
            void * t27 = gm_f_conversion_2qjq323((void *)NULL, cx, NULL, t23, t24, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t27;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)11ULL));
            if (!t29) {
                goto gm_lb4;
            }
            void * t30 = gm_l0;
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            gm_tl874t2atnlh3 t32 = gm_l5;
            void * t33 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t33;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)6ULL));
            if (!t35) {
                goto gm_lb5;
            }
            uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)&gm_l10) + 8));
            gm_l8 = t36;
            uint32_t t37 = GM_LD(uint32_t, ((((uint8_t *)&gm_l10) + 8) + 4));
            gm_l9 = t37;
            void * t38 = gm_l0;
            uint32_t t39 = gm_l8;
            uint32_t t40 = gm_l9;
            gm_b16_8 t41 = gm_l4;
            gm_tl874t2atnlh3 t42 = gm_l5;
            void * t43 = gm_f_perform_op_1nih4r3((void *)NULL, cx, NULL, t38, t39, t40, t41, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t43;
            goto gm_fret;
        }
gm_lb5:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)7ULL));
            if (!t45) {
                goto gm_lb6;
            }
            void * t46 = gm_l0;
            void * t47 = gm_l0;
            void * t48 = gm_l3;
            gm_tkn42u7na3t81 t49;
            memset(&t49, 0, sizeof t49);
            void * t50 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t47, t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t51 = gm_l4;
            gm_tl874t2atnlh3 t52 = gm_l5;
            void * t53 = gm_f_call_value_t2nv21i((void *)NULL, cx, NULL, t46, t50, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t53;
            goto gm_fret;
        }
gm_lb6:;
        {
            void * t54 = gm_l0;
            void * t55 = gm_l3;
            gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 72));
            gm_b16_8 t57 = gm_l2;
            gm_tnpifv20irnph t58;
            GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t57);
            gm_f_format_8fudcr8((void *)&gm_l11, (void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t59 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
            if (!t59) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l11) + 8, gm_srch6h8rdicu443, 136, 35);
            gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
            gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
            gm_b0_1 t62 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t54, t56, t61);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t63 = gm_l0;
            void * t64 = GM_LD(void *, ((uint8_t *)t63));
            gm_tl874t2atnlh3 t65 = gm_l5;
            void * t66 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t66;
            goto gm_fret;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 129, 5);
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
__attribute__((aligned(4))) void * gm_f_call_fn_2prsqv9(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_call_fn_2prsqv9 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint64_t gm_l5; /* n */
    uint8_t gm_l6; /* variadic */
    gm_b16_8 gm_l7; /* fixed */
    gm_t6j6smj7qoctu gm_l8; /* bound */
    gm_b16_8 gm_l9; /* all */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    void * gm_l14; /* call */
    GM_STACK_CHECK(&F, 1150u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l15;
    gm_ttu09lij36f8c gm_l16;
    gm_tftb1odc739t5 gm_l17;
    gm_tftb1odc739t5 gm_l18;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 344));
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 344) + 8));
        uint32_t t11 = gm_l1;
        if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srch6h8rdicu443, 144, 12);
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t9) + (uintptr_t)t11 * 136), 136);
    }
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 80) + 8));
    uint8_t t13 = (t12 > ((uint64_t)0ULL));
    if (t13) {
        void * t14 = gm_l0;
        uint32_t t15 = gm_l1;
        gm_b16_8 t16 = gm_l2;
        gm_tl874t2atnlh3 t17 = gm_l3;
        void * t18 = gm_f_generic_call_2tlofdi((void *)NULL, cx, NULL, t14, t15, ((void *)0), t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t18;
        goto gm_fret;
    }
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)&F.l4) + 40) + 8));
    gm_l5 = t19;
    uint32_t t20 = gm_l1;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, ((uint8_t *)t21));
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t22) + 1488));
    uint8_t t24 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t23) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t23))) + i * 4, ((uint8_t *)&t20))) { t24 = 1; break; }
    uint8_t t25 = (uint8_t)(t24);
    if (t25) {
        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t27 = gm_l5;
        uint8_t t28 = (t26 > t27);
        gm_l15 = t28;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t29 = gm_l15;
    gm_l6 = t29;
    uint8_t t30 = gm_l6;
    if (t30) {
        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t33 = gm_l5;
        uint64_t t34 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t35 = (uintptr_t)t33;
        if (t34 > t35 || t35 > (uintptr_t)t32) gm_trap_slice(t34, t35, t32, gm_srch6h8rdicu443, 148, 28);
        uint64_t t36 = ((uintptr_t)t33) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t31 + (uintptr_t)((uint64_t)0ULL) * 144)));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
        gm_l7 = t37;
    } else {
        gm_b16_8 t38 = gm_l2;
        gm_l7 = t38;
    }
    {
        void * t39 = gm_l0;
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 40));
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
        gm_b16_8 t43 = gm_l7;
        gm_tl874t2atnlh3 t44 = gm_l3;
        gm_b16_8 t45;
        GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sq0dqiq83b924));
        GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(8));
        gm_f_bind_args_dnih8ih((void *)&gm_l16, (void *)NULL, cx, NULL, t39, t41, t42, t43, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l16))[32] != 0);
    if (t46) {
        memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l16), 32);
    } else {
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
    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
    gm_l9 = t51;
    uint8_t t52 = gm_l6;
    if (t52) {
        gm_trqfvmjtt4sij t53;
        gm_f_list_vp1djv1_2((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t53;
        void * t54 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
        gm_tftb1odc739t5 t57 = gm_f_extend_gig5o6g(t54, t56);
        gm_l17 = t57;
        uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
        if (!t58) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 1, gm_srch6h8rdicu443, 153, 9);
        void * t59 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t61 = gm_l5;
        uint64_t t62 = (uintptr_t)t61;
        uint64_t t63 = (uintptr_t)t60;
        if (t62 > t63 || t63 > (uintptr_t)t60) gm_trap_slice(t62, t63, t60, gm_srch6h8rdicu443, 154, 18);
        uint64_t t64 = ((uintptr_t)t60) - (uintptr_t)t61;
        gm_b16_8 t65;
        GM_ST(void *, (uint8_t *)&t65, (void *)(((uint8_t *)t59 + (uintptr_t)t61 * 144)));
        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(t64));
        gm_l11 = t65;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t66 = gm_l12;
                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t68 = (t66 < t67);
                if (!t68) {
                    goto gm_lb1;
                }
                {
                    void * t69 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t71 = gm_l12;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t69) + (uintptr_t)t71 * 144), 144);
                            }
                            {
                                void * t72 = (void *)((uint8_t *)&F.l10);
                                void * t73 = gm_l0;
                                void * t74 = (void *)((uint8_t *)&F.l13);
                                void * t75 = gm_f_variadic_arg_dfdnlo3((void *)NULL, cx, NULL, t73, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tftb1odc739t5 t76 = gm_f_push_d943vgp_2(t72, &(*(gm_th7vjdre624ls *)((uint8_t *)t75)));
                                gm_l18 = t76;
                            }
                            uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (!t77) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l18) + 1, gm_srch6h8rdicu443, 154, 30);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 154, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t78 = gm_l12;
                uint64_t r79; bool o80 = __builtin_add_overflow(t78, ((uint64_t)1ULL), &r79);
                uint64_t t81 = r79;
                gm_l12 = t81;
            }
        }
gm_lb1:;
        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_l9 = t82;
    }
    void * t83 = gm_l0;
    void * t84 = (void *)(((uint8_t *)&F.l4) + 64);
    gm_tl874t2atnlh3 t85 = gm_l3;
    gm_b0_1 t86 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t83, t84, t85);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l4) + 56));
        uint32_t t88 = gm_l1;
        gm_b16_8 t89 = gm_l9;
        gm_tsth9qu1dv0g3 t90;
        memset(&t90, 0, sizeof t90);
        GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t90 + 8), t88);
        gm_to76jli3bqddq t91;
        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t91 + 0), t90);
        GM_ST(gm_b16_8, ((uint8_t *)&t91 + 40), t89);
        gm_tl874t2atnlh3 t92 = gm_l3;
        gm_tmun1frmr8p8u t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)33ULL));
        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t93 + 8), t91);
        void * t94 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t87, &t93, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t94;
    }
    uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)&gm_l8) + 16) + 8));
    uint8_t t96 = ((t95 == ((uint64_t)0ULL)));
    if (t96) {
        void * t97 = gm_l14;
        F.ret = t97;
        goto gm_fret;
    }
    void * t98 = gm_l14;
    gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t98));
    gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 16));
    void * t101 = gm_l14;
    gm_tl874t2atnlh3 t102 = gm_l3;
    void * t103 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t99, t100, t101, t102);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t103;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_call_l10ebge(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tkn42u7na3t81 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_call_l10ebge F;
    void * gm_l0; /* cx */
    void * gm_l1; /* callee */
    gm_b16_8 gm_l2; /* args */
    gm_tkn42u7na3t81 gm_l3; /* expect */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t08olq97rscn3 gm_l5; /* id */
    gm_t88rcucg1b7uk gm_l7; /* t */
    void * gm_l10; /* c */
    void * gm_l11; /* base */
    gm_t08olq97rscn3 gm_l12; /* name */
    gm_t716e5hdn64ba gm_l13; /* named */
    gm_t08olq97rscn3 gm_l14; /* name */
    gm_t88rcucg1b7uk gm_l15; /* t */
    void * gm_l16; /* base */
    gm_t08olq97rscn3 gm_l17; /* name */
    uint64_t gm_l18; /* m */
    uint64_t gm_l19; /* d */
    gm_t88rcucg1b7uk gm_l20; /* t */
    gm_t08olq97rscn3 gm_l21; /* id */
    uint32_t gm_l23; /* f */
    gm_t88rcucg1b7uk gm_l24; /* t */
    gm_b16_8 gm_l25; /* n */
    uint64_t gm_l26; /* d */
    gm_t88rcucg1b7uk gm_l27; /* t */
    uint32_t gm_l28; /* y */
    gm_t88rcucg1b7uk gm_l29; /* t */
    gm_b16_8 gm_l30; /* es */
    gm_t88rcucg1b7uk gm_l31; /* t */
    GM_STACK_CHECK(&F, 4640u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l32;
    gm_trf21hcupcc4r gm_l33;
    gm_tkn42u7na3t81 gm_l34;
    gm_tjvtk3opk6qek gm_l35;
    uint8_t gm_l36;
    gm_tabb710d9mq2e gm_l37;
    gm_tlbrdhah49ci5 gm_l38;
    uint8_t gm_l39;
    gm_tf5srh4mp4b3i gm_l40;
    gm_tabb710d9mq2e gm_l41;
    gm_tf5srh4mp4b3i gm_l42;
    gm_tf5srh4mp4b3i gm_l43;
    gm_tkn42u7na3t81 gm_l44;
    gm_trf21hcupcc4r gm_l45;
    gm_tabb710d9mq2e gm_l46;
    uint8_t gm_l47;
    gm_tkn42u7na3t81 gm_l48;
    gm_tabb710d9mq2e gm_l49;
    gm_tf5srh4mp4b3i gm_l50;
    gm_tkn42u7na3t81 gm_l51;
    gm_tkn42u7na3t81 gm_l52;
    {
        {
            {
                {
                    void * t62 = gm_l1;
                    uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t62) + 8) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)6ULL));
                    if (!t64) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t62) + 8) + 8), 32);
                }
                {
                    void * t65 = gm_l0;
                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                    gm_f_lookup_local_6f38t7p((void *)&gm_l33, t65, t66);
                }
                {
                    {
                        uint8_t t67 = (uint8_t)((((uint8_t *)&gm_l33))[112] != 0);
                        if (t67) {
                            goto gm_lb4;
                        }
                        gm_l32 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l32 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 6, 38);
                }
gm_lb3:;
                uint8_t t68 = gm_l32;
                if (!t68) {
                    goto gm_lb2;
                }
                uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t70 = ((t69 == ((uint64_t)1ULL)));
                if (!t70) {
                    goto gm_lb2;
                }
                {
                    void * t71 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t72)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t72, gm_srch6h8rdicu443, 6, 111);
                    uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t71) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)0ULL));
                    if (!t74) {
                        goto gm_lb2;
                    }
                    memmove(((uint8_t *)&F.l6), ((((uint8_t *)t71) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 88);
                }
                {
                    {
                        void * t75 = gm_l0;
                        void * t76 = GM_LD(void *, ((uint8_t *)t75));
                        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                        gm_tkn42u7na3t81 t78 = gm_f_type_param_3av4r8i(t76, t77);
                        gm_l34 = t78;
                        uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l34))[4] != 0);
                        if (!t79) {
                            goto gm_lb7;
                        }
                        gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l34));
                        gm_l7 = t80;
                        {
                            {
                                {
                                    void * t81 = gm_l0;
                                    void * t82 = (void *)((uint8_t *)&F.l6);
                                    gm_f_try_untyped_8j8up35((void *)&gm_l35, (void *)NULL, cx, NULL, t81, t82);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l35))[112] != 0);
                                if (!t83) {
                                    goto gm_lb9;
                                }
                                {
                                    memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l35), 112);
                                }
                                {
                                    {
                                        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l8) + 0));
                                        uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
                                        if (!t85) {
                                            goto gm_lb11;
                                        }
                                        memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l8) + 8), 104);
                                        {
                                            {
                                                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                                                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)3ULL));
                                                if (!t87) {
                                                    goto gm_lb13;
                                                }
                                                gm_l36 = ((uint8_t)1);
                                                goto gm_lb12;
                                            }
gm_lb13:;
                                            {
                                                gm_l36 = ((uint8_t)0);
                                                goto gm_lb12;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 10, 20);
                                        }
gm_lb12:;
                                        uint8_t t88 = gm_l36;
                                        if (t88) {
                                            void * t89 = gm_l0;
                                            gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 72));
                                            gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
                                            gm_tnpifv20irnph t92;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
                                            gm_f_format_t3u5vlm((void *)&gm_l37, (void *)NULL, cx, NULL, t92);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t93 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                                            if (!t93) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l37) + 8, gm_srch6h8rdicu443, 11, 38);
                                            gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l37) + 8));
                                            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                                            gm_b0_1 t96 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t89, t90, t95);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t97 = gm_l0;
                                            void * t98 = GM_LD(void *, ((uint8_t *)t97));
                                            gm_tl874t2atnlh3 t99 = gm_l4;
                                            void * t100 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t98, t99);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t100;
                                            goto gm_fret;
                                        }
                                        void * t101 = gm_l0;
                                        void * t102 = gm_l0;
                                        void * t103 = (void *)((uint8_t *)&F.l9);
                                        gm_tl874t2atnlh3 t104 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 72));
                                        void * t105 = gm_f_untyped_literal_pfu1ft4((void *)NULL, cx, NULL, t102, t103, t104);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t88rcucg1b7uk t106 = gm_l7;
                                        void * t107 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t101, t105, t106);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l10 = t107;
                                        void * t108 = gm_l10;
                                        gm_tl874t2atnlh3 t109 = gm_l4;
                                        GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t108) + 72), t109);
                                        void * t110 = gm_l10;
                                        F.ret = t110;
                                        goto gm_fret;
                                    }
gm_lb11:;
                                    void * t111 = gm_l0;
                                    void * t112 = GM_LD(void *, ((uint8_t *)t111));
                                    gm_tl874t2atnlh3 t113 = gm_l4;
                                    void * t114 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t114;
                                    goto gm_fret;
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        goto gm_lb6;
                    }
gm_lb7:;
                }
gm_lb6:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                void * t115 = gm_l1;
                uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                uint8_t t117 = (uint8_t)(t116 == ((uint8_t)23ULL));
                if (!t117) {
                    goto gm_lb16;
                }
                void * t118 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                gm_l11 = t118;
                memmove(((uint8_t *)&gm_l12), (((((uint8_t *)t115) + 8) + 8) + 8), 32);
                {
                    {
                        {
                            void * t119 = gm_l0;
                            void * t120 = gm_l11;
                            gm_f_effect_named_b8afdbp((void *)&gm_l38, (void *)NULL, cx, NULL, t119, t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t121 = (uint8_t)((((uint8_t *)&gm_l38))[32] != 0);
                        if (!t121) {
                            goto gm_lb18;
                        }
                        {
                            memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l38), 32);
                        }
                        {
                            void * t122 = gm_l0;
                            gm_b16_8 t123 = gm_l2;
                            gm_tl874t2atnlh3 t124 = gm_l4;
                            void * t125 = gm_f_perform_named_h7gr9vi((void *)NULL, cx, NULL, t122, &(*(gm_t716e5hdn64ba *)((uint8_t *)&gm_l13)), &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l12)), t123, t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t125;
                            goto gm_fret;
                        }
                    }
gm_lb18:;
                }
gm_lb17:;
                void * t126 = gm_l0;
                void * t127 = gm_l11;
                gm_tf5srh4mp4b3i t128 = gm_f_module_of_n0d5f6n((void *)NULL, cx, NULL, t126, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l40 = t128;
                {
                    {
                        uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l40))[8] != 0);
                        if (t129) {
                            goto gm_lb20;
                        }
                        gm_l39 = ((uint8_t)1);
                        goto gm_lb19;
                    }
gm_lb20:;
                    {
                        gm_l39 = ((uint8_t)0);
                        goto gm_lb19;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 23, 12);
                }
gm_lb19:;
                uint8_t t130 = gm_l39;
                if (t130) {
                    void * t131 = gm_l0;
                    void * t132 = gm_l11;
                    gm_b16_8 t133 = gm_l2;
                    gm_tl874t2atnlh3 t134 = gm_l4;
                    void * t135 = gm_f_method_call_hebo20o((void *)NULL, cx, NULL, t131, t132, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l12)), t133, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t135;
                    goto gm_fret;
                }
                goto gm_lb15;
            }
gm_lb16:;
        }
gm_lb15:;
        void * t136 = gm_l1;
        {
            {
                {
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t136) + 8) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)8ULL));
                    if (!t138) {
                        goto gm_lb23;
                    }
                    {
                        memmove(((uint8_t *)&gm_l14), ((((uint8_t *)t136) + 8) + 8), 32);
                    }
                    uint8_t t139 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                    if (t139) {
                        gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l3));
                        gm_l15 = t140;
                    } else {
                        void * t141 = gm_l0;
                        void * t142 = gm_l1;
                        gm_tl874t2atnlh3 t143 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t142) + 72));
                        gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                        gm_tnpifv20irnph t145;
                        GM_ST(gm_b16_8, ((uint8_t *)&t145 + 0), t144);
                        gm_f_format_bvitrsu((void *)&gm_l41, (void *)NULL, cx, NULL, t145);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t146 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (!t146) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l41) + 8, gm_srch6h8rdicu443, 28, 39);
                        gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                        gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&t147));
                        gm_b0_1 t149 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t141, t143, t148);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t150 = gm_l0;
                        void * t151 = GM_LD(void *, ((uint8_t *)t150));
                        gm_tl874t2atnlh3 t152 = gm_l4;
                        void * t153 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t151, t152);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t153;
                        goto gm_fret;
                    }
                    {
                        void * t154 = gm_l0;
                        void * t155 = gm_l0;
                        void * t156 = gm_l0;
                        void * t157 = (void *)(((uint8_t *)t156) + 96);
                        void * t158 = gm_l0;
                        void * t159 = GM_LD(void *, ((uint8_t *)t158));
                        gm_t88rcucg1b7uk t160 = gm_l15;
                        gm_t88rcucg1b7uk t161 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t157, t159, t160);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t162 = GM_CONV(gm_t88rcucg1b7uk, gm_f_strip_wrappers_e5thpib(t155, GM_CONV(gm_csguankko4lmhd, t161)));
                        gm_b16_8 t163 = gm_l2;
                        gm_th2lqbo77pvsc t164;
                        GM_ST(uint8_t, (uint8_t *)&t164 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t164 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t164 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t164), t163);
                        ((uint8_t *)&t164)[16] = 1;
                        gm_tl874t2atnlh3 t165 = gm_l4;
                        void * t166 = gm_f_construct_variant_o6is81c((void *)NULL, cx, NULL, t154, t162, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l14)), &t164, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t166;
                        goto gm_fret;
                    }
                }
gm_lb23:;
                {
                    uint8_t t167 = GM_LD(uint8_t, ((((uint8_t *)t136) + 8) + 0));
                    uint8_t t168 = (uint8_t)(t167 == ((uint8_t)23ULL));
                    if (!t168) {
                        goto gm_lb24;
                    }
                    void * t169 = GM_LD(void *, ((((uint8_t *)t136) + 8) + 8));
                    gm_l16 = t169;
                    memmove(((uint8_t *)&gm_l17), (((((uint8_t *)t136) + 8) + 8) + 8), 32);
                    {
                        {
                            void * t170 = gm_l0;
                            void * t171 = gm_l16;
                            gm_tf5srh4mp4b3i t172 = gm_f_module_of_n0d5f6n((void *)NULL, cx, NULL, t170, t171);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l42 = t172;
                            uint8_t t173 = (uint8_t)((((uint8_t *)&gm_l42))[8] != 0);
                            if (!t173) {
                                goto gm_lb26;
                            }
                            uint64_t t174 = GM_LD(uint64_t, ((uint8_t *)&gm_l42));
                            gm_l18 = t174;
                            void * t175 = gm_l0;
                            void * t176 = GM_LD(void *, ((uint8_t *)t175));
                            uint64_t t177 = gm_l18;
                            void * t178 = gm_l0;
                            uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)t178) + 8));
                            gm_tf5srh4mp4b3i t180 = gm_f_module_member_5fd2qm9((void *)NULL, cx, NULL, t176, t177, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l17)), t179);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l43 = t180;
                            uint8_t t181 = (uint8_t)((((uint8_t *)&gm_l43))[8] != 0);
                            if (t181) {
                                uint64_t t182 = GM_LD(uint64_t, ((uint8_t *)&gm_l43));
                                gm_l19 = t182;
                            } else {
                                void * t183 = gm_l0;
                                void * t184 = GM_LD(void *, ((uint8_t *)t183));
                                gm_tl874t2atnlh3 t185 = gm_l4;
                                void * t186 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t184, t185);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t186;
                                goto gm_fret;
                            }
                            void * t187 = gm_l0;
                            uint64_t t188 = gm_l19;
                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                            void * t190 = gm_l1;
                            gm_b16_8 t191 = gm_l2;
                            gm_tl874t2atnlh3 t192 = gm_l4;
                            void * t193 = gm_f_call_decl_sj6f05u((void *)NULL, cx, NULL, t187, t188, t189, t190, t191, t192);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t193;
                            goto gm_fret;
                        }
gm_lb26:;
                    }
gm_lb25:;
                    {
                        {
                            void * t194 = gm_l0;
                            void * t195 = gm_l16;
                            gm_tkn42u7na3t81 t196 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t194, t195);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l44 = t196;
                            uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l44))[4] != 0);
                            if (!t197) {
                                goto gm_lb28;
                            }
                            gm_t88rcucg1b7uk t198 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l44));
                            gm_l20 = t198;
                            {
                                void * t199 = gm_l0;
                                gm_t88rcucg1b7uk t200 = gm_l20;
                                gm_b16_8 t201 = gm_l2;
                                gm_th2lqbo77pvsc t202;
                                GM_ST(uint8_t, (uint8_t *)&t202 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t202 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t202 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t202), t201);
                                ((uint8_t *)&t202)[16] = 1;
                                gm_tl874t2atnlh3 t203 = gm_l4;
                                void * t204 = gm_f_construct_variant_o6is81c((void *)NULL, cx, NULL, t199, t200, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l17)), &t202, t203);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t204;
                                goto gm_fret;
                            }
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t205 = gm_l0;
                    gm_tl874t2atnlh3 t206 = gm_l4;
                    gm_b16_8 t207;
                    GM_ST(void *, (uint8_t *)&t207, (void *)(gm_sgnvdmoebn4i7));
                    GM_ST(uintptr_t, (uint8_t *)&t207 + 8, (uintptr_t)(15));
                    void * t208 = gm_f_unsupported_r3r7qdh((void *)NULL, cx, NULL, t205, t206, t207);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t208;
                    goto gm_fret;
                }
gm_lb24:;
            }
            {
                {
                    {
                        uint8_t t209 = GM_LD(uint8_t, ((((uint8_t *)t136) + 8) + 0));
                        uint8_t t210 = (uint8_t)(t209 == ((uint8_t)6ULL));
                        if (!t210) {
                            goto gm_lb29;
                        }
                        memmove(((uint8_t *)&gm_l21), ((((uint8_t *)t136) + 8) + 8), 32);
                        {
                            {
                                {
                                    void * t211 = gm_l0;
                                    gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                    gm_f_lookup_local_6f38t7p((void *)&gm_l45, t211, t212);
                                }
                                uint8_t t213 = (uint8_t)((((uint8_t *)&gm_l45))[112] != 0);
                                if (!t213) {
                                    goto gm_lb31;
                                }
                                {
                                    memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l45), 112);
                                }
                                {
                                    {
                                        uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 0));
                                        uint8_t t215 = (uint8_t)(t214 == ((uint8_t)3ULL));
                                        if (!t215) {
                                            goto gm_lb33;
                                        }
                                        uint32_t t216 = GM_LD(uint32_t, (((uint8_t *)&F.l22) + 8));
                                        gm_l23 = t216;
                                        uint32_t t217 = gm_l23;
                                        void * t218 = gm_l0;
                                        gm_b16_8 t219 = GM_LD(gm_b16_8, (((uint8_t *)t218) + 824));
                                        uint8_t t220 = 0;
                                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t219) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t219))) + i * 4, ((uint8_t *)&t217))) { t220 = 1; break; }
                                        uint8_t t221 = (uint8_t)(t220);
                                        if (t221) {
                                            void * t222 = gm_l0;
                                            gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                            gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l21) + 16));
                                            gm_b0_1 t225 = gm_f_recursive_without_ret_48l31rm((void *)NULL, cx, NULL, t222, t223, t224);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t226 = gm_l0;
                                            void * t227 = GM_LD(void *, ((uint8_t *)t226));
                                            gm_tl874t2atnlh3 t228 = gm_l4;
                                            void * t229 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t227, t228);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t229;
                                            goto gm_fret;
                                        }
                                        void * t230 = gm_l0;
                                        uint32_t t231 = gm_l23;
                                        gm_b16_8 t232 = gm_l2;
                                        gm_tl874t2atnlh3 t233 = gm_l4;
                                        void * t234 = gm_f_call_fn_2prsqv9((void *)NULL, cx, NULL, t230, t231, t232, t233);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t234;
                                        goto gm_fret;
                                    }
gm_lb33:;
                                }
gm_lb32:;
                                {
                                    {
                                        uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 0));
                                        uint8_t t236 = (uint8_t)(t235 == ((uint8_t)5ULL));
                                        if (!t236) {
                                            goto gm_lb35;
                                        }
                                        gm_t88rcucg1b7uk t237 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l22) + 8));
                                        gm_l24 = t237;
                                        void * t238 = gm_l0;
                                        void * t239 = GM_LD(void *, ((uint8_t *)t238));
                                        void * t240 = (void *)(((uint8_t *)t239) + 8);
                                        gm_t88rcucg1b7uk t241 = gm_l24;
                                        uint8_t t242 = gm_f_is_error_8k27gd1(t240, GM_CONV(gm_csguankko4lmhd, t241));
                                        if (t242) {
                                            void * t243 = gm_l0;
                                            void * t244 = GM_LD(void *, ((uint8_t *)t243));
                                            gm_tl874t2atnlh3 t245 = gm_l4;
                                            void * t246 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t244, t245);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t246;
                                            goto gm_fret;
                                        }
                                        void * t247 = gm_l0;
                                        gm_t88rcucg1b7uk t248 = gm_l24;
                                        gm_b16_8 t249 = gm_l2;
                                        gm_tl874t2atnlh3 t250 = gm_l4;
                                        void * t251 = gm_f_conversion_2qjq323((void *)NULL, cx, NULL, t247, t248, t249, t250);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t251;
                                        goto gm_fret;
                                    }
gm_lb35:;
                                }
gm_lb34:;
                                {
                                    uint8_t t252 = GM_LD(uint8_t, (((uint8_t *)&F.l22) + 0));
                                    uint8_t t253 = (uint8_t)((t252 == ((uint8_t)2ULL)));
                                    gm_ta6d02vm4prht t254 = GM_LD(gm_ta6d02vm4prht, ((uint8_t *)&F.l22));
                                    gm_ta6d02vm4prht t255;
                                    memset(&t255, 0, sizeof t255);
                                    GM_ST(uint8_t, ((uint8_t *)&t255 + 0), ((uint8_t)2ULL));
                                    if (t253) {
                                        void * t256 = gm_l0;
                                        void * t257 = gm_l1;
                                        gm_tl874t2atnlh3 t258 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t257) + 72));
                                        gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                        gm_tnpifv20irnph t260;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t260 + 0), t259);
                                        gm_f_format_q8r21un((void *)&gm_l46, (void *)NULL, cx, NULL, t260);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t261 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                                        if (!t261) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l46) + 8, gm_srch6h8rdicu443, 57, 43);
                                        gm_b16_8 t262 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                                        gm_b16_8 t263 = GM_LD(gm_b16_8, ((uint8_t *)&t262));
                                        gm_b0_1 t264 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t256, t258, t263);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t265 = gm_l0;
                                        void * t266 = GM_LD(void *, ((uint8_t *)t265));
                                        gm_tl874t2atnlh3 t267 = gm_l4;
                                        void * t268 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t266, t267);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t268;
                                        goto gm_fret;
                                    }
                                }
                                void * t269 = gm_l0;
                                void * t270 = gm_l0;
                                void * t271 = gm_l1;
                                gm_tkn42u7na3t81 t272;
                                memset(&t272, 0, sizeof t272);
                                void * t273 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t270, t271, t272);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t274 = gm_l2;
                                gm_tl874t2atnlh3 t275 = gm_l4;
                                void * t276 = gm_f_call_value_t2nv21i((void *)NULL, cx, NULL, t269, t273, t274, t275);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t276;
                                goto gm_fret;
                            }
gm_lb31:;
                        }
gm_lb30:;
                    }
                    {
                        void * t277 = gm_l0;
                        void * t278 = GM_LD(void *, ((uint8_t *)t277));
                        gm_b16_8 t279 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                        gm_tkn42u7na3t81 t280 = gm_f_type_param_3av4r8i(t278, t279);
                        gm_l48 = t280;
                        {
                            {
                                uint8_t t281 = (uint8_t)((((uint8_t *)&gm_l48))[4] != 0);
                                if (t281) {
                                    goto gm_lb37;
                                }
                                gm_l47 = ((uint8_t)0);
                                goto gm_lb36;
                            }
gm_lb37:;
                            {
                                gm_l47 = ((uint8_t)1);
                                goto gm_lb36;
                            }
gm_lb38:;
                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 62, 16);
                        }
gm_lb36:;
                        uint8_t t282 = gm_l47;
                        if (t282) {
                            gm_b16_8 t283 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                            gm_l25 = t283;
                            {
                                void * t284 = gm_l0;
                                void * t285 = gm_l1;
                                gm_tl874t2atnlh3 t286 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t285) + 72));
                                gm_b16_8 t287 = gm_l25;
                                gm_b16_8 t288 = gm_l25;
                                gm_b16_8 t289 = gm_l25;
                                gm_b16_8 t290 = gm_l25;
                                gm_t0uuhaljsf410 t291;
                                GM_ST(gm_b16_8, ((uint8_t *)&t291 + 0), t287);
                                GM_ST(gm_b16_8, ((uint8_t *)&t291 + 16), t288);
                                GM_ST(gm_b16_8, ((uint8_t *)&t291 + 32), t289);
                                GM_ST(gm_b16_8, ((uint8_t *)&t291 + 48), t290);
                                gm_f_format_9ijbt7j((void *)&gm_l49, (void *)NULL, cx, NULL, &t291);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t292 = (uint8_t)!((((uint8_t *)&gm_l49))[0] != 0);
                                if (!t292) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l49) + 8, gm_srch6h8rdicu443, 64, 39);
                                gm_b16_8 t293 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l49) + 8));
                                gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&t293));
                                gm_b0_1 t295 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t284, t286, t294);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t296 = gm_l0;
                            void * t297 = GM_LD(void *, ((uint8_t *)t296));
                            gm_tl874t2atnlh3 t298 = gm_l4;
                            void * t299 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t297, t298);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t299;
                            goto gm_fret;
                        }
                        {
                            {
                                void * t300 = gm_l0;
                                void * t301 = GM_LD(void *, ((uint8_t *)t300));
                                void * t302 = gm_l0;
                                uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)t302) + 8));
                                gm_b16_8 t304 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_tf5srh4mp4b3i t305 = gm_f_lookup_module_name_cukfp7t((void *)NULL, cx, NULL, t301, t303, t304);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l50 = t305;
                                uint8_t t306 = (uint8_t)((((uint8_t *)&gm_l50))[8] != 0);
                                if (!t306) {
                                    goto gm_lb40;
                                }
                                uint64_t t307 = GM_LD(uint64_t, ((uint8_t *)&gm_l50));
                                gm_l26 = t307;
                                void * t308 = gm_l0;
                                void * t309 = GM_LD(void *, ((uint8_t *)t308));
                                uint64_t t310 = gm_l26;
                                gm_tl874t2atnlh3 t311 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l21) + 16));
                                gm_b0_1 t312 = gm_f_check_deprecated_j3dq26t((void *)NULL, cx, NULL, t309, t310, t311);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t313 = gm_l0;
                                uint64_t t314 = gm_l26;
                                gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                void * t316 = gm_l1;
                                gm_b16_8 t317 = gm_l2;
                                gm_tl874t2atnlh3 t318 = gm_l4;
                                void * t319 = gm_f_call_decl_sj6f05u((void *)NULL, cx, NULL, t313, t314, t315, t316, t317, t318);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t319;
                                goto gm_fret;
                            }
gm_lb40:;
                        }
gm_lb39:;
                    }
                    {
                        {
                            {
                                gm_b16_8 t320 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_b16_8 t321;
                                GM_ST(void *, (uint8_t *)&t321, (void *)(gm_s2r7keqsravo0));
                                GM_ST(uintptr_t, (uint8_t *)&t321 + 8, (uintptr_t)(5));
                                uint8_t t322 = (gm_eq0iqiubfm7e(((uint8_t *)&t320), ((uint8_t *)&t321)));
                                if (!t322) {
                                    goto gm_lb42;
                                }
                                void * t323 = gm_l0;
                                gm_b16_8 t324 = gm_l2;
                                gm_tl874t2atnlh3 t325 = gm_l4;
                                void * t326 = gm_f_print_bhebp9d((void *)NULL, cx, NULL, t323, ((uint8_t)1), t324, t325);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t326;
                                goto gm_fret;
                            }
gm_lb42:;
                            {
                                gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_b16_8 t328;
                                GM_ST(void *, (uint8_t *)&t328, (void *)(gm_so4gnucc3fl4v));
                                GM_ST(uintptr_t, (uint8_t *)&t328 + 8, (uintptr_t)(6));
                                uint8_t t329 = (gm_eq0iqiubfm7e(((uint8_t *)&t327), ((uint8_t *)&t328)));
                                if (!t329) {
                                    goto gm_lb43;
                                }
                                void * t330 = gm_l0;
                                gm_b16_8 t331 = gm_l2;
                                gm_tl874t2atnlh3 t332 = gm_l4;
                                void * t333 = gm_f_print_bhebp9d((void *)NULL, cx, NULL, t330, ((uint8_t)0), t331, t332);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t333;
                                goto gm_fret;
                            }
gm_lb43:;
                            {
                                gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_b16_8 t335;
                                GM_ST(void *, (uint8_t *)&t335, (void *)(gm_sinmpfqtbo9in));
                                GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(4));
                                uint8_t t336 = (gm_eq0iqiubfm7e(((uint8_t *)&t334), ((uint8_t *)&t335)));
                                if (!t336) {
                                    goto gm_lb44;
                                }
                                void * t337 = gm_l0;
                                gm_b16_8 t338 = gm_l2;
                                gm_tl874t2atnlh3 t339 = gm_l4;
                                void * t340 = gm_f_trap_t21p26s((void *)NULL, cx, NULL, t337, t338, t339);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t340;
                                goto gm_fret;
                            }
gm_lb44:;
                            {
                                gm_b16_8 t341 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_b16_8 t342;
                                GM_ST(void *, (uint8_t *)&t342, (void *)(gm_s9ur7sj9r0g63));
                                GM_ST(uintptr_t, (uint8_t *)&t342 + 8, (uintptr_t)(6));
                                uint8_t t343 = (gm_eq0iqiubfm7e(((uint8_t *)&t341), ((uint8_t *)&t342)));
                                if (!t343) {
                                    goto gm_lb45;
                                }
                                void * t344 = gm_l0;
                                gm_b16_8 t345 = gm_l2;
                                gm_tl874t2atnlh3 t346 = gm_l4;
                                void * t347 = gm_f_assert__dllohqd((void *)NULL, cx, NULL, t344, t345, t346);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t347;
                                goto gm_fret;
                            }
gm_lb45:;
                            {
                                gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_b16_8 t349;
                                GM_ST(void *, (uint8_t *)&t349, (void *)(gm_s3231a310mran));
                                GM_ST(uintptr_t, (uint8_t *)&t349 + 8, (uintptr_t)(9));
                                uint8_t t350 = (gm_eq0iqiubfm7e(((uint8_t *)&t348), ((uint8_t *)&t349)));
                                if (!t350) {
                                    goto gm_lb46;
                                }
                                void * t351 = gm_l0;
                                gm_b16_8 t352 = gm_l2;
                                gm_tl874t2atnlh3 t353 = gm_l4;
                                void * t354 = gm_f_expect_eq_iu4ojmi((void *)NULL, cx, NULL, t351, t352, t353);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t354;
                                goto gm_fret;
                            }
gm_lb46:;
                            {
                                goto gm_lb41;
                            }
gm_lb47:;
                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 71, 13);
                        }
gm_lb41:;
                        {
                            {
                                void * t355 = gm_l0;
                                void * t356 = GM_LD(void *, ((uint8_t *)t355));
                                gm_b16_8 t357 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_tkn42u7na3t81 t358 = gm_f_builtin_type_64h714c((void *)NULL, cx, NULL, t356, t357);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l51 = t358;
                                uint8_t t359 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                                if (!t359) {
                                    goto gm_lb49;
                                }
                                gm_t88rcucg1b7uk t360 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l51));
                                gm_l27 = t360;
                                void * t361 = gm_l0;
                                gm_t88rcucg1b7uk t362 = gm_l27;
                                gm_b16_8 t363 = gm_l2;
                                gm_tl874t2atnlh3 t364 = gm_l4;
                                void * t365 = gm_f_conversion_2qjq323((void *)NULL, cx, NULL, t361, t362, t363, t364);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t365;
                                goto gm_fret;
                            }
gm_lb49:;
                        }
gm_lb48:;
                    }
                    {
                        {
                            {
                                gm_b16_8 t366 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                                gm_b16_8 t367;
                                GM_ST(void *, (uint8_t *)&t367, (void *)(gm_s4g2k7ups3ui6));
                                GM_ST(uintptr_t, (uint8_t *)&t367 + 8, (uintptr_t)(5));
                                uint8_t t368 = (gm_eq0iqiubfm7e(((uint8_t *)&t366), ((uint8_t *)&t367)));
                                if (!t368) {
                                    goto gm_lb51;
                                }
                                void * t369 = gm_l0;
                                void * t370 = GM_LD(void *, ((uint8_t *)t369));
                                uint8_t t371 = (uint8_t)(((((uint8_t *)t370) + 2084))[4] != 0);
                                if (!t371) {
                                    goto gm_lb51;
                                }
                                uint32_t t372 = GM_LD(uint32_t, (((uint8_t *)t370) + 2084));
                                gm_l28 = t372;
                                void * t373 = gm_l0;
                                uint32_t t374 = gm_l28;
                                gm_b16_8 t375 = gm_l2;
                                gm_tl874t2atnlh3 t376 = gm_l4;
                                void * t377 = gm_f_perform_op_1nih4r3((void *)NULL, cx, NULL, t373, t374, ((uint32_t)0ULL), t375, t376);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t377;
                                goto gm_fret;
                            }
gm_lb51:;
                        }
gm_lb50:;
                        void * t378 = gm_l0;
                        void * t379 = gm_l0;
                        void * t380 = gm_l1;
                        gm_tkn42u7na3t81 t381;
                        memset(&t381, 0, sizeof t381);
                        void * t382 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t379, t380, t381);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t383 = gm_l2;
                        gm_tl874t2atnlh3 t384 = gm_l4;
                        void * t385 = gm_f_call_value_t2nv21i((void *)NULL, cx, NULL, t378, t382, t383, t384);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t385;
                        goto gm_fret;
                    }
                }
gm_lb29:;
            }
            {
                {
                    uint8_t t386 = GM_LD(uint8_t, ((((uint8_t *)t136) + 8) + 0));
                    uint8_t t387 = (uint8_t)(t386 == ((uint8_t)20ULL));
                    if (!t387) {
                        goto gm_lb52;
                    }
                    {
                        {
                            void * t388 = gm_l0;
                            void * t389 = gm_l1;
                            gm_tkn42u7na3t81 t390 = gm_f_type_of_name_oqtujpn((void *)NULL, cx, NULL, t388, t389);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l52 = t390;
                            uint8_t t391 = (uint8_t)((((uint8_t *)&gm_l52))[4] != 0);
                            if (!t391) {
                                goto gm_lb54;
                            }
                            gm_t88rcucg1b7uk t392 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l52));
                            gm_l29 = t392;
                            void * t393 = gm_l0;
                            gm_t88rcucg1b7uk t394 = gm_l29;
                            gm_b16_8 t395 = gm_l2;
                            gm_tl874t2atnlh3 t396 = gm_l4;
                            void * t397 = gm_f_conversion_2qjq323((void *)NULL, cx, NULL, t393, t394, t395, t396);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t397;
                            goto gm_fret;
                        }
gm_lb54:;
                    }
gm_lb53:;
                    {
                        {
                            void * t398 = gm_l0;
                            void * t399 = GM_LD(void *, ((uint8_t *)t398));
                            void * t400 = gm_l0;
                            uint64_t t401 = GM_LD(uint64_t, (((uint8_t *)t400) + 8));
                            void * t402 = gm_l1;
                            uint8_t t403 = gm_f_looks_like_type_ho5qv1k((void *)NULL, cx, NULL, t399, t401, t402);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t403) {
                                goto gm_lb56;
                            }
                            void * t404 = gm_l0;
                            void * t405 = GM_LD(void *, ((uint8_t *)t404));
                            void * t406 = (void *)(((uint8_t *)t405) + 8);
                            void * t407 = gm_l0;
                            void * t408 = gm_l1;
                            gm_t88rcucg1b7uk t409 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t407, t408);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t410 = gm_f_is_error_8k27gd1(t406, GM_CONV(gm_csguankko4lmhd, t409));
                            if (!t410) {
                                goto gm_lb56;
                            }
                            void * t411 = gm_l0;
                            void * t412 = GM_LD(void *, ((uint8_t *)t411));
                            gm_tl874t2atnlh3 t413 = gm_l4;
                            void * t414 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t412, t413);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t414;
                            goto gm_fret;
                        }
gm_lb56:;
                    }
gm_lb55:;
                    void * t415 = gm_l0;
                    void * t416 = gm_l0;
                    void * t417 = gm_l1;
                    gm_tkn42u7na3t81 t418;
                    memset(&t418, 0, sizeof t418);
                    void * t419 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t416, t417, t418);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t420 = gm_l2;
                    gm_tl874t2atnlh3 t421 = gm_l4;
                    void * t422 = gm_f_call_value_t2nv21i((void *)NULL, cx, NULL, t415, t419, t420, t421);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t422;
                    goto gm_fret;
                }
gm_lb52:;
                {
                    uint8_t t423 = GM_LD(uint8_t, ((((uint8_t *)t136) + 8) + 0));
                    uint8_t t424 = (uint8_t)(t423 == ((uint8_t)10ULL));
                    if (!t424) {
                        goto gm_lb57;
                    }
                    gm_b16_8 t425 = GM_LD(gm_b16_8, ((((uint8_t *)t136) + 8) + 8));
                    gm_l30 = t425;
                    {
                        {
                            uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint8_t t427 = (t426 > ((uint64_t)0ULL));
                            if (!t427) {
                                goto gm_lb59;
                            }
                            void * t428 = gm_l0;
                            void * t429 = GM_LD(void *, ((uint8_t *)t428));
                            void * t430 = gm_l0;
                            uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)t430) + 8));
                            void * t432 = gm_l1;
                            uint8_t t433 = gm_f_looks_like_type_ho5qv1k((void *)NULL, cx, NULL, t429, t431, t432);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t433) {
                                goto gm_lb59;
                            }
                            void * t434 = gm_l0;
                            void * t435 = gm_l1;
                            gm_t88rcucg1b7uk t436 = gm_f_resolve_ty_uk6c1lp((void *)NULL, cx, NULL, t434, t435);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l31 = t436;
                            void * t437 = gm_l0;
                            void * t438 = GM_LD(void *, ((uint8_t *)t437));
                            void * t439 = (void *)(((uint8_t *)t438) + 8);
                            gm_t88rcucg1b7uk t440 = gm_l31;
                            uint8_t t441 = gm_f_is_error_8k27gd1(t439, GM_CONV(gm_csguankko4lmhd, t440));
                            if (t441) {
                                void * t442 = gm_l0;
                                void * t443 = GM_LD(void *, ((uint8_t *)t442));
                                gm_tl874t2atnlh3 t444 = gm_l4;
                                void * t445 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t443, t444);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t445;
                                goto gm_fret;
                            }
                            void * t446 = gm_l0;
                            gm_t88rcucg1b7uk t447 = gm_l31;
                            gm_b16_8 t448 = gm_l2;
                            gm_tl874t2atnlh3 t449 = gm_l4;
                            void * t450 = gm_f_conversion_2qjq323((void *)NULL, cx, NULL, t446, t447, t448, t449);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t450;
                            goto gm_fret;
                        }
gm_lb59:;
                    }
gm_lb58:;
                    void * t451 = gm_l0;
                    void * t452 = gm_l0;
                    void * t453 = gm_l1;
                    gm_tkn42u7na3t81 t454;
                    memset(&t454, 0, sizeof t454);
                    void * t455 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t452, t453, t454);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t456 = gm_l2;
                    gm_tl874t2atnlh3 t457 = gm_l4;
                    void * t458 = gm_f_call_value_t2nv21i((void *)NULL, cx, NULL, t451, t455, t456, t457);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t458;
                    goto gm_fret;
                }
gm_lb57:;
            }
            {
                {
                    void * t459 = gm_l0;
                    void * t460 = gm_l0;
                    void * t461 = gm_l1;
                    gm_tkn42u7na3t81 t462;
                    memset(&t462, 0, sizeof t462);
                    void * t463 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t460, t461, t462);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t464 = gm_l2;
                    gm_tl874t2atnlh3 t465 = gm_l4;
                    void * t466 = gm_f_call_value_t2nv21i((void *)NULL, cx, NULL, t459, t463, t464, t465);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t466;
                    goto gm_fret;
                }
gm_lb60:;
                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 25, 5);
            }
        }
gm_lb22:;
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
__attribute__((aligned(4))) void * gm_f_call_value_t2nv21i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_call_value_t2nv21i F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_t88rcucg1b7uk gm_l11; /* p */
    gm_t6j6smj7qoctu gm_l12; /* bound */
    void * gm_l13; /* callee */
    void * gm_l15; /* call */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_trcmmd12cefb1 gm_l18; /* st */
    GM_STACK_CHECK(&F, 1414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l19;
    gm_tabb710d9mq2e gm_l20;
    gm_tftb1odc739t5 gm_l21;
    gm_ttu09lij36f8c gm_l22;
    gm_tftb1odc739t5 gm_l23;
    void * t18 = gm_l0;
    void * t19 = (void *)(((uint8_t *)t18) + 96);
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = gm_l1;
    gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t22));
    gm_t88rcucg1b7uk t24 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t19, t21, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t24;
    {
        void * t25 = gm_l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        void * t27 = (void *)(((uint8_t *)t26) + 8);
        gm_t88rcucg1b7uk t28 = gm_l4;
        gm_f_kind_jcnt4hm((void *)&gm_l19, t27, GM_CONV(gm_csguankko4lmhd, t28));
    }
    {
        {
            {
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)16ULL));
                    if (!t30) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l19) + 8), 48);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)15ULL));
                    if (!t32) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l19) + 8), 48);
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            memmove(((uint8_t *)&F.l7), ((uint8_t *)&F.l5), 48);
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, ((uint8_t *)t33));
            void * t35 = (void *)(((uint8_t *)t34) + 8);
            gm_t88rcucg1b7uk t36 = gm_l4;
            uint8_t t37 = gm_f_is_error_8k27gd1(t35, GM_CONV(gm_csguankko4lmhd, t36));
            uint8_t t38 = (uint8_t)!t37;
            if (t38) {
                void * t39 = gm_l0;
                void * t40 = gm_l1;
                gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t40) + 72));
                void * t42 = gm_l0;
                gm_t88rcucg1b7uk t43 = gm_l4;
                gm_b16_8 t44 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t42, t43);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t45;
                GM_ST(gm_b16_8, ((uint8_t *)&t45 + 0), t44);
                gm_f_format_jaikcua((void *)&gm_l20, (void *)NULL, cx, NULL, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                if (!t46) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 8, gm_srch6h8rdicu443, 110, 60);
                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
                gm_b0_1 t49 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t39, t41, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t50 = gm_l0;
            void * t51 = GM_LD(void *, ((uint8_t *)t50));
            gm_tl874t2atnlh3 t52 = gm_l3;
            void * t53 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t53;
            goto gm_fret;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 107, 12);
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t54;
        gm_f_list_af74s0q((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t54;
    }
    gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_l9 = t55;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t56 = gm_l10;
            uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t58 = (t56 < t57);
            if (!t58) {
                goto gm_lb7;
            }
            {
                void * t59 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t61 = gm_l10;
                {
                    {
                        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t59) + (uintptr_t)t61 * 4));
                        gm_l11 = t62;
                        void * t63 = (void *)((uint8_t *)&F.l8);
                        gm_b16_8 t64;
                        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sfdbfrv46lihd));
                        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(1));
                        gm_t88rcucg1b7uk t65 = gm_l11;
                        gm_tl874t2atnlh3 t66 = gm_l3;
                        gm_t9805qtonbsag t67;
                        memset(&t67, 0, sizeof t67);
                        gm_t5v0c8ia6a5mo t68;
                        GM_ST(uint8_t, (uint8_t *)&t68 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t68 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t68 + 52, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t68 + 0), t64);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t68 + 16), t65);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t68 + 20), t66);
                        GM_ST(void *, ((uint8_t *)&t68 + 32), ((void *)0));
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t68 + 40), t67);
                        GM_ST(uint8_t, ((uint8_t *)&t68 + 48), ((uint8_t)0));
                        gm_tftb1odc739t5 t69 = gm_f_push_o8u01sh(t63, &t68);
                        gm_l21 = t69;
                        uint8_t t70 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (!t70) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 1, gm_srch6h8rdicu443, 115, 27);
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 115, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t71 = gm_l10;
            uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
            uint64_t t74 = r72;
            gm_l10 = t74;
        }
    }
gm_lb7:;
    {
        void * t75 = gm_l0;
        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
        void * t78 = gm_l0;
        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t78) + 8));
        gm_b16_8 t80 = gm_l2;
        gm_tl874t2atnlh3 t81 = gm_l3;
        gm_b16_8 t82;
        GM_ST(void *, (uint8_t *)&t82, (void *)(gm_sq0dqiq83b924));
        GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(8));
        gm_f_bind_args_dnih8ih((void *)&gm_l22, (void *)NULL, cx, NULL, t75, t77, t79, t80, t81, t82);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l22))[32] != 0);
    if (t83) {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l22), 32);
    } else {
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
    void * t88 = gm_l0;
    void * t89 = (void *)(((uint8_t *)&F.l7) + 24);
    gm_tl874t2atnlh3 t90 = gm_l3;
    gm_b0_1 t91 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t88, t89, t90);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t92 = gm_l1;
    gm_l13 = t92;
    {
        gm_trqfvmjtt4sij t93;
        gm_f_list_ir0h3tc_2((void *)&t93, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t93;
    }
    uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)&gm_l12) + 16) + 8));
    uint8_t t95 = (t94 > ((uint64_t)0ULL));
    if (t95) {
        void * t96 = gm_l0;
        void * t97 = gm_l1;
        void * t98 = (void *)((uint8_t *)&F.l14);
        void * t99 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t96, t97, t98);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t99;
    }
    {
        gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l7) + 16));
        void * t101 = gm_l13;
        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_tsth9qu1dv0g3 t103;
        GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t103 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t103 + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&t103 + 32, 0);
        GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t103 + 8), t101);
        gm_to76jli3bqddq t104;
        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t104 + 0), t103);
        GM_ST(gm_b16_8, ((uint8_t *)&t104 + 40), t102);
        gm_tl874t2atnlh3 t105 = gm_l3;
        gm_tmun1frmr8p8u t106;
        GM_ST(uint8_t, (uint8_t *)&t106 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t106 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t106 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)33ULL));
        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t106 + 8), t104);
        void * t107 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t100, &t106, t105);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t107;
    }
    uint64_t t108 = GM_LD(uint64_t, ((((uint8_t *)&gm_l12) + 16) + 8));
    uint8_t t109 = ((t108 == ((uint64_t)0ULL)));
    if (t109) {
        void * t110 = gm_l15;
        F.ret = t110;
        goto gm_fret;
    }
    gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 16));
    gm_l16 = t111;
    gm_l17 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t112 = gm_l17;
            uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint8_t t114 = (t112 < t113);
            if (!t114) {
                goto gm_lb12;
            }
            {
                void * t115 = GM_LD(void *, ((uint8_t *)&gm_l16));
                uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                uint64_t t117 = gm_l17;
                {
                    {
                        {
                            memmove(((uint8_t *)&gm_l18), (((uint8_t *)t115) + (uintptr_t)t117 * 32), 32);
                        }
                        {
                            void * t118 = (void *)((uint8_t *)&F.l14);
                            gm_tftb1odc739t5 t119 = gm_f_push_d6c76ud_2(t118, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l18)));
                            gm_l23 = t119;
                        }
                        uint8_t t120 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                        if (!t120) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 1, gm_srch6h8rdicu443, 123, 27);
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 123, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t121 = gm_l17;
            uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
            uint64_t t124 = r122;
            gm_l17 = t124;
        }
    }
gm_lb12:;
    void * t125 = gm_l15;
    gm_t88rcucg1b7uk t126 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t125));
    gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
    void * t128 = gm_l15;
    gm_tl874t2atnlh3 t129 = gm_l3;
    void * t130 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t126, t127, t128, t129);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t130;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_construct_optional_cffo1ol(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_construct_optional_cffo1ol F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l6; /* v */
    GM_STACK_CHECK(&F, 704u);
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
    gm_tabb710d9mq2e gm_l9;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t8 = (!(t7 == ((uint64_t)1ULL)));
    if (t8) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t9 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t10, gm_srch6h8rdicu443, 492, 29);
        {
            {
                uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
                if (!t12) {
                    goto gm_lb2;
                }
                gm_l8 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l8 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 492, 29);
        }
gm_lb1:;
        uint8_t t13 = gm_l8;
        gm_l7 = t13;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        void * t15 = gm_l0;
        gm_tl874t2atnlh3 t16 = gm_l4;
        void * t17 = gm_l0;
        gm_t88rcucg1b7uk t18 = gm_l1;
        gm_b16_8 t19 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t20;
        GM_ST(gm_b16_8, ((uint8_t *)&t20 + 0), t19);
        gm_f_format_mq9dnpb((void *)&gm_l9, (void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (!t21) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l9) + 8, gm_srch6h8rdicu443, 493, 24);
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
        gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
        gm_b0_1 t24 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t15, t16, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t25 = gm_l0;
        void * t26 = GM_LD(void *, ((uint8_t *)t25));
        gm_tl874t2atnlh3 t27 = gm_l4;
        void * t28 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t28;
        goto gm_fret;
    }
    {
        {
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t30, gm_srch6h8rdicu443, 496, 23);
                uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t29) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                uint8_t t32 = (uint8_t)(t31 == ((uint8_t)0ULL));
                if (!t32) {
                    goto gm_lb5;
                }
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t29) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 88);
            }
            {
                uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)&F.l5) + 8) + 0));
                uint8_t t34 = (uint8_t)((t33 == ((uint8_t)4ULL)));
                gm_tu7bkdkp87id4 t35 = GM_LD(gm_tu7bkdkp87id4, (((uint8_t *)&F.l5) + 8));
                gm_tu7bkdkp87id4 t36;
                memset(&t36, 0, sizeof t36);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)4ULL));
                if (t34) {
                    gm_t88rcucg1b7uk t37 = gm_l1;
                    gm_tl874t2atnlh3 t38 = gm_l4;
                    gm_tmun1frmr8p8u t39;
                    memset(&t39, 0, sizeof t39);
                    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)6ULL));
                    void * t40 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t37, &t39, t38);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t40;
                    goto gm_fret;
                }
            }
            void * t41 = gm_l0;
            void * t42 = gm_l0;
            void * t43 = (void *)((uint8_t *)&F.l5);
            gm_t88rcucg1b7uk t44 = gm_l2;
            gm_tkn42u7na3t81 t45;
            GM_ST(uint8_t, (uint8_t *)&t45 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t45 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t45), t44);
            ((uint8_t *)&t45)[4] = 1;
            void * t46 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t42, t43, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t88rcucg1b7uk t47 = gm_l2;
            void * t48 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t41, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t48;
            {
                gm_t88rcucg1b7uk t49 = gm_l1;
                void * t50 = gm_l6;
                gm_tmn7n0n9raou5 t51;
                GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)2ULL));
                gm_t8jsc4n9vp2ib t52;
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t52 + 0), t51);
                GM_ST(void *, ((uint8_t *)&t52 + 8), t50);
                gm_tl874t2atnlh3 t53 = gm_l4;
                gm_tmun1frmr8p8u t54;
                memset(&t54, 0, sizeof t54);
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)31ULL));
                GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t54 + 8), t52);
                void * t55 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t49, &t54, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t55;
                goto gm_fret;
            }
        }
gm_lb5:;
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, ((uint8_t *)t56));
        gm_tl874t2atnlh3 t58 = gm_l4;
        void * t59 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t57, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t59;
        goto gm_fret;
    }
gm_lb4:;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_conversion_2qjq323(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_conversion_2qjq323 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    uint32_t gm_l5; /* id */
    uint8_t gm_l7; /* one_positional */
    gm_b16_8 gm_l8; /* fields */
    gm_t08olq97rscn3 gm_l9; /* n */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    void * gm_l16; /* v */
    gm_b16_8 gm_l18; /* elems */
    gm_b16_8 gm_l19; /* names */
    uint64_t gm_l20; /* len */
    gm_t88rcucg1b7uk gm_l21; /* elem */
    gm_tnnjeerolos0a gm_l22; /* kind */
    gm_t88rcucg1b7uk gm_l23; /* index */
    gm_t88rcucg1b7uk gm_l24; /* inner */
    gm_t88rcucg1b7uk gm_l25; /* elem */
    gm_t88rcucg1b7uk gm_l27; /* u */
    void * gm_l28; /* v */
    void * gm_l31; /* c */
    void * gm_l32; /* v */
    gm_t88rcucg1b7uk gm_l33; /* vt */
    GM_STACK_CHECK(&F, 4099u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t53at80pfdus3 gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_tabb710d9mq2e gm_l41;
    uint8_t gm_l42;
    gm_tabb710d9mq2e gm_l43;
    gm_tftb1odc739t5 gm_l44;
    gm_t53at80pfdus3 gm_l45;
    uint8_t gm_l46;
    uint8_t gm_l47;
    gm_tabb710d9mq2e gm_l48;
    gm_tkn42u7na3t81 gm_l49;
    uint8_t gm_l50;
    gm_taari1s0m51a7 gm_l51;
    gm_tftb1odc739t5 gm_l52;
    uint8_t gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    uint8_t gm_l56;
    uint8_t gm_l57;
    gm_t53at80pfdus3 gm_l58;
    gm_tjvtk3opk6qek gm_l59;
    uint8_t gm_l60;
    gm_tkn42u7na3t81 gm_l61;
    uint8_t gm_l62;
    gm_taari1s0m51a7 gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    gm_t53at80pfdus3 gm_l67;
    uint8_t gm_l68;
    gm_t9qkh0rsooc8d gm_l69;
    uint8_t gm_l70;
    gm_tftb1odc739t5 gm_l71;
    gm_tabb710d9mq2e gm_l72;
    uint8_t gm_l73;
    gm_th2lqbo77pvsc gm_l74;
    gm_tftb1odc739t5 gm_l75;
    {
        void * t81 = gm_l0;
        void * t82 = GM_LD(void *, ((uint8_t *)t81));
        void * t83 = (void *)(((uint8_t *)t82) + 8);
        gm_l4 = t83;
        {
            {
                void * t84 = gm_l4;
                gm_t88rcucg1b7uk t85 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l34, t84, GM_CONV(gm_csguankko4lmhd, t85));
                uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                uint8_t t87 = (uint8_t)(t86 == ((uint8_t)17ULL));
                if (!t87) {
                    goto gm_lb2;
                }
                uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)&gm_l34) + 8));
                gm_l5 = t88;
                void * t89 = gm_l0;
                void * t90 = GM_LD(void *, ((uint8_t *)t89));
                void * t91 = GM_LD(void *, (((uint8_t *)t90) + 1088));
                uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)t90) + 1088) + 8));
                uint32_t t93 = gm_l5;
                if ((uintptr_t)t93 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t93, t92, gm_srch6h8rdicu443, 406, 15);
                {
                    {
                        uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t91) + (uintptr_t)t93 * 208) + 24) + 0));
                        uint8_t t95 = (uint8_t)(t94 == ((uint8_t)0ULL));
                        if (!t95) {
                            goto gm_lb4;
                        }
                        memmove(((uint8_t *)&F.l6), (((((uint8_t *)t91) + (uintptr_t)t93 * 208) + 24) + 8), 48);
                        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t97 = ((t96 == ((uint64_t)1ULL)));
                        if (t97) {
                            void * t98 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t99, gm_srch6h8rdicu443, 409, 53);
                            {
                                {
                                    uint8_t t100 = GM_LD(uint8_t, ((((uint8_t *)t98) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                                    uint8_t t101 = (uint8_t)(t100 == ((uint8_t)0ULL));
                                    if (!t101) {
                                        goto gm_lb6;
                                    }
                                    gm_l36 = ((uint8_t)1);
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    gm_l36 = ((uint8_t)0);
                                    goto gm_lb5;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 409, 53);
                            }
gm_lb5:;
                            uint8_t t102 = gm_l36;
                            gm_l35 = t102;
                        } else {
                            gm_l35 = ((uint8_t)0);
                        }
                        uint8_t t103 = gm_l35;
                        gm_l7 = t103;
                        uint8_t t104 = gm_l7;
                        if (t104) {
                            {
                                {
                                    uint8_t t105 = (uint8_t)(((((uint8_t *)&F.l6) + 40))[4] != 0);
                                    if (t105) {
                                        goto gm_lb9;
                                    }
                                    gm_l38 = ((uint8_t)0);
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    gm_l38 = ((uint8_t)1);
                                    goto gm_lb8;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 410, 44);
                            }
gm_lb8:;
                            uint8_t t106 = gm_l38;
                            gm_l37 = t106;
                        } else {
                            gm_l37 = ((uint8_t)0);
                        }
                        uint8_t t107 = gm_l37;
                        uint8_t t108 = (uint8_t)!t107;
                        if (t108) {
                            void * t109 = gm_l0;
                            gm_t88rcucg1b7uk t110 = gm_l1;
                            gm_b16_8 t111 = gm_l2;
                            gm_tl874t2atnlh3 t112 = gm_l3;
                            void * t113 = gm_f_construct_struct_ve6tb88((void *)NULL, cx, NULL, t109, t110, t111, t112);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t113;
                            goto gm_fret;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t114 = GM_LD(uint8_t, (((((uint8_t *)t91) + (uintptr_t)t93 * 208) + 24) + 0));
                        uint8_t t115 = (uint8_t)(t114 == ((uint8_t)2ULL));
                        if (!t115) {
                            goto gm_lb11;
                        }
                        gm_b16_8 t116 = GM_LD(gm_b16_8, (((((uint8_t *)t91) + (uintptr_t)t93 * 208) + 24) + 8));
                        gm_l8 = t116;
                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint8_t t118 = (!(t117 == ((uint64_t)1ULL)));
                        if (t118) {
                            gm_l39 = ((uint8_t)1);
                        } else {
                            void * t119 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t120)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t120, gm_srch6h8rdicu443, 414, 41);
                            {
                                {
                                    uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t119) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)1ULL));
                                    if (!t122) {
                                        goto gm_lb13;
                                    }
                                    gm_l40 = ((uint8_t)0);
                                    goto gm_lb12;
                                }
gm_lb13:;
                                {
                                    gm_l40 = ((uint8_t)1);
                                    goto gm_lb12;
                                }
gm_lb14:;
                                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 414, 41);
                            }
gm_lb12:;
                            uint8_t t123 = gm_l40;
                            gm_l39 = t123;
                        }
                        uint8_t t124 = gm_l39;
                        if (t124) {
                            void * t125 = gm_l0;
                            gm_tl874t2atnlh3 t126 = gm_l3;
                            void * t127 = gm_l0;
                            gm_t88rcucg1b7uk t128 = gm_l1;
                            gm_b16_8 t129 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t127, t128);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t130;
                            GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t129);
                            gm_f_format_cqv4884((void *)&gm_l41, (void *)NULL, cx, NULL, t130);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t131 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                            if (!t131) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l41) + 8, gm_srch6h8rdicu443, 415, 36);
                            gm_b16_8 t132 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                            gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&t132));
                            gm_b0_1 t134 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t125, t126, t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t135 = gm_l0;
                            void * t136 = GM_LD(void *, ((uint8_t *)t135));
                            gm_tl874t2atnlh3 t137 = gm_l3;
                            void * t138 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t136, t137);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t138;
                            goto gm_fret;
                        }
                        {
                            {
                                {
                                    void * t139 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t140, gm_srch6h8rdicu443, 418, 33);
                                    uint8_t t141 = GM_LD(uint8_t, ((((uint8_t *)t139) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                                    uint8_t t142 = (uint8_t)(t141 == ((uint8_t)1ULL));
                                    if (!t142) {
                                        goto gm_lb16;
                                    }
                                    memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t139) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 32);
                                    memmove(((uint8_t *)&F.l10), (((((uint8_t *)t139) + (uintptr_t)((uint64_t)0ULL) * 144) + 8) + 32), 88);
                                }
                                {
                                    memset(&F.l11, 0, sizeof F.l11);
                                }
                                gm_b16_8 t143 = gm_l8;
                                gm_l12 = t143;
                                gm_l13 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t144 = gm_l13;
                                        uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                        uint8_t t146 = (t144 < t145);
                                        if (!t146) {
                                            goto gm_lb17;
                                        }
                                        {
                                            void * t147 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                            uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint64_t t149 = gm_l13;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l14), (((uint8_t *)t147) + (uintptr_t)t149 * 40), 40);
                                                    {
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t150 = (uint8_t)((((uint8_t *)&F.l11))[40] != 0);
                                                                    if (t150) {
                                                                        goto gm_lb25;
                                                                    }
                                                                    gm_l42 = ((uint8_t)1);
                                                                    goto gm_lb24;
                                                                }
gm_lb25:;
                                                                {
                                                                    gm_l42 = ((uint8_t)0);
                                                                    goto gm_lb24;
                                                                }
gm_lb26:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 421, 24);
                                                            }
gm_lb24:;
                                                            uint8_t t151 = gm_l42;
                                                            if (!t151) {
                                                                goto gm_lb23;
                                                            }
                                                            gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                                            gm_b16_8 t153 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                                                            uint8_t t154 = (gm_eq0iqiubfm7e(((uint8_t *)&t152), ((uint8_t *)&t153)));
                                                            if (!t154) {
                                                                goto gm_lb23;
                                                            }
                                                            {
                                                                gm_t0mglksrkfa5e t155 = GM_LD(gm_t0mglksrkfa5e, ((uint8_t *)&F.l14));
                                                                GM_ST(uint8_t, (uint8_t *)&F.l11 + 41, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&F.l11 + 42, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&F.l11 + 44, 0);
                                                                GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&F.l11), t155);
                                                                ((uint8_t *)&F.l11)[40] = 1;
                                                            }
                                                            goto gm_lb22;
                                                        }
gm_lb23:;
                                                    }
gm_lb22:;
                                                    goto gm_lb20;
                                                }
gm_lb21:;
                                                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 420, 17);
                                            }
gm_lb20:;
                                        }
gm_lb19:;
                                        uint64_t t156 = gm_l13;
                                        uint64_t r157; bool o158 = __builtin_add_overflow(t156, ((uint64_t)1ULL), &r157);
                                        uint64_t t159 = r157;
                                        gm_l13 = t159;
                                    }
                                }
gm_lb17:;
                                uint8_t t160 = (uint8_t)((((uint8_t *)&F.l11))[40] != 0);
                                if (t160) {
                                    memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l11), 40);
                                } else {
                                    {
                                        void * t161 = gm_l0;
                                        gm_tl874t2atnlh3 t162 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 16));
                                        void * t163 = gm_l0;
                                        gm_t88rcucg1b7uk t164 = gm_l1;
                                        gm_b16_8 t165 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t163, t164);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
                                        gm_t6j6smj7qoctu t167;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t165);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t167 + 16), t166);
                                        gm_f_format_lc07prd((void *)&gm_l43, (void *)NULL, cx, NULL, &t167);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t168 = (uint8_t)!((((uint8_t *)&gm_l43))[0] != 0);
                                        if (!t168) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l43) + 8, gm_srch6h8rdicu443, 424, 38);
                                        gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l43) + 8));
                                        gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                                        gm_b0_1 t171 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t161, t162, t170);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t172 = gm_l0;
                                    void * t173 = GM_LD(void *, ((uint8_t *)t172));
                                    gm_tl874t2atnlh3 t174 = gm_l3;
                                    void * t175 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t173, t174);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t175;
                                    goto gm_fret;
                                }
                                void * t176 = gm_l0;
                                void * t177 = gm_l0;
                                void * t178 = (void *)((uint8_t *)&F.l10);
                                gm_t88rcucg1b7uk t179 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l15) + 16));
                                gm_tkn42u7na3t81 t180;
                                GM_ST(uint8_t, (uint8_t *)&t180 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t180 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t180), t179);
                                ((uint8_t *)&t180)[4] = 1;
                                void * t181 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t177, t178, t180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t88rcucg1b7uk t182 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l15) + 16));
                                void * t183 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t176, t181, t182);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l16 = t183;
                                {
                                    gm_trqfvmjtt4sij t184;
                                    gm_f_list_vp1djv1_2((void *)&t184, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l17 = t184;
                                }
                                {
                                    void * t185 = (void *)((uint8_t *)&F.l17);
                                    void * t186 = gm_l16;
                                    gm_tftb1odc739t5 t187 = gm_f_push_d943vgp_2(t185, &(*(gm_th7vjdre624ls *)((uint8_t *)t186)));
                                    gm_l44 = t187;
                                }
                                uint8_t t188 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                                if (!t188) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l44) + 1, gm_srch6h8rdicu443, 429, 17);
                                {
                                    gm_t88rcucg1b7uk t189 = gm_l1;
                                    gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                    gm_tl874t2atnlh3 t191 = gm_l3;
                                    gm_tmun1frmr8p8u t192;
                                    memset(&t192, 0, sizeof t192);
                                    GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)34ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t192 + 8), t190);
                                    void * t193 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t189, &t192, t191);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t193;
                                    goto gm_fret;
                                }
                            }
gm_lb16:;
                            void * t194 = gm_l0;
                            void * t195 = GM_LD(void *, ((uint8_t *)t194));
                            gm_tl874t2atnlh3 t196 = gm_l3;
                            void * t197 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t195, t196);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t197;
                            goto gm_fret;
                        }
gm_lb15:;
                    }
gm_lb11:;
                    {
                        goto gm_lb3;
                    }
gm_lb27:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 406, 9);
                }
gm_lb3:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        void * t198 = gm_l4;
        gm_t88rcucg1b7uk t199 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l45, t198, GM_CONV(gm_csguankko4lmhd, t199));
        {
            {
                uint8_t t200 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                uint8_t t201 = (uint8_t)(t200 == ((uint8_t)12ULL));
                if (!t201) {
                    goto gm_lb29;
                }
                gm_b16_8 t202 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l45) + 8));
                gm_l18 = t202;
                gm_b16_8 t203 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l45) + 8) + 16));
                gm_l19 = t203;
                void * t204 = gm_l0;
                gm_t88rcucg1b7uk t205 = gm_l1;
                gm_b16_8 t206 = gm_l18;
                gm_b16_8 t207 = gm_l19;
                gm_b16_8 t208 = gm_l2;
                gm_tl874t2atnlh3 t209 = gm_l3;
                void * t210 = gm_f_construct_tuple_6ee5ejf((void *)NULL, cx, NULL, t204, t205, t206, t207, t208, t209);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t210;
                goto gm_fret;
            }
gm_lb29:;
            {
                uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                uint8_t t212 = (uint8_t)(t211 == ((uint8_t)11ULL));
                if (!t212) {
                    goto gm_lb30;
                }
                uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                gm_l20 = t213;
                gm_t88rcucg1b7uk t214 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 8));
                gm_l21 = t214;
                gm_tnnjeerolos0a t215 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l45) + 8) + 12));
                gm_l22 = t215;
                {
                    {
                        uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                        uint8_t t217 = (uint8_t)(t216 == ((uint8_t)1ULL));
                        if (!t217) {
                            goto gm_lb32;
                        }
                        gm_t88rcucg1b7uk t218 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l22) + 4));
                        gm_l23 = t218;
                        void * t219 = gm_l0;
                        gm_t88rcucg1b7uk t220 = gm_l1;
                        gm_t88rcucg1b7uk t221 = gm_l23;
                        gm_t88rcucg1b7uk t222 = gm_l21;
                        gm_b16_8 t223 = gm_l2;
                        gm_tl874t2atnlh3 t224 = gm_l3;
                        void * t225 = gm_f_construct_enum_array_d7cisuu((void *)NULL, cx, NULL, t219, t220, t221, t222, t223, t224);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t225;
                        goto gm_fret;
                    }
gm_lb32:;
                }
gm_lb31:;
                void * t226 = gm_l0;
                gm_t88rcucg1b7uk t227 = gm_l1;
                gm_tkn42u7na3t81 t228;
                GM_ST(uint8_t, (uint8_t *)&t228 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t228 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t228), t227);
                ((uint8_t *)&t228)[4] = 1;
                uint64_t t229 = gm_l20;
                gm_tf5srh4mp4b3i t230;
                GM_ST(uint8_t, (uint8_t *)&t230 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t230 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t230 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t230), t229);
                ((uint8_t *)&t230)[8] = 1;
                gm_t88rcucg1b7uk t231 = gm_l21;
                gm_b16_8 t232 = gm_l2;
                gm_tl874t2atnlh3 t233 = gm_l3;
                void * t234 = gm_f_construct_array_qkofm98((void *)NULL, cx, NULL, t226, t228, t230, t231, t232, t233);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t234;
                goto gm_fret;
            }
gm_lb30:;
            {
                uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                uint8_t t236 = (uint8_t)(t235 == ((uint8_t)13ULL));
                if (!t236) {
                    goto gm_lb33;
                }
                gm_t88rcucg1b7uk t237 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l45) + 8));
                gm_l24 = t237;
                void * t238 = gm_l0;
                gm_t88rcucg1b7uk t239 = gm_l1;
                gm_t88rcucg1b7uk t240 = gm_l24;
                gm_b16_8 t241 = gm_l2;
                gm_tl874t2atnlh3 t242 = gm_l3;
                void * t243 = gm_f_construct_optional_cffo1ol((void *)NULL, cx, NULL, t238, t239, t240, t241, t242);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t243;
                goto gm_fret;
            }
gm_lb33:;
            {
                uint8_t t244 = GM_LD(uint8_t, (((uint8_t *)&gm_l45) + 0));
                uint8_t t245 = (uint8_t)(t244 == ((uint8_t)20ULL));
                if (!t245) {
                    goto gm_lb34;
                }
                gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l45) + 8) + 4));
                gm_l25 = t246;
                void * t247 = gm_l0;
                gm_t88rcucg1b7uk t248 = gm_l1;
                gm_t88rcucg1b7uk t249 = gm_l25;
                gm_b16_8 t250 = gm_l2;
                gm_tl874t2atnlh3 t251 = gm_l3;
                void * t252 = gm_f_construct_param_array_btk60nl((void *)NULL, cx, NULL, t247, t248, t249, t250, t251);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t252;
                goto gm_fret;
            }
gm_lb34:;
            {
                goto gm_lb28;
            }
gm_lb35:;
            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 435, 5);
        }
gm_lb28:;
    }
    {
        uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t254 = (!(t253 == ((uint64_t)1ULL)));
        if (t254) {
            gm_l46 = ((uint8_t)1);
        } else {
            void * t255 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t256)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t256, gm_srch6h8rdicu443, 445, 29);
            {
                {
                    uint8_t t257 = GM_LD(uint8_t, ((((uint8_t *)t255) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                    uint8_t t258 = (uint8_t)(t257 == ((uint8_t)0ULL));
                    if (!t258) {
                        goto gm_lb37;
                    }
                    gm_l47 = ((uint8_t)0);
                    goto gm_lb36;
                }
gm_lb37:;
                {
                    gm_l47 = ((uint8_t)1);
                    goto gm_lb36;
                }
gm_lb38:;
                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 445, 29);
            }
gm_lb36:;
            uint8_t t259 = gm_l47;
            gm_l46 = t259;
        }
        uint8_t t260 = gm_l46;
        if (t260) {
            void * t261 = gm_l0;
            gm_tl874t2atnlh3 t262 = gm_l3;
            void * t263 = gm_l0;
            gm_t88rcucg1b7uk t264 = gm_l1;
            gm_b16_8 t265 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t263, t264);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t266;
            GM_ST(gm_b16_8, ((uint8_t *)&t266 + 0), t265);
            gm_f_format_458q1b3((void *)&gm_l48, (void *)NULL, cx, NULL, t266);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t267 = (uint8_t)!((((uint8_t *)&gm_l48))[0] != 0);
            if (!t267) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l48) + 8, gm_srch6h8rdicu443, 446, 24);
            gm_b16_8 t268 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l48) + 8));
            gm_b16_8 t269 = GM_LD(gm_b16_8, ((uint8_t *)&t268));
            gm_b0_1 t270 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t261, t262, t269);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t271 = gm_l0;
            void * t272 = GM_LD(void *, ((uint8_t *)t271));
            gm_tl874t2atnlh3 t273 = gm_l3;
            void * t274 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t272, t273);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t274;
            goto gm_fret;
        }
        {
            {
                {
                    {
                        void * t275 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t276)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t276, gm_srch6h8rdicu443, 449, 23);
                        uint8_t t277 = GM_LD(uint8_t, ((((uint8_t *)t275) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                        uint8_t t278 = (uint8_t)(t277 == ((uint8_t)0ULL));
                        if (!t278) {
                            goto gm_lb40;
                        }
                        memmove(((uint8_t *)&F.l26), ((((uint8_t *)t275) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 88);
                        {
                            {
                                void * t279 = gm_l0;
                                void * t280 = GM_LD(void *, ((uint8_t *)t279));
                                gm_t88rcucg1b7uk t281 = gm_l1;
                                gm_tkn42u7na3t81 t282 = gm_f_bits_struct_ty_l1kjtap(t280, GM_CONV(gm_csguankko4lmhd, t281));
                                gm_l49 = t282;
                                uint8_t t283 = (uint8_t)((((uint8_t *)&gm_l49))[4] != 0);
                                if (!t283) {
                                    goto gm_lb42;
                                }
                                gm_t88rcucg1b7uk t284 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l49));
                                gm_l27 = t284;
                                void * t285 = gm_l0;
                                void * t286 = (void *)((uint8_t *)&F.l26);
                                gm_t88rcucg1b7uk t287 = gm_l27;
                                gm_tkn42u7na3t81 t288;
                                GM_ST(uint8_t, (uint8_t *)&t288 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t288 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t288), t287);
                                ((uint8_t *)&t288)[4] = 1;
                                void * t289 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t285, t286, t288);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l28 = t289;
                                void * t290 = gm_l0;
                                void * t291 = (void *)(((uint8_t *)t290) + 96);
                                void * t292 = gm_l4;
                                void * t293 = gm_l28;
                                gm_t88rcucg1b7uk t294 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t293));
                                gm_taari1s0m51a7 t295 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t291, t292, t294);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l51 = t295;
                                {
                                    {
                                        uint8_t t296 = (uint8_t)((((uint8_t *)&gm_l51))[1] != 0);
                                        if (t296) {
                                            goto gm_lb44;
                                        }
                                        gm_l50 = ((uint8_t)0);
                                        goto gm_lb43;
                                    }
gm_lb44:;
                                    {
                                        gm_l50 = ((uint8_t)1);
                                        goto gm_lb43;
                                    }
gm_lb45:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 453, 12);
                                }
gm_lb43:;
                                uint8_t t297 = gm_l50;
                                if (t297) {
                                    void * t298 = gm_l0;
                                    void * t299 = gm_l28;
                                    gm_t88rcucg1b7uk t300 = gm_l27;
                                    void * t301 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t298, t299, t300);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l28 = t301;
                                }
                                {
                                    void * t302 = gm_l0;
                                    void * t303 = (void *)(((uint8_t *)t302) + 304);
                                    void * t304 = gm_l28;
                                    gm_t88rcucg1b7uk t305 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t304));
                                    gm_t88rcucg1b7uk t306 = gm_l1;
                                    gm_tl874t2atnlh3 t307 = gm_l3;
                                    gm_thsh8t5u55gps t308;
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t308 + 0), t305);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t308 + 4), t306);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t308 + 8), t307);
                                    gm_tpm220j5qhjke t309;
                                    GM_ST(uint8_t, (uint8_t *)&t309 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t309 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t309 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t309 + 28, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t309 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t309 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t309 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_thsh8t5u55gps, ((uint8_t *)&t309 + 8), t308);
                                    gm_tftb1odc739t5 t310 = gm_f_push_7koe9lk(t303, &t309);
                                    gm_l52 = t310;
                                }
                                uint8_t t311 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                                if (!t311) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l52) + 1, gm_srch6h8rdicu443, 455, 9);
                                {
                                    gm_t88rcucg1b7uk t312 = gm_l1;
                                    void * t313 = gm_l28;
                                    gm_t8588ma2cr9d7 t314;
                                    GM_ST(uint8_t, (uint8_t *)&t314 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t314 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t314 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t314 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t314 + 0), ((uint8_t)0ULL));
                                    gm_b16_8 t315 = gm_f_one_expr_q6kn0hn((void *)NULL, cx, NULL, t313);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9q8lhljes74c t316;
                                    GM_ST(uint32_t, (uint8_t *)&t316 + 12, 0);
                                    GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t316 + 0), t314);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t316 + 16), t315);
                                    gm_tl874t2atnlh3 t317 = gm_l3;
                                    gm_tmun1frmr8p8u t318;
                                    GM_ST(uint8_t, (uint8_t *)&t318 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t318 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t318 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t318 + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t318 + 48, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t318 + 56, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t318 + 0), ((uint8_t)32ULL));
                                    GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t318 + 8), t316);
                                    void * t319 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t312, &t318, t317);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t319;
                                    goto gm_fret;
                                }
                            }
gm_lb42:;
                        }
gm_lb41:;
                    }
                    {
                        {
                            {
                                void * t320 = (void *)((uint8_t *)&F.l26);
                                uint8_t t321 = gm_f_is_literal_tree_om58rum(t320);
                                if (!t321) {
                                    goto gm_lb47;
                                }
                                {
                                    {
                                        uint8_t t322 = GM_LD(uint8_t, ((((uint8_t *)&F.l26) + 8) + 0));
                                        uint8_t t323 = (uint8_t)(t322 == ((uint8_t)0ULL));
                                        if (!t323) {
                                            goto gm_lb49;
                                        }
                                        gm_l54 = ((uint8_t)1);
                                        goto gm_lb48;
                                    }
gm_lb49:;
                                    {
                                        gm_l54 = ((uint8_t)0);
                                        goto gm_lb48;
                                    }
gm_lb50:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 460, 37);
                                }
gm_lb48:;
                                uint8_t t324 = gm_l54;
                                if (t324) {
                                    gm_l53 = ((uint8_t)1);
                                } else {
                                    {
                                        {
                                            uint8_t t325 = GM_LD(uint8_t, ((((uint8_t *)&F.l26) + 8) + 0));
                                            uint8_t t326 = (uint8_t)(t325 == ((uint8_t)1ULL));
                                            if (!t326) {
                                                goto gm_lb52;
                                            }
                                            gm_l55 = ((uint8_t)1);
                                            goto gm_lb51;
                                        }
gm_lb52:;
                                        {
                                            gm_l55 = ((uint8_t)0);
                                            goto gm_lb51;
                                        }
gm_lb53:;
                                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 460, 58);
                                    }
gm_lb51:;
                                    uint8_t t327 = gm_l55;
                                    gm_l53 = t327;
                                }
                                uint8_t t328 = gm_l53;
                                uint8_t t329 = (uint8_t)!t328;
                                if (!t329) {
                                    goto gm_lb47;
                                }
                                void * t330 = gm_l4;
                                gm_t88rcucg1b7uk t331 = gm_l1;
                                uint8_t t332 = gm_f_is_integer_8d4f9ek(t330, GM_CONV(gm_csguankko4lmhd, t331));
                                if (t332) {
                                    gm_l56 = ((uint8_t)1);
                                } else {
                                    void * t333 = gm_l4;
                                    gm_t88rcucg1b7uk t334 = gm_l1;
                                    gm_f_kind_jcnt4hm((void *)&gm_l58, t333, GM_CONV(gm_csguankko4lmhd, t334));
                                    {
                                        {
                                            uint8_t t335 = GM_LD(uint8_t, (((uint8_t *)&gm_l58) + 0));
                                            uint8_t t336 = (uint8_t)(t335 == ((uint8_t)3ULL));
                                            if (!t336) {
                                                goto gm_lb55;
                                            }
                                            gm_l57 = ((uint8_t)1);
                                            goto gm_lb54;
                                        }
gm_lb55:;
                                        {
                                            gm_l57 = ((uint8_t)0);
                                            goto gm_lb54;
                                        }
gm_lb56:;
                                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 460, 105);
                                    }
gm_lb54:;
                                    uint8_t t337 = gm_l57;
                                    gm_l56 = t337;
                                }
                                uint8_t t338 = gm_l56;
                                if (!t338) {
                                    goto gm_lb47;
                                }
                                {
                                    {
                                        {
                                            void * t339 = gm_l0;
                                            void * t340 = (void *)((uint8_t *)&F.l26);
                                            gm_f_try_untyped_8j8up35((void *)&gm_l59, (void *)NULL, cx, NULL, t339, t340);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t341 = (uint8_t)((((uint8_t *)&gm_l59))[112] != 0);
                                        if (!t341) {
                                            goto gm_lb58;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l29), ((uint8_t *)&gm_l59), 112);
                                        }
                                        uint8_t t342 = GM_LD(uint8_t, (((uint8_t *)&F.l29) + 0));
                                        uint8_t t343 = (uint8_t)(t342 == ((uint8_t)0ULL));
                                        if (!t343) {
                                            goto gm_lb58;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l30), (((uint8_t *)&F.l29) + 8), 104);
                                        }
                                        {
                                            {
                                                uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)&F.l30) + 0));
                                                uint8_t t345 = (uint8_t)(t344 == ((uint8_t)3ULL));
                                                if (!t345) {
                                                    goto gm_lb60;
                                                }
                                                gm_l60 = ((uint8_t)0);
                                                goto gm_lb59;
                                            }
gm_lb60:;
                                            {
                                                gm_l60 = ((uint8_t)1);
                                                goto gm_lb59;
                                            }
gm_lb61:;
                                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 461, 56);
                                        }
gm_lb59:;
                                        uint8_t t346 = gm_l60;
                                        if (!t346) {
                                            goto gm_lb58;
                                        }
                                        void * t347 = gm_l0;
                                        void * t348 = gm_l0;
                                        void * t349 = (void *)((uint8_t *)&F.l30);
                                        gm_tl874t2atnlh3 t350 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 72));
                                        void * t351 = gm_f_untyped_literal_pfu1ft4((void *)NULL, cx, NULL, t348, t349, t350);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t88rcucg1b7uk t352 = gm_l1;
                                        void * t353 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t347, t351, t352);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l31 = t353;
                                        void * t354 = gm_l31;
                                        gm_tl874t2atnlh3 t355 = gm_l3;
                                        GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t354) + 72), t355);
                                        void * t356 = gm_l31;
                                        F.ret = t356;
                                        goto gm_fret;
                                    }
gm_lb58:;
                                }
gm_lb57:;
                                goto gm_lb46;
                            }
gm_lb47:;
                        }
gm_lb46:;
                    }
                    {
                        void * t357 = gm_l0;
                        void * t358 = (void *)((uint8_t *)&F.l26);
                        void * t359 = (void *)((uint8_t *)&F.l26);
                        uint8_t t360 = gm_f_is_literal_tree_om58rum(t359);
                        if (t360) {
                            gm_t88rcucg1b7uk t361 = gm_l1;
                            gm_tkn42u7na3t81 t362;
                            GM_ST(uint8_t, (uint8_t *)&t362 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t362 + 6, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t362), t361);
                            ((uint8_t *)&t362)[4] = 1;
                            gm_l61 = t362;
                        } else {
                            gm_tkn42u7na3t81 t363;
                            memset(&t363, 0, sizeof t363);
                            gm_l61 = t363;
                        }
                        gm_tkn42u7na3t81 t364 = gm_l61;
                        void * t365 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t357, t358, t364);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l32 = t365;
                        {
                            {
                                void * t366 = gm_l0;
                                void * t367 = (void *)(((uint8_t *)t366) + 96);
                                void * t368 = gm_l4;
                                void * t369 = gm_l32;
                                gm_t88rcucg1b7uk t370 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t369));
                                gm_taari1s0m51a7 t371 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t367, t368, t370);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l63 = t371;
                                {
                                    {
                                        uint8_t t372 = (uint8_t)((((uint8_t *)&gm_l63))[1] != 0);
                                        if (t372) {
                                            goto gm_lb65;
                                        }
                                        gm_l62 = ((uint8_t)0);
                                        goto gm_lb64;
                                    }
gm_lb65:;
                                    {
                                        gm_l62 = ((uint8_t)1);
                                        goto gm_lb64;
                                    }
gm_lb66:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 469, 8);
                                }
gm_lb64:;
                                uint8_t t373 = gm_l62;
                                if (!t373) {
                                    goto gm_lb63;
                                }
                                void * t374 = gm_l4;
                                gm_t88rcucg1b7uk t375 = gm_l1;
                                uint8_t t376 = gm_f_is_integer_8d4f9ek(t374, GM_CONV(gm_csguankko4lmhd, t375));
                                if (t376) {
                                    gm_l64 = ((uint8_t)1);
                                } else {
                                    void * t377 = gm_l4;
                                    gm_t88rcucg1b7uk t378 = gm_l1;
                                    gm_f_kind_jcnt4hm((void *)&gm_l67, t377, GM_CONV(gm_csguankko4lmhd, t378));
                                    {
                                        {
                                            uint8_t t379 = GM_LD(uint8_t, (((uint8_t *)&gm_l67) + 0));
                                            uint8_t t380 = (uint8_t)(t379 == ((uint8_t)3ULL));
                                            if (!t380) {
                                                goto gm_lb68;
                                            }
                                            gm_l66 = ((uint8_t)1);
                                            goto gm_lb67;
                                        }
gm_lb68:;
                                        {
                                            gm_l66 = ((uint8_t)0);
                                            goto gm_lb67;
                                        }
gm_lb69:;
                                        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 469, 76);
                                    }
gm_lb67:;
                                    uint8_t t381 = gm_l66;
                                    if (t381) {
                                        void * t382 = gm_l32;
                                        uint8_t t383 = gm_f_tir_literal_oh960hv(t382);
                                        gm_l65 = t383;
                                    } else {
                                        gm_l65 = ((uint8_t)0);
                                    }
                                    uint8_t t384 = gm_l65;
                                    gm_l64 = t384;
                                }
                                uint8_t t385 = gm_l64;
                                if (!t385) {
                                    goto gm_lb63;
                                }
                                void * t386 = gm_l0;
                                void * t387 = (void *)(((uint8_t *)t386) + 96);
                                void * t388 = gm_l4;
                                void * t389 = gm_l32;
                                gm_t88rcucg1b7uk t390 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t389));
                                gm_t88rcucg1b7uk t391 = gm_l1;
                                gm_t9qkh0rsooc8d t392 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t387, t388, t390, t391);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l69 = t392;
                                {
                                    {
                                        uint8_t t393 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                                        if (t393) {
                                            goto gm_lb71;
                                        }
                                        gm_l68 = ((uint8_t)0);
                                        goto gm_lb70;
                                    }
gm_lb71:;
                                    {
                                        gm_l68 = ((uint8_t)1);
                                        goto gm_lb70;
                                    }
gm_lb72:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 470, 12);
                                }
gm_lb70:;
                                uint8_t t394 = gm_l68;
                                if (t394) {
                                    void * t395 = gm_l32;
                                    uint8_t t396 = gm_f_tir_literal_oh960hv(t395);
                                    uint8_t t397 = (uint8_t)!t396;
                                    if (t397) {
                                        void * t398 = gm_l0;
                                        void * t399 = (void *)(((uint8_t *)t398) + 96);
                                        void * t400 = gm_l4;
                                        void * t401 = gm_l32;
                                        gm_t88rcucg1b7uk t402 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t401));
                                        gm_tl874t2atnlh3 t403 = gm_l3;
                                        gm_f_note_fixed_by_ev84og7(t399, t400, GM_CONV(gm_csguankko4lmhd, t402), GM_CONV(gm_cseahvg8v7p0vs, t403));
                                    }
                                    void * t404 = gm_l32;
                                    F.ret = t404;
                                    goto gm_fret;
                                }
                                void * t405 = gm_l32;
                                uint8_t t406 = gm_f_tir_literal_oh960hv(t405);
                                uint8_t t407 = (uint8_t)!t406;
                                if (t407) {
                                    gm_l70 = ((uint8_t)1);
                                } else {
                                    void * t408 = gm_l0;
                                    void * t409 = (void *)(((uint8_t *)t408) + 96);
                                    void * t410 = gm_l4;
                                    void * t411 = gm_l32;
                                    gm_t88rcucg1b7uk t412 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t411));
                                    gm_taari1s0m51a7 t413 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t409, t410, t412);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t9qkh0rsooc8d t414;
                                    GM_ST(uint8_t, ((uint8_t *)&t414 + 0), ((uint8_t)1ULL));
                                    gm_taari1s0m51a7 t415;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t415), t414);
                                    ((uint8_t *)&t415)[1] = 1;
                                    uint8_t t416 = (!gm_eq5307j5k9ms(((uint8_t *)&t413), ((uint8_t *)&t415)));
                                    gm_l70 = t416;
                                }
                                uint8_t t417 = gm_l70;
                                if (t417) {
                                    {
                                        void * t418 = gm_l0;
                                        void * t419 = (void *)(((uint8_t *)t418) + 304);
                                        void * t420 = gm_l32;
                                        gm_t88rcucg1b7uk t421 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t420));
                                        gm_t88rcucg1b7uk t422 = gm_l1;
                                        gm_tl874t2atnlh3 t423 = gm_l3;
                                        gm_thsh8t5u55gps t424;
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t424 + 0), t421);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t424 + 4), t422);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t424 + 8), t423);
                                        gm_tpm220j5qhjke t425;
                                        GM_ST(uint8_t, (uint8_t *)&t425 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t425 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t425 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t425 + 28, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t425 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t425 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t425 + 0), ((uint8_t)1ULL));
                                        GM_ST(gm_thsh8t5u55gps, ((uint8_t *)&t425 + 8), t424);
                                        gm_tftb1odc739t5 t426 = gm_f_push_7koe9lk(t419, &t425);
                                        gm_l71 = t426;
                                    }
                                    uint8_t t427 = (uint8_t)!((((uint8_t *)&gm_l71))[0] != 0);
                                    if (!t427) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l71) + 1, gm_srch6h8rdicu443, 475, 13);
                                    {
                                        gm_t88rcucg1b7uk t428 = gm_l1;
                                        void * t429 = gm_l32;
                                        gm_t8588ma2cr9d7 t430;
                                        GM_ST(uint8_t, (uint8_t *)&t430 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t430 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t430 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t430 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t430 + 0), ((uint8_t)0ULL));
                                        gm_b16_8 t431 = gm_f_one_expr_q6kn0hn((void *)NULL, cx, NULL, t429);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t9q8lhljes74c t432;
                                        GM_ST(uint32_t, (uint8_t *)&t432 + 12, 0);
                                        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t432 + 0), t430);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t432 + 16), t431);
                                        gm_tl874t2atnlh3 t433 = gm_l3;
                                        gm_tmun1frmr8p8u t434;
                                        GM_ST(uint8_t, (uint8_t *)&t434 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t434 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t434 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t434 + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t434 + 48, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t434 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t434 + 0), ((uint8_t)32ULL));
                                        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t434 + 8), t432);
                                        void * t435 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t428, &t434, t433);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t435;
                                        goto gm_fret;
                                    }
                                }
                                void * t436 = gm_l0;
                                gm_tl874t2atnlh3 t437 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 72));
                                void * t438 = gm_l0;
                                gm_t88rcucg1b7uk t439 = gm_l1;
                                gm_b16_8 t440 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t438, t439);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t441;
                                GM_ST(gm_b16_8, ((uint8_t *)&t441 + 0), t440);
                                gm_f_format_i1v5tqv((void *)&gm_l72, (void *)NULL, cx, NULL, t441);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t442 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                                if (!t442) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l72) + 8, gm_srch6h8rdicu443, 478, 26);
                                gm_b16_8 t443 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l72) + 8));
                                gm_b16_8 t444 = GM_LD(gm_b16_8, ((uint8_t *)&t443));
                                gm_b0_1 t445 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t436, t437, t444);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t446 = gm_l32;
                                F.ret = t446;
                                goto gm_fret;
                            }
gm_lb63:;
                        }
gm_lb62:;
                    }
                    {
                        void * t447 = gm_l0;
                        void * t448 = (void *)(((uint8_t *)t447) + 96);
                        void * t449 = gm_l0;
                        void * t450 = GM_LD(void *, ((uint8_t *)t449));
                        void * t451 = gm_l32;
                        gm_t88rcucg1b7uk t452 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t451));
                        gm_t88rcucg1b7uk t453 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t448, t450, t452);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l33 = t453;
                        {
                            {
                                void * t454 = gm_l4;
                                gm_t88rcucg1b7uk t455 = gm_l33;
                                uint8_t t456 = gm_f_has_infer_3o82a0b(t454, GM_CONV(gm_csguankko4lmhd, t455));
                                uint8_t t457 = (uint8_t)!t456;
                                if (!t457) {
                                    goto gm_lb74;
                                }
                                gm_t88rcucg1b7uk t458 = gm_l33;
                                gm_t88rcucg1b7uk t459 = gm_l1;
                                uint8_t t460 = (!gm_eq9m6mvtmgde(((uint8_t *)&t458), ((uint8_t *)&t459)));
                                if (!t460) {
                                    goto gm_lb74;
                                }
                                void * t461 = gm_l0;
                                gm_t88rcucg1b7uk t462 = gm_l33;
                                gm_t88rcucg1b7uk t463 = gm_l1;
                                gm_f_coercion_steps_ibqvhta((void *)&gm_l74, (void *)NULL, cx, NULL, t461, t462, t463);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t464 = (uint8_t)((((uint8_t *)&gm_l74))[16] != 0);
                                        if (t464) {
                                            goto gm_lb76;
                                        }
                                        gm_l73 = ((uint8_t)0);
                                        goto gm_lb75;
                                    }
gm_lb76:;
                                    {
                                        gm_l73 = ((uint8_t)1);
                                        goto gm_lb75;
                                    }
gm_lb77:;
                                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 483, 50);
                                }
gm_lb75:;
                                uint8_t t465 = gm_l73;
                                if (!t465) {
                                    goto gm_lb74;
                                }
                                void * t466 = gm_l0;
                                void * t467 = gm_l32;
                                gm_t88rcucg1b7uk t468 = gm_l1;
                                void * t469 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t466, t467, t468);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t469;
                                goto gm_fret;
                            }
gm_lb74:;
                        }
gm_lb73:;
                        {
                            {
                                void * t470 = gm_l4;
                                gm_t88rcucg1b7uk t471 = gm_l33;
                                uint8_t t472 = gm_f_has_infer_3o82a0b(t470, GM_CONV(gm_csguankko4lmhd, t471));
                                uint8_t t473 = (uint8_t)!t472;
                                if (!t473) {
                                    goto gm_lb79;
                                }
                                gm_t88rcucg1b7uk t474 = gm_l33;
                                gm_t88rcucg1b7uk t475 = gm_l1;
                                uint8_t t476 = (gm_eq9m6mvtmgde(((uint8_t *)&t474), ((uint8_t *)&t475)));
                                if (!t476) {
                                    goto gm_lb79;
                                }
                                void * t477 = gm_l4;
                                gm_t88rcucg1b7uk t478 = gm_l33;
                                uint8_t t479 = gm_f_is_error_8k27gd1(t477, GM_CONV(gm_csguankko4lmhd, t478));
                                uint8_t t480 = (uint8_t)!t479;
                                if (!t480) {
                                    goto gm_lb79;
                                }
                                gm_t88rcucg1b7uk t481 = gm_l1;
                                void * t482 = gm_l32;
                                gm_tmn7n0n9raou5 t483;
                                GM_ST(uint8_t, (uint8_t *)&t483 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t483 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t483 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t483 + 0), ((uint8_t)10ULL));
                                gm_t8jsc4n9vp2ib t484;
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t484 + 0), t483);
                                GM_ST(void *, ((uint8_t *)&t484 + 8), t482);
                                gm_tl874t2atnlh3 t485 = gm_l3;
                                gm_tmun1frmr8p8u t486;
                                memset(&t486, 0, sizeof t486);
                                GM_ST(uint8_t, ((uint8_t *)&t486 + 0), ((uint8_t)31ULL));
                                GM_ST(gm_t8jsc4n9vp2ib, ((uint8_t *)&t486 + 8), t484);
                                void * t487 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t481, &t486, t485);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t487;
                                goto gm_fret;
                            }
gm_lb79:;
                        }
gm_lb78:;
                    }
                    {
                        void * t488 = gm_l0;
                        void * t489 = (void *)(((uint8_t *)t488) + 304);
                        void * t490 = gm_l32;
                        gm_t88rcucg1b7uk t491 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t490));
                        gm_t88rcucg1b7uk t492 = gm_l1;
                        gm_tl874t2atnlh3 t493 = gm_l3;
                        gm_thsh8t5u55gps t494;
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t494 + 0), t491);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t494 + 4), t492);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t494 + 8), t493);
                        gm_tpm220j5qhjke t495;
                        GM_ST(uint8_t, (uint8_t *)&t495 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t495 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t495 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t495 + 28, 0);
                        GM_ST(uint64_t, (uint8_t *)&t495 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t495 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t495 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_thsh8t5u55gps, ((uint8_t *)&t495 + 8), t494);
                        gm_tftb1odc739t5 t496 = gm_f_push_7koe9lk(t489, &t495);
                        gm_l75 = t496;
                        uint8_t t497 = (uint8_t)!((((uint8_t *)&gm_l75))[0] != 0);
                        if (!t497) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l75) + 1, gm_srch6h8rdicu443, 486, 5);
                        gm_t88rcucg1b7uk t498 = gm_l1;
                        void * t499 = gm_l32;
                        gm_t8588ma2cr9d7 t500;
                        GM_ST(uint8_t, (uint8_t *)&t500 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t500 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t500 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t500 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t500 + 0), ((uint8_t)0ULL));
                        gm_b16_8 t501 = gm_f_one_expr_q6kn0hn((void *)NULL, cx, NULL, t499);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t9q8lhljes74c t502;
                        GM_ST(uint32_t, (uint8_t *)&t502 + 12, 0);
                        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t502 + 0), t500);
                        GM_ST(gm_b16_8, ((uint8_t *)&t502 + 16), t501);
                        gm_tl874t2atnlh3 t503 = gm_l3;
                        gm_tmun1frmr8p8u t504;
                        GM_ST(uint8_t, (uint8_t *)&t504 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t504 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t504 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t504 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t504 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t504 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t504 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_t9q8lhljes74c, ((uint8_t *)&t504 + 8), t502);
                        void * t505 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t498, &t504, t503);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t505;
                        goto gm_fret;
                    }
                }
gm_lb40:;
            }
            {
                void * t506 = gm_l0;
                void * t507 = GM_LD(void *, ((uint8_t *)t506));
                gm_tl874t2atnlh3 t508 = gm_l3;
                void * t509 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t507, t508);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t509;
                goto gm_fret;
            }
        }
gm_lb39:;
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
__attribute__((aligned(4))) void * gm_f_expect_eq_iu4ojmi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_expect_eq_iu4ojmi F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_tiilmfd16v3fc gm_l5; /* eref */
    void * gm_l6; /* tys */
    void * gm_l7; /* l0 */
    void * gm_l8; /* r0 */
    gm_t3mf58gv9kf3n gm_l9; /* eq */
    gm_t88rcucg1b7uk gm_l10; /* lt */
    gm_t88rcucg1b7uk gm_l11; /* rt */
    uint32_t gm_l12; /* x */
    uint32_t gm_l13; /* y */
    void * gm_l14; /* differ */
    gm_tnpifv20irnph gm_l16; /* set */
    void * gm_l20; /* write */
    void * gm_l21; /* msg */
    void * gm_l22; /* loc */
    void * gm_l24; /* stop */
    void * gm_l26; /* fail */
    void * gm_l28; /* check */
    GM_STACK_CHECK(&F, 3314u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    uint8_t gm_l33;
    gm_tqu3m2l3n8mnc gm_l34;
    gm_tftb1odc739t5 gm_l35;
    gm_tftb1odc739t5 gm_l36;
    gm_tftb1odc739t5 gm_l37;
    gm_tftb1odc739t5 gm_l38;
    gm_tftb1odc739t5 gm_l39;
    gm_tftb1odc739t5 gm_l40;
    gm_tftb1odc739t5 gm_l41;
    gm_tftb1odc739t5 gm_l42;
    gm_tq7s98ihonkju gm_l43;
    gm_tftb1odc739t5 gm_l44;
    gm_tftb1odc739t5 gm_l45;
    gm_tftb1odc739t5 gm_l46;
    gm_tftb1odc739t5 gm_l47;
    gm_tftb1odc739t5 gm_l48;
    gm_tftb1odc739t5 gm_l49;
    gm_tftb1odc739t5 gm_l50;
    {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = (!(t12 == ((uint64_t)2ULL)));
        if (t13) {
            gm_l31 = ((uint8_t)1);
        } else {
            void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srch6h8rdicu443, 563, 29);
            {
                {
                    uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)0ULL));
                    if (!t17) {
                        goto gm_lb2;
                    }
                    gm_l32 = ((uint8_t)0);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    gm_l32 = ((uint8_t)1);
                    goto gm_lb1;
                }
gm_lb3:;
                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 563, 29);
            }
gm_lb1:;
            uint8_t t18 = gm_l32;
            gm_l31 = t18;
        }
        uint8_t t19 = gm_l31;
        if (t19) {
            gm_l30 = ((uint8_t)1);
        } else {
            void * t20 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t21, gm_srch6h8rdicu443, 563, 67);
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t20) + (uintptr_t)((uint64_t)1ULL) * 144) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
                    if (!t23) {
                        goto gm_lb5;
                    }
                    gm_l33 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l33 = ((uint8_t)1);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 563, 67);
            }
gm_lb4:;
            uint8_t t24 = gm_l33;
            gm_l30 = t24;
        }
        uint8_t t25 = gm_l30;
        if (t25) {
            void * t26 = gm_l0;
            gm_tl874t2atnlh3 t27 = gm_l2;
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_scgahod5hue9b));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(55));
            gm_b0_1 t29 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t26, t27, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t30 = gm_l0;
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            gm_tl874t2atnlh3 t32 = gm_l2;
            void * t33 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t33;
            goto gm_fret;
        }
        {
            {
                {
                    {
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t35, gm_srch6h8rdicu443, 567, 23);
                        uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t34) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                        uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                        if (!t37) {
                            goto gm_lb8;
                        }
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t34) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 88);
                        {
                            {
                                {
                                    {
                                        void * t38 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t39, gm_srch6h8rdicu443, 568, 23);
                                        uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t38) + (uintptr_t)((uint64_t)1ULL) * 144) + 0));
                                        uint8_t t41 = (uint8_t)(t40 == ((uint8_t)0ULL));
                                        if (!t41) {
                                            goto gm_lb10;
                                        }
                                        memmove(((uint8_t *)&F.l4), ((((uint8_t *)t38) + (uintptr_t)((uint64_t)1ULL) * 144) + 8), 88);
                                        void * t42 = gm_l0;
                                        void * t43 = GM_LD(void *, ((uint8_t *)t42));
                                        gm_b16_8 t44;
                                        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_ss6g2koqn63bf));
                                        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(4));
                                        gm_f_prelude_effect_gilrmm5((void *)&gm_l34, (void *)NULL, cx, NULL, t43, t44);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l34))[24] != 0);
                                        if (t45) {
                                            memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l34), 24);
                                        } else {
                                            void * t46 = gm_l0;
                                            void * t47 = GM_LD(void *, ((uint8_t *)t46));
                                            gm_tl874t2atnlh3 t48 = gm_l2;
                                            void * t49 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t47, t48);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t49;
                                            goto gm_fret;
                                        }
                                        void * t50 = gm_l0;
                                        void * t51 = GM_LD(void *, ((uint8_t *)t50));
                                        void * t52 = (void *)(((uint8_t *)t51) + 8);
                                        gm_l6 = t52;
                                        void * t53 = gm_l0;
                                        void * t54 = (void *)((uint8_t *)&F.l3);
                                        gm_tkn42u7na3t81 t55;
                                        memset(&t55, 0, sizeof t55);
                                        void * t56 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t53, t54, t55);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l7 = t56;
                                        void * t57 = gm_l0;
                                        void * t58 = (void *)((uint8_t *)&F.l4);
                                        void * t59 = gm_l7;
                                        gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t59));
                                        gm_tkn42u7na3t81 t61;
                                        GM_ST(uint8_t, (uint8_t *)&t61 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t61 + 6, 0);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t61), t60);
                                        ((uint8_t *)&t61)[4] = 1;
                                        void * t62 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t57, t58, t61);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l8 = t62;
                                        void * t63 = gm_l0;
                                        void * t64 = gm_l7;
                                        void * t65 = gm_l8;
                                        gm_tl874t2atnlh3 t66 = gm_l2;
                                        gm_t3mf58gv9kf3n t67 = gm_f_equalize_ni1r5ra((void *)NULL, cx, NULL, t63, t64, t65, t66);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l9 = t67;
                                        void * t68 = gm_l0;
                                        void * t69 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t69));
                                        gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 72));
                                        gm_t88rcucg1b7uk t72 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t68, t70, t71);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l10 = t72;
                                        void * t73 = gm_l0;
                                        void * t74 = GM_LD(void *, (((uint8_t *)&gm_l9) + 8));
                                        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                                        gm_tl874t2atnlh3 t76 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 72));
                                        gm_t88rcucg1b7uk t77 = gm_f_settle_h9ikvs5((void *)NULL, cx, NULL, t73, t75, t76);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l11 = t77;
                                        void * t78 = gm_l0;
                                        gm_t88rcucg1b7uk t79 = gm_l10;
                                        gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 72));
                                        uint32_t t81 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t78, t79, t80);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l12 = t81;
                                        void * t82 = gm_l0;
                                        gm_t88rcucg1b7uk t83 = gm_l11;
                                        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l4) + 72));
                                        uint32_t t85 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t82, t83, t84);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l13 = t85;
                                    }
                                    {
                                        void * t86 = gm_l6;
                                        gm_t88rcucg1b7uk t87 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t86);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t88rcucg1b7uk t88 = gm_l10;
                                        uint32_t t89 = gm_l12;
                                        gm_tl874t2atnlh3 t90 = gm_l2;
                                        gm_tmun1frmr8p8u t91;
                                        memset(&t91, 0, sizeof t91);
                                        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)14ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t91 + 8), t89);
                                        void * t92 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t88, &t91, t90);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t88rcucg1b7uk t93 = gm_l11;
                                        uint32_t t94 = gm_l13;
                                        gm_tl874t2atnlh3 t95 = gm_l2;
                                        gm_tmun1frmr8p8u t96;
                                        memset(&t96, 0, sizeof t96);
                                        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)14ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t96 + 8), t94);
                                        void * t97 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t93, &t96, t95);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tlcl4u558l6p5 t98;
                                        GM_ST(uint8_t, (uint8_t *)&t98 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t98 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t98 + 20, 0);
                                        GM_ST(void *, ((uint8_t *)&t98 + 0), t92);
                                        GM_ST(void *, ((uint8_t *)&t98 + 8), t97);
                                        GM_ST(uint8_t, ((uint8_t *)&t98 + 16), ((uint8_t)1));
                                        gm_tl874t2atnlh3 t99 = gm_l2;
                                        gm_tmun1frmr8p8u t100;
                                        memset(&t100, 0, sizeof t100);
                                        GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)42ULL));
                                        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t100 + 8), t98);
                                        void * t101 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t87, &t100, t99);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l14 = t101;
                                        gm_trqfvmjtt4sij t102;
                                        gm_f_list_084fcd6((void *)&t102, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l15 = t102;
                                        void * t103 = (void *)((uint8_t *)&F.l15);
                                        gm_tftb1odc739t5 t104 = gm_f_push_d1r4h19(t103, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l5)));
                                        gm_l35 = t104;
                                        uint8_t t105 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                                        if (!t105) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l35) + 1, gm_srch6h8rdicu443, 580, 5);
                                        gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                        gm_tnpifv20irnph t108 = gm_f_effect_set_vtcpipr((void *)NULL, cx, NULL, t107);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l16 = t108;
                                        void * t109 = gm_l0;
                                        void * t110 = (void *)((uint8_t *)&gm_l16);
                                        gm_tl874t2atnlh3 t111 = gm_l2;
                                        gm_b0_1 t112 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t109, t110, t111);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_trqfvmjtt4sij t113;
                                        gm_f_list_epvducg((void *)&t113, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l17 = t113;
                                        void * t114 = (void *)((uint8_t *)&F.l17);
                                        gm_b16_8 t115;
                                        GM_ST(void *, (uint8_t *)&t115, (void *)(gm_s8vts15kskc6n));
                                        GM_ST(uintptr_t, (uint8_t *)&t115 + 8, (uintptr_t)(10));
                                        gm_tftb1odc739t5 t116 = gm_f_push_3ef746b(t114, t115);
                                        gm_l36 = t116;
                                        uint8_t t117 = (uint8_t)!((((uint8_t *)&gm_l36))[0] != 0);
                                        if (!t117) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l36) + 1, gm_srch6h8rdicu443, 585, 5);
                                        void * t118 = (void *)((uint8_t *)&F.l17);
                                        gm_b16_8 t119;
                                        GM_ST(void *, (uint8_t *)&t119, (void *)(gm_srgp1m0q2ut8m));
                                        GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(11));
                                        gm_tftb1odc739t5 t120 = gm_f_push_3ef746b(t118, t119);
                                        gm_l37 = t120;
                                        uint8_t t121 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                                        if (!t121) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l37) + 1, gm_srch6h8rdicu443, 586, 5);
                                        void * t122 = (void *)((uint8_t *)&F.l17);
                                        gm_b16_8 t123;
                                        GM_ST(void *, (uint8_t *)&t123, (void *)(gm_so514oj5nbhcu));
                                        GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(1));
                                        gm_tftb1odc739t5 t124 = gm_f_push_3ef746b(t122, t123);
                                        gm_l38 = t124;
                                        uint8_t t125 = (uint8_t)!((((uint8_t *)&gm_l38))[0] != 0);
                                        if (!t125) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l38) + 1, gm_srch6h8rdicu443, 587, 5);
                                        gm_trqfvmjtt4sij t126;
                                        gm_f_list_qtk22f3((void *)&t126, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l18 = t126;
                                        void * t127 = (void *)((uint8_t *)&F.l18);
                                        gm_t7g88i52rrtm5 t128;
                                        gm_f_default_spec_9ntjq2s((void *)&t128);
                                        gm_tftb1odc739t5 t129 = gm_f_push_nbmosph(t127, &t128);
                                        gm_l39 = t129;
                                        uint8_t t130 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                                        if (!t130) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l39) + 1, gm_srch6h8rdicu443, 589, 5);
                                        void * t131 = (void *)((uint8_t *)&F.l18);
                                        gm_t7g88i52rrtm5 t132;
                                        gm_f_default_spec_9ntjq2s((void *)&t132);
                                        gm_tftb1odc739t5 t133 = gm_f_push_nbmosph(t131, &t132);
                                        gm_l40 = t133;
                                    }
                                    {
                                        uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                                        if (!t134) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l40) + 1, gm_srch6h8rdicu443, 590, 5);
                                        gm_trqfvmjtt4sij t135;
                                        gm_f_list_vp1djv1_2((void *)&t135, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l19 = t135;
                                        void * t136 = (void *)((uint8_t *)&F.l19);
                                        gm_t88rcucg1b7uk t137 = gm_l11;
                                        uint32_t t138 = gm_l13;
                                        gm_tl874t2atnlh3 t139 = gm_l2;
                                        gm_tmun1frmr8p8u t140;
                                        memset(&t140, 0, sizeof t140);
                                        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)14ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t140 + 8), t138);
                                        void * t141 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t137, &t140, t139);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tftb1odc739t5 t142 = gm_f_push_d943vgp_2(t136, &(*(gm_th7vjdre624ls *)((uint8_t *)t141)));
                                        gm_l41 = t142;
                                        uint8_t t143 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                                        if (!t143) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l41) + 1, gm_srch6h8rdicu443, 592, 5);
                                        void * t144 = (void *)((uint8_t *)&F.l19);
                                        gm_t88rcucg1b7uk t145 = gm_l10;
                                        uint32_t t146 = gm_l12;
                                        gm_tl874t2atnlh3 t147 = gm_l2;
                                        gm_tmun1frmr8p8u t148;
                                        memset(&t148, 0, sizeof t148);
                                        GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)14ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t148 + 8), t146);
                                        void * t149 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t145, &t148, t147);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tftb1odc739t5 t150 = gm_f_push_d943vgp_2(t144, &(*(gm_th7vjdre624ls *)((uint8_t *)t149)));
                                        gm_l42 = t150;
                                        uint8_t t151 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                                        if (!t151) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l42) + 1, gm_srch6h8rdicu443, 593, 5);
                                        void * t152 = gm_l6;
                                        gm_t88rcucg1b7uk t153 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t152);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tiilmfd16v3fc t154 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l5));
                                        gm_t419mo45g7j0a t155;
                                        GM_ST(uint32_t, (uint8_t *)&t155 + 28, 0);
                                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t155 + 0), t154);
                                        GM_ST(uint32_t, ((uint8_t *)&t155 + 24), ((uint32_t)0ULL));
                                        gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                        gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&t156));
                                        gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                        gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&t158));
                                        gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                        gm_th1g69d7vpipg t161;
                                        GM_ST(uint8_t, (uint8_t *)&t161 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t161 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t161 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t161 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&t161 + 8), t155);
                                        gm_t150deeftog49 t162;
                                        GM_ST(gm_th1g69d7vpipg, ((uint8_t *)&t162 + 0), t161);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 40), t157);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 56), t159);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t162 + 72), t160);
                                        GM_ST(void *, ((uint8_t *)&t162 + 88), ((void *)0));
                                        gm_tq7s98ihonkju t163 = gm_f_new_2pnaa87((void *)NULL, cx, NULL, &t162, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq6v1s2hmvh)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l43 = t163;
                                        uint8_t t164 = (uint8_t)!((((uint8_t *)&gm_l43))[0] != 0);
                                        if (!t164) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l43) + 8, gm_srch6h8rdicu443, 594, 40);
                                        void * t165 = GM_LD(void *, (((uint8_t *)&gm_l43) + 8));
                                        gm_tl874t2atnlh3 t166 = gm_l2;
                                        gm_tmun1frmr8p8u t167;
                                        memset(&t167, 0, sizeof t167);
                                        GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)54ULL));
                                        GM_ST(void *, ((uint8_t *)&t167 + 8), t165);
                                        void * t168 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t153, &t167, t166);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l20 = t168;
                                        void * t169 = gm_l6;
                                        gm_t88rcucg1b7uk t170 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t169);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t171;
                                        GM_ST(void *, (uint8_t *)&t171, (void *)(gm_smadkict0htlf));
                                        GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(37));
                                        gm_tl874t2atnlh3 t172 = gm_l2;
                                        gm_tmun1frmr8p8u t173;
                                        memset(&t173, 0, sizeof t173);
                                        GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)4ULL));
                                        GM_ST(gm_b16_8, ((uint8_t *)&t173 + 8), t171);
                                        void * t174 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t170, &t173, t172);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l21 = t174;
                                        void * t175 = gm_l0;
                                        gm_tl874t2atnlh3 t176 = gm_l2;
                                        void * t177 = gm_f_source_location_nc1oola((void *)NULL, cx, NULL, t175, t176);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l22 = t177;
                                        gm_trqfvmjtt4sij t178;
                                        gm_f_list_vp1djv1_2((void *)&t178, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l23 = t178;
                                        void * t179 = (void *)((uint8_t *)&F.l23);
                                        void * t180 = gm_l21;
                                        gm_tftb1odc739t5 t181 = gm_f_push_d943vgp_2(t179, &(*(gm_th7vjdre624ls *)((uint8_t *)t180)));
                                        gm_l44 = t181;
                                    }
                                    {
                                        uint8_t t182 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                                        if (!t182) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l44) + 1, gm_srch6h8rdicu443, 598, 5);
                                        void * t183 = (void *)((uint8_t *)&F.l23);
                                        void * t184 = gm_l22;
                                        gm_tftb1odc739t5 t185 = gm_f_push_d943vgp_2(t183, &(*(gm_th7vjdre624ls *)((uint8_t *)t184)));
                                        gm_l45 = t185;
                                        uint8_t t186 = (uint8_t)!((((uint8_t *)&gm_l45))[0] != 0);
                                        if (!t186) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l45) + 1, gm_srch6h8rdicu443, 599, 5);
                                        void * t187 = gm_l6;
                                        gm_t88rcucg1b7uk t188 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t187);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tiilmfd16v3fc t189 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l5));
                                        gm_t419mo45g7j0a t190;
                                        GM_ST(uint32_t, (uint8_t *)&t190 + 28, 0);
                                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t190 + 0), t189);
                                        GM_ST(uint32_t, ((uint8_t *)&t190 + 24), ((uint32_t)1ULL));
                                        gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                                        gm_tsth9qu1dv0g3 t192;
                                        GM_ST(uint8_t, (uint8_t *)&t192 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t192 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t192 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)1ULL));
                                        GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&t192 + 8), t190);
                                        gm_to76jli3bqddq t193;
                                        GM_ST(gm_tsth9qu1dv0g3, ((uint8_t *)&t193 + 0), t192);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t193 + 40), t191);
                                        gm_tl874t2atnlh3 t194 = gm_l2;
                                        gm_tmun1frmr8p8u t195;
                                        GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)33ULL));
                                        GM_ST(gm_to76jli3bqddq, ((uint8_t *)&t195 + 8), t193);
                                        void * t196 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t188, &t195, t194);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l24 = t196;
                                        gm_trqfvmjtt4sij t197;
                                        gm_f_list_ir0h3tc_2((void *)&t197, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l25 = t197;
                                        void * t198 = (void *)((uint8_t *)&F.l25);
                                        void * t199 = gm_l20;
                                        gm_trcmmd12cefb1 t200;
                                        GM_ST(uint8_t, (uint8_t *)&t200 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t200 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t200 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t200 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t200 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t200 + 0), ((uint8_t)4ULL));
                                        GM_ST(void *, ((uint8_t *)&t200 + 8), t199);
                                        gm_tftb1odc739t5 t201 = gm_f_push_d6c76ud_2(t198, &t200);
                                        gm_l46 = t201;
                                        uint8_t t202 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                                        if (!t202) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l46) + 1, gm_srch6h8rdicu443, 602, 5);
                                        void * t203 = gm_l6;
                                        gm_t88rcucg1b7uk t204 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t203);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t205 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                        void * t206 = gm_l24;
                                        gm_tl874t2atnlh3 t207 = gm_l2;
                                        void * t208 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t204, t205, t206, t207);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l26 = t208;
                                        gm_trqfvmjtt4sij t209;
                                        gm_f_list_v5d1o9b_2((void *)&t209, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l27 = t209;
                                        void * t210 = (void *)((uint8_t *)&F.l27);
                                        void * t211 = gm_l14;
                                        gm_tlr9dp305htm7 t212;
                                        GM_ST(uint8_t, (uint8_t *)&t212 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t212 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t212 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t212 + 16, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t212 + 0), ((uint8_t)0ULL));
                                        GM_ST(void *, ((uint8_t *)&t212 + 8), t211);
                                        gm_tftb1odc739t5 t213 = gm_f_push_eb7kbhp_2(t210, &t212);
                                        gm_l47 = t213;
                                        uint8_t t214 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                                        if (!t214) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l47) + 1, gm_srch6h8rdicu443, 605, 5);
                                        void * t215 = gm_l6;
                                        gm_t88rcucg1b7uk t216 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t215);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t217 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                                        void * t218 = gm_l26;
                                        gm_trl2khmuphncd t219;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t219 + 0), t217);
                                        GM_ST(void *, ((uint8_t *)&t219 + 16), t218);
                                        GM_ST(void *, ((uint8_t *)&t219 + 24), ((void *)0));
                                        gm_tl874t2atnlh3 t220 = gm_l2;
                                        gm_tmun1frmr8p8u t221;
                                        GM_ST(uint8_t, (uint8_t *)&t221 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t221 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t221 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t221 + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t221 + 48, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t221 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t221 + 0), ((uint8_t)46ULL));
                                        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t221 + 8), t219);
                                        void * t222 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t216, &t221, t220);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l28 = t222;
                                        gm_trqfvmjtt4sij t223;
                                        gm_f_list_ir0h3tc_2((void *)&t223, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l29 = t223;
                                        void * t224 = (void *)((uint8_t *)&F.l29);
                                        uint32_t t225 = gm_l12;
                                        void * t226 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        gm_ttggq7ng4kp3p t227;
                                        GM_ST(uint32_t, (uint8_t *)&t227 + 4, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t227 + 0), t225);
                                        GM_ST(void *, ((uint8_t *)&t227 + 8), t226);
                                        gm_trcmmd12cefb1 t228;
                                        GM_ST(uint8_t, (uint8_t *)&t228 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t228 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t228 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t228 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t228 + 8), t227);
                                        gm_tftb1odc739t5 t229 = gm_f_push_d6c76ud_2(t224, &t228);
                                        gm_l48 = t229;
                                    }
                                    {
                                        uint8_t t230 = (uint8_t)!((((uint8_t *)&gm_l48))[0] != 0);
                                        if (!t230) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l48) + 1, gm_srch6h8rdicu443, 608, 5);
                                        void * t231 = (void *)((uint8_t *)&F.l29);
                                        uint32_t t232 = gm_l13;
                                        void * t233 = GM_LD(void *, (((uint8_t *)&gm_l9) + 8));
                                        gm_ttggq7ng4kp3p t234;
                                        GM_ST(uint32_t, (uint8_t *)&t234 + 4, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t234 + 0), t232);
                                        GM_ST(void *, ((uint8_t *)&t234 + 8), t233);
                                        gm_trcmmd12cefb1 t235;
                                        GM_ST(uint8_t, (uint8_t *)&t235 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t235 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t235 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t235 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t235 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t235 + 8), t234);
                                        gm_tftb1odc739t5 t236 = gm_f_push_d6c76ud_2(t231, &t235);
                                        gm_l49 = t236;
                                        uint8_t t237 = (uint8_t)!((((uint8_t *)&gm_l49))[0] != 0);
                                        if (!t237) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l49) + 1, gm_srch6h8rdicu443, 609, 5);
                                        void * t238 = (void *)((uint8_t *)&F.l29);
                                        void * t239 = gm_l28;
                                        gm_trcmmd12cefb1 t240;
                                        GM_ST(uint8_t, (uint8_t *)&t240 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t240 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t240 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t240 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t240 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)4ULL));
                                        GM_ST(void *, ((uint8_t *)&t240 + 8), t239);
                                        gm_tftb1odc739t5 t241 = gm_f_push_d6c76ud_2(t238, &t240);
                                        gm_l50 = t241;
                                        uint8_t t242 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
                                        if (!t242) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l50) + 1, gm_srch6h8rdicu443, 610, 5);
                                        void * t243 = gm_l0;
                                        void * t244 = GM_LD(void *, ((uint8_t *)t243));
                                        gm_b16_8 t245 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                        gm_tl874t2atnlh3 t246 = gm_l2;
                                        void * t247 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t244, t245, t246);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t247;
                                        goto gm_fret;
                                    }
                                }
gm_lb10:;
                            }
                            {
                                void * t248 = gm_l0;
                                void * t249 = GM_LD(void *, ((uint8_t *)t248));
                                gm_tl874t2atnlh3 t250 = gm_l2;
                                void * t251 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t249, t250);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t251;
                                goto gm_fret;
                            }
                        }
gm_lb9:;
                    }
                }
gm_lb8:;
            }
            {
                void * t252 = gm_l0;
                void * t253 = GM_LD(void *, ((uint8_t *)t252));
                gm_tl874t2atnlh3 t254 = gm_l2;
                void * t255 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t253, t254);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t255;
                goto gm_fret;
            }
        }
gm_lb7:;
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
__attribute__((aligned(4))) void gm_f_fill_defaults_3fq5ut6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_fill_defaults_3fq5ut6 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint64_t gm_l2; /* callee_module */
    gm_b16_8 gm_l3; /* pre */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_b16_8 gm_l5; /* params */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    void * gm_l10; /* slot */
    void * gm_l11; /* v */
    void * gm_l12; /* p */
    void * gm_l13; /* d */
    GM_STACK_CHECK(&F, 895u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t22qobfhrnoif gm_l14;
    gm_tftb1odc739t5 gm_l15;
    gm_tftb1odc739t5 gm_l16;
    gm_tabb710d9mq2e gm_l17;
    gm_tabb710d9mq2e gm_l18;
    gm_tftb1odc739t5 gm_l19;
    void * t11 = gm_l1;
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
    gm_l5 = t12;
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_vp1djv1_2((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t13;
    }
    void * t14 = gm_l1;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 56));
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_l7 = t16;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l8;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                uint64_t t20 = gm_l8;
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t23 = gm_l8;
                void * t24 = GM_LD(void *, (((uint8_t *)t21) + (uintptr_t)t23 * 8));
                gm_t22qobfhrnoif t25;
                GM_ST(uint64_t, ((uint8_t *)&t25 + 0), t20);
                GM_ST(void *, ((uint8_t *)&t25 + 8), t24);
                gm_l14 = t25;
                {
                    {
                        uint64_t t26 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l9 = t26;
                        void * t27 = GM_LD(void *, (((uint8_t *)&gm_l14) + 8));
                        gm_l10 = t27;
                        {
                            {
                                uint8_t t28 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
                                if (!t28) {
                                    goto gm_lb7;
                                }
                                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                gm_l11 = t29;
                                void * t30 = (void *)((uint8_t *)&F.l6);
                                void * t31 = gm_l11;
                                gm_tftb1odc739t5 t32 = gm_f_push_d943vgp_2(t30, &(*(gm_th7vjdre624ls *)((uint8_t *)t31)));
                                gm_l15 = t32;
                                uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                if (!t33) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srch6h8rdicu443, 347, 13);
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t36 = gm_l9;
                        if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srch6h8rdicu443, 350, 15);
                        void * t37 = (void *)(((uint8_t *)t34) + (uintptr_t)t36 * 56);
                        gm_l12 = t37;
                        {
                            {
                                void * t38 = gm_l12;
                                uint8_t t39 = (uint8_t)(GM_LD(void *, (((uint8_t *)t38) + 32)) != 0);
                                if (!t39) {
                                    goto gm_lb9;
                                }
                                void * t40 = GM_LD(void *, (((uint8_t *)t38) + 32));
                                gm_l13 = t40;
                                void * t41 = (void *)((uint8_t *)&F.l6);
                                void * t42 = gm_l0;
                                void * t43 = gm_l12;
                                uint64_t t44 = gm_l2;
                                void * t45 = gm_l13;
                                void * t46 = gm_l12;
                                gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t46) + 16));
                                gm_tl874t2atnlh3 t48 = gm_l4;
                                void * t49 = gm_f_param_default_h93ci1m((void *)NULL, cx, NULL, t42, t43, t44, t45, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tftb1odc739t5 t50 = gm_f_push_d943vgp_2(t41, &(*(gm_th7vjdre624ls *)((uint8_t *)t49)));
                                gm_l16 = t50;
                                uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                if (!t51) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 1, gm_srch6h8rdicu443, 352, 13);
                                goto gm_lb3;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        void * t52 = gm_l1;
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t52) + 145));
                        uint8_t t54 = (uint8_t)!t53;
                        if (t54) {
                            void * t55 = gm_l12;
                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)t55));
                            gm_b16_8 t57;
                            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sfdbfrv46lihd));
                            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
                            uint8_t t58 = (gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t57)));
                            if (t58) {
                                void * t59 = gm_l0;
                                gm_tl874t2atnlh3 t60 = gm_l4;
                                void * t61 = gm_l1;
                                gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)t61) + 16));
                                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                gm_t3877pk7lv748 t64;
                                GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t62);
                                GM_ST(uint64_t, ((uint8_t *)&t64 + 16), t63);
                                gm_f_format_qjdh7n5((void *)&gm_l17, (void *)NULL, cx, NULL, &t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                if (!t65) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 8, gm_srch6h8rdicu443, 357, 32);
                                gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
                                gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                                gm_b0_1 t68 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t59, t60, t67);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t69 = gm_l0;
                                gm_tl874t2atnlh3 t70 = gm_l4;
                                void * t71 = gm_l12;
                                gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)t71));
                                gm_tnpifv20irnph t73;
                                GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t72);
                                gm_f_format_qk20moi((void *)&gm_l18, (void *)NULL, cx, NULL, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                                if (!t74) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l18) + 8, gm_srch6h8rdicu443, 359, 32);
                                gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
                                gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                                gm_b0_1 t77 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t69, t70, t76);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        void * t78 = (void *)((uint8_t *)&F.l6);
                        void * t79 = gm_l0;
                        void * t80 = GM_LD(void *, ((uint8_t *)t79));
                        gm_tl874t2atnlh3 t81 = gm_l4;
                        void * t82 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t80, t81);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tftb1odc739t5 t83 = gm_f_push_d943vgp_2(t78, &(*(gm_th7vjdre624ls *)((uint8_t *)t82)));
                        gm_l19 = t83;
                        uint8_t t84 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                        if (!t84) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l19) + 1, gm_srch6h8rdicu443, 362, 9);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 345, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t85 = gm_l8;
            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
            uint64_t t88 = r86;
            gm_l8 = t88;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t90 = gm_l3;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 0), t89);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t6j6smj7qoctu *)gm_out) + 16), t90);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_const_ref_arg_s0f37he(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_is_const_ref_arg_s0f37he F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l3; /* x */
    void * gm_l4; /* inner */
    void * gm_l5; /* h */
    uint8_t gm_l6; /* c */
    GM_STACK_CHECK(&F, 214u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l7;
    gm_t53at80pfdus3 gm_l8;
    void * t11 = gm_l1;
    gm_l3 = t11;
    {
        for (;;) {
            void * t12 = gm_l3;
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)9ULL));
            if (!t14) {
                goto gm_lb1;
            }
            void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
            gm_l4 = t15;
            {
                void * t16 = gm_l4;
                gm_l3 = t16;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t17 = gm_l3;
            void * t18 = gm_f_hoist_prefix_r1mevpl((void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t18;
            uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l7)) != 0);
            if (!t19) {
                goto gm_lb5;
            }
            void * t20 = GM_LD(void *, ((uint8_t *)&gm_l7));
            gm_l5 = t20;
            void * t21 = gm_l5;
            gm_l3 = t21;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        {
            void * t22 = gm_l3;
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)12ULL));
            if (!t24) {
                goto gm_lb7;
            }
            uint8_t t25 = GM_LD(uint8_t, (((((uint8_t *)t22) + 8) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)2ULL));
            if (!t26) {
                goto gm_lb7;
            }
            {
                {
                    void * t27 = gm_l0;
                    void * t28 = (void *)(((uint8_t *)t27) + 8);
                    gm_t88rcucg1b7uk t29 = gm_l2;
                    gm_f_kind_jcnt4hm((void *)&gm_l8, t28, GM_CONV(gm_csguankko4lmhd, t29));
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)8ULL));
                    if (!t31) {
                        goto gm_lb9;
                    }
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 8));
                    gm_l6 = t32;
                    uint8_t t33 = gm_l6;
                    F.ret = t33;
                    goto gm_fret;
                }
gm_lb9:;
            }
gm_lb8:;
            goto gm_lb6;
        }
gm_lb7:;
    }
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_literal_tree_om58rum(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_literal_tree_om58rum F;
    void * gm_l0; /* e */
    void * gm_l1; /* inner */
    void * gm_l2; /* operand */
    void * gm_l3; /* lhs */
    void * gm_l4; /* rhs */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    uint8_t gm_l6;
    void * t11 = gm_l0;
    {
        {
            {
                {
                    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)1ULL));
                    if (!t15) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)9ULL));
            if (!t17) {
                goto gm_lb6;
            }
            void * t18 = GM_LD(void *, ((((uint8_t *)t11) + 8) + 8));
            gm_l1 = t18;
            void * t19 = gm_l1;
            uint8_t t20 = gm_f_is_literal_tree_om58rum(t19);
            gm_l5 = t20;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)12ULL));
            if (!t22) {
                goto gm_lb7;
            }
            void * t23 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
            gm_l2 = t23;
            void * t24 = gm_l2;
            uint8_t t25 = gm_f_is_literal_tree_om58rum(t24);
            gm_l5 = t25;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
            if (!t27) {
                goto gm_lb8;
            }
            void * t28 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
            gm_l3 = t28;
            void * t29 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 16));
            gm_l4 = t29;
            void * t30 = gm_l3;
            uint8_t t31 = gm_f_is_literal_tree_om58rum(t30);
            if (t31) {
                void * t32 = gm_l4;
                uint8_t t33 = gm_f_is_literal_tree_om58rum(t32);
                gm_l6 = t33;
            } else {
                gm_l6 = ((uint8_t)0);
            }
            uint8_t t34 = gm_l6;
            gm_l5 = t34;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l5 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 503, 54);
    }
gm_lb1:;
    uint8_t t35 = gm_l5;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_next_positional_t5fspc1(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_positional_t5fspc1 F;
    void * gm_l0; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        for (;;) {
            void * t5 = gm_l0;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 136));
            void * t7 = gm_l0;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
            uint8_t t9 = (t6 < t8);
            if (!t9) {
                goto gm_lb1;
            }
            void * t10 = gm_l0;
            void * t11 = GM_LD(void *, (((uint8_t *)t10) + 32));
            uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 32) + 8));
            void * t13 = gm_l0;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 136));
            if ((uintptr_t)t14 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t14, t12, gm_srch6h8rdicu443, 196, 41);
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t14 * 1));
            uint8_t t16 = (uint8_t)!t15;
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = gm_l0;
                void * t18 = gm_l0;
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 136));
                uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
                if (o21) gm_trap("integer overflow in `+`", gm_srch6h8rdicu443, 196, 64);
                uint64_t t22 = r20;
                GM_ST(uint64_t, (((uint8_t *)t17) + 136), t22);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t23 = gm_l0;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t23) + 136));
    void * t25 = gm_l0;
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 8));
    uint8_t t27 = (t24 >= t26);
    if (t27) {
        gm_tf5srh4mp4b3i t28;
        memset(&t28, 0, sizeof t28);
        F.ret = t28;
        goto gm_fret;
    }
    void * t29 = gm_l0;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 136));
    gm_tf5srh4mp4b3i t31;
    GM_ST(uint8_t, (uint8_t *)&t31 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t31 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t31 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t31), t30);
    ((uint8_t *)&t31)[8] = 1;
    F.ret = t31;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_param_index_78k4iut(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_param_index_78k4iut F;
    gm_b16_8 gm_l0; /* params */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tgsvmddj3e85e gm_l6;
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
                    gm_t5v0c8ia6a5mo t15 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t12) + (uintptr_t)t14 * 56));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t11);
                    GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l6 + 8), t15);
                }
                {
                    {
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t16;
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l6) + 8), 56);
                        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t18 = gm_l1;
                        uint8_t t19 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t18)));
                        if (t19) {
                            uint64_t t20 = gm_l4;
                            gm_tf5srh4mp4b3i t21;
                            GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t21), t20);
                            ((uint8_t *)&t21)[8] = 1;
                            F.ret = t21;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 171, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l3;
            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
            uint64_t t25 = r23;
            gm_l3 = t25;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t26;
    memset(&t26, 0, sizeof t26);
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_print_bhebp9d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_print_bhebp9d F;
    void * gm_l0; /* cx */
    uint8_t gm_l1; /* to_out */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l8; /* effect_name */
    gm_tiilmfd16v3fc gm_l9; /* eref */
    gm_tnpifv20irnph gm_l11; /* set */
    GM_STACK_CHECK(&F, 890u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    gm_tqu3m2l3n8mnc gm_l15;
    gm_tftb1odc739t5 gm_l16;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
    if (t16) {
        gm_l12 = ((uint8_t)1);
    } else {
        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t18, gm_srch6h8rdicu443, 616, 25);
        {
            {
                uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
                if (!t20) {
                    goto gm_lb2;
                }
                gm_l13 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l13 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 616, 25);
        }
gm_lb1:;
        uint8_t t21 = gm_l13;
        gm_l12 = t21;
    }
    uint8_t t22 = gm_l12;
    if (t22) {
        void * t23 = gm_l0;
        gm_tl874t2atnlh3 t24 = gm_l3;
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sijukd7vsocnt));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(67));
        gm_b0_1 t26 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t23, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
    gm_b16_8 t31 = gm_l2;
    gm_l4 = t31;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l5;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb4;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t37 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t35) + (uintptr_t)t37 * 144), 144);
                        {
                            {
                                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                                if (!t39) {
                                    goto gm_lb10;
                                }
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb9;
                            }
gm_lb11:;
                            gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 621, 12);
                        }
gm_lb9:;
                        uint8_t t40 = gm_l14;
                        if (t40) {
                            void * t41 = gm_l0;
                            gm_tl874t2atnlh3 t42 = gm_l3;
                            gm_b16_8 t43;
                            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sijukd7vsocnt));
                            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(67));
                            gm_b0_1 t44 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t41, t42, t43);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t45 = gm_l0;
                            void * t46 = GM_LD(void *, ((uint8_t *)t45));
                            gm_tl874t2atnlh3 t47 = gm_l3;
                            void * t48 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t46, t47);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t48;
                            goto gm_fret;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 620, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t49 = gm_l5;
            uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
            uint64_t t52 = r50;
            gm_l5 = t52;
        }
    }
gm_lb4:;
    {
        {
            {
                void * t53 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t54, gm_srch6h8rdicu443, 626, 30);
                uint8_t t55 = GM_LD(uint8_t, ((((uint8_t *)t53) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                uint8_t t56 = (uint8_t)(t55 == ((uint8_t)0ULL));
                if (!t56) {
                    goto gm_lb13;
                }
                memmove(((uint8_t *)&F.l7), ((((uint8_t *)t53) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 88);
            }
            uint8_t t57 = gm_l1;
            if (t57) {
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sn937bfucthvg));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(3));
                gm_l8 = t58;
            } else {
                gm_b16_8 t59;
                GM_ST(void *, (uint8_t *)&t59, (void *)(gm_srqehfttj6ngk));
                GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(3));
                gm_l8 = t59;
            }
            {
                void * t60 = gm_l0;
                void * t61 = GM_LD(void *, ((uint8_t *)t60));
                gm_b16_8 t62 = gm_l8;
                gm_f_prelude_effect_gilrmm5((void *)&gm_l15, (void *)NULL, cx, NULL, t61, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l15))[24] != 0);
            if (t63) {
                memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l15), 24);
            } else {
                void * t64 = gm_l0;
                void * t65 = GM_LD(void *, ((uint8_t *)t64));
                gm_tl874t2atnlh3 t66 = gm_l3;
                void * t67 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t65, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t67;
                goto gm_fret;
            }
            {
                gm_trqfvmjtt4sij t68;
                gm_f_list_084fcd6((void *)&t68, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l10 = t68;
            }
            {
                void * t69 = (void *)((uint8_t *)&F.l10);
                gm_tftb1odc739t5 t70 = gm_f_push_d1r4h19(t69, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l9)));
                gm_l16 = t70;
            }
            uint8_t t71 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (!t71) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 1, gm_srch6h8rdicu443, 630, 5);
            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
            gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
            gm_tnpifv20irnph t74 = gm_f_effect_set_vtcpipr((void *)NULL, cx, NULL, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t74;
            void * t75 = gm_l0;
            void * t76 = (void *)((uint8_t *)&gm_l11);
            gm_tl874t2atnlh3 t77 = gm_l3;
            gm_b0_1 t78 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t75, t76, t77);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t79 = gm_l0;
                gm_tiilmfd16v3fc t80 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l9));
                gm_t419mo45g7j0a t81;
                GM_ST(uint32_t, (uint8_t *)&t81 + 28, 0);
                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t81 + 0), t80);
                GM_ST(uint32_t, ((uint8_t *)&t81 + 24), ((uint32_t)0ULL));
                void * t82 = (void *)((uint8_t *)&F.l7);
                void * t83 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t85 = (uintptr_t)((uint64_t)1ULL);
                uint64_t t86 = (uintptr_t)t84;
                if (t85 > t86 || t86 > (uintptr_t)t84) gm_trap_slice(t85, t86, t84, gm_srch6h8rdicu443, 633, 57);
                uint64_t t87 = ((uintptr_t)t84) - (uintptr_t)((uint64_t)1ULL);
                gm_b16_8 t88;
                GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t83 + (uintptr_t)((uint64_t)1ULL) * 144)));
                GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
                gm_tl874t2atnlh3 t89 = gm_l3;
                gm_th1g69d7vpipg t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t90 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&t90 + 8), t81);
                void * t91 = gm_f_build_write_k6dcf8r((void *)NULL, cx, NULL, t79, &t90, t82, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t91;
                goto gm_fret;
            }
        }
gm_lb13:;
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
inline __attribute__((aligned(4))) uint8_t gm_f_tir_literal_oh960hv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tir_literal_oh960hv F;
    void * gm_l0; /* e */
    void * gm_l1; /* operand */
    void * gm_l2; /* lhs */
    void * gm_l3; /* rhs */
    GM_STACK_CHECK(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    void * t11 = gm_l0;
    {
        {
            {
                {
                    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)1ULL));
                    if (!t15) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
                    if (!t17) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)28ULL));
            if (!t19) {
                goto gm_lb7;
            }
            void * t20 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
            gm_l1 = t20;
            void * t21 = gm_l1;
            uint8_t t22 = gm_f_tir_literal_oh960hv(t21);
            gm_l4 = t22;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)29ULL));
            if (!t24) {
                goto gm_lb8;
            }
            void * t25 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
            gm_l2 = t25;
            void * t26 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 16));
            gm_l3 = t26;
            void * t27 = gm_l2;
            uint8_t t28 = gm_f_tir_literal_oh960hv(t27);
            if (t28) {
                void * t29 = gm_l3;
                uint8_t t30 = gm_f_tir_literal_oh960hv(t29);
                gm_l5 = t30;
            } else {
                gm_l5 = ((uint8_t)0);
            }
            uint8_t t31 = gm_l5;
            gm_l4 = t31;
            goto gm_lb1;
        }
gm_lb8:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 512, 40);
    }
gm_lb1:;
    uint8_t t32 = gm_l4;
    F.ret = t32;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_trap_t21p26s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_trap_t21p26s F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l4; /* msg */
    GM_STACK_CHECK(&F, 608u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l5;
    uint8_t gm_l6;
    void * gm_l7;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sinmpfqtbo9in));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(4));
        gm_tl874t2atnlh3 t16 = gm_l2;
        gm_tmun1frmr8p8u t17;
        memset(&t17, 0, sizeof t17);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)4ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 8), t15);
        void * t18 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t14, &t17, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t18;
    } else {
        {
            {
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t20 = ((t19 == ((uint64_t)1ULL)));
                if (!t20) {
                    goto gm_lb2;
                }
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t22, gm_srch6h8rdicu443, 523, 33);
                {
                    {
                        uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t21) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                        uint8_t t24 = (uint8_t)(t23 == ((uint8_t)0ULL));
                        if (!t24) {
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
                    gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 523, 33);
                }
gm_lb3:;
                uint8_t t25 = gm_l6;
                if (!t25) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srch6h8rdicu443, 524, 27);
                        uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                        if (!t29) {
                            goto gm_lb7;
                        }
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 88);
                        void * t30 = gm_l0;
                        void * t31 = gm_l0;
                        void * t32 = (void *)((uint8_t *)&F.l3);
                        void * t33 = gm_l0;
                        void * t34 = GM_LD(void *, ((uint8_t *)t33));
                        void * t35 = (void *)(((uint8_t *)t34) + 8);
                        gm_t88rcucg1b7uk t36 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tkn42u7na3t81 t37;
                        GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t37), t36);
                        ((uint8_t *)&t37)[4] = 1;
                        void * t38 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t31, t32, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t39 = gm_l0;
                        void * t40 = GM_LD(void *, ((uint8_t *)t39));
                        void * t41 = (void *)(((uint8_t *)t40) + 8);
                        gm_t88rcucg1b7uk t42 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t41);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t43 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t30, t38, t42);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l7 = t43;
                        goto gm_lb6;
                    }
gm_lb7:;
                    void * t44 = gm_l0;
                    void * t45 = GM_LD(void *, ((uint8_t *)t44));
                    gm_tl874t2atnlh3 t46 = gm_l2;
                    void * t47 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t47;
                    goto gm_fret;
                    gm_l7 = ((void *)0);
                }
gm_lb6:;
                void * t48 = gm_l7;
                gm_l5 = t48;
                goto gm_lb1;
            }
gm_lb2:;
            void * t49 = gm_l0;
            gm_tl874t2atnlh3 t50 = gm_l2;
            gm_b16_8 t51;
            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sj4n6nvsgq2jn));
            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(42));
            gm_b0_1 t52 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t49, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, ((uint8_t *)t53));
            gm_tl874t2atnlh3 t55 = gm_l2;
            void * t56 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t56;
            goto gm_fret;
            gm_l5 = ((void *)0);
        }
gm_lb1:;
        void * t57 = gm_l5;
        gm_l4 = t57;
    }
    void * t58 = gm_l0;
    void * t59 = GM_LD(void *, ((uint8_t *)t58));
    void * t60 = (void *)(((uint8_t *)t59) + 8);
    gm_t88rcucg1b7uk t61 = gm_f_never_ty_b949mgo((void *)NULL, cx, NULL, t60);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t62 = gm_l4;
    gm_tl874t2atnlh3 t63 = gm_l2;
    gm_tmun1frmr8p8u t64;
    memset(&t64, 0, sizeof t64);
    GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)51ULL));
    GM_ST(void *, ((uint8_t *)&t64 + 8), t62);
    void * t65 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t61, &t64, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t65;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_variadic_arg_dfdnlo3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_variadic_arg_dfdnlo3 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* a */
    void * gm_l3; /* v */
    gm_t88rcucg1b7uk gm_l4; /* t */
    uint16_t gm_l5; /* bits */
    uint16_t gm_l6; /* bits */
    gm_t88rcucg1b7uk gm_l7; /* inner */
    uint8_t gm_l8; /* ok */
    GM_STACK_CHECK(&F, 506u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t53at80pfdus3 gm_l9;
    gm_tabb710d9mq2e gm_l10;
    {
        {
            {
                void * t18 = gm_l1;
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t18) + 0));
                uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
                if (!t20) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t18) + 8), 88);
            }
            void * t21 = gm_l0;
            void * t22 = (void *)((uint8_t *)&F.l2);
            gm_tkn42u7na3t81 t23;
            memset(&t23, 0, sizeof t23);
            void * t24 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t21, t22, t23);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l3 = t24;
            void * t25 = gm_l0;
            void * t26 = (void *)(((uint8_t *)t25) + 96);
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, ((uint8_t *)t27));
            void * t29 = gm_l3;
            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t29));
            gm_t88rcucg1b7uk t31 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t26, t28, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t31;
            {
                void * t32 = gm_l0;
                void * t33 = GM_LD(void *, ((uint8_t *)t32));
                void * t34 = (void *)(((uint8_t *)t33) + 8);
                gm_t88rcucg1b7uk t35 = gm_l4;
                gm_f_kind_jcnt4hm((void *)&gm_l9, t34, GM_CONV(gm_csguankko4lmhd, t35));
            }
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                    if (!t37) {
                        goto gm_lb4;
                    }
                    uint16_t t38 = GM_LD(uint16_t, ((((uint8_t *)&gm_l9) + 8) + 2));
                    gm_l5 = t38;
                    uint16_t t39 = gm_l5;
                    gm_tuqvtbj0p3v9c t40;
                    GM_ST(uint16_t, ((uint8_t *)&t40 + 0), ((uint16_t)32ULL));
                    GM_ST(uint16_t, ((uint8_t *)&t40 + 2), ((uint16_t)64ULL));
                    uint8_t t41 = 0;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t40) + 0, ((uint8_t *)&t39))) t41 = 1;
                    if (gm_eq9oqmmiu8qc(((uint8_t *)&t40) + 2, ((uint8_t *)&t39))) t41 = 1;
                    uint8_t t42 = (uint8_t)(t41);
                    gm_l8 = t42;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    {
                        {
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)1ULL));
                            if (!t44) {
                                goto gm_lb7;
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)2ULL));
                            if (!t46) {
                                goto gm_lb8;
                            }
                            goto gm_lb6;
                        }
gm_lb8:;
                        {
                            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)7ULL));
                            if (!t48) {
                                goto gm_lb9;
                            }
                            goto gm_lb6;
                        }
gm_lb9:;
                        {
                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)8ULL));
                            if (!t50) {
                                goto gm_lb10;
                            }
                            goto gm_lb6;
                        }
gm_lb10:;
                        {
                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)9ULL));
                            if (!t52) {
                                goto gm_lb11;
                            }
                            goto gm_lb6;
                        }
gm_lb11:;
                        {
                            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)23ULL));
                            if (!t54) {
                                goto gm_lb12;
                            }
                            goto gm_lb6;
                        }
gm_lb12:;
                        {
                            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)26ULL));
                            if (!t56) {
                                goto gm_lb13;
                            }
                            goto gm_lb6;
                        }
gm_lb13:;
                        goto gm_lb5;
                    }
gm_lb6:;
                    gm_l8 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)3ULL));
                    if (!t58) {
                        goto gm_lb14;
                    }
                    uint16_t t59 = GM_LD(uint16_t, (((uint8_t *)&gm_l9) + 8));
                    gm_l6 = t59;
                    uint16_t t60 = gm_l6;
                    uint8_t t61 = ((t60 == ((uint16_t)64ULL)));
                    gm_l8 = t61;
                    goto gm_lb3;
                }
gm_lb14:;
                {
                    uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                    uint8_t t63 = (uint8_t)(t62 == ((uint8_t)13ULL));
                    if (!t63) {
                        goto gm_lb15;
                    }
                    gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
                    gm_l7 = t64;
                    void * t65 = gm_l0;
                    void * t66 = GM_LD(void *, ((uint8_t *)t65));
                    gm_t88rcucg1b7uk t67 = gm_l7;
                    uint8_t t68 = gm_f_is_nullable_pointer_nkie06s(t66, GM_CONV(gm_csguankko4lmhd, t67));
                    gm_l8 = t68;
                    goto gm_lb3;
                }
gm_lb15:;
                {
                    gm_l8 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb16:;
                gm_trap("no match arm matched the scrutinee", gm_srch6h8rdicu443, 645, 11);
            }
gm_lb3:;
            uint8_t t69 = gm_l8;
            uint8_t t70 = (uint8_t)!t69;
            if (t70) {
                void * t71 = gm_l0;
                gm_tl874t2atnlh3 t72 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 72));
                void * t73 = gm_l0;
                gm_t88rcucg1b7uk t74 = gm_l4;
                gm_b16_8 t75 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t73, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t76;
                GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
                gm_f_format_kub2tep((void *)&gm_l10, (void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (!t77) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l10) + 8, gm_srch6h8rdicu443, 652, 34);
                gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                gm_b0_1 t80 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t71, t72, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t81 = gm_l3;
            F.ret = t81;
            goto gm_fret;
        }
gm_lb2:;
        void * t82 = gm_l0;
        void * t83 = gm_l1;
        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t83) + 128));
        gm_b16_8 t85;
        GM_ST(void *, (uint8_t *)&t85, (void *)(gm_sbs1lj6q8rfiu));
        GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(43));
        gm_b0_1 t86 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t82, t84, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t87 = gm_l0;
        void * t88 = GM_LD(void *, ((uint8_t *)t87));
        void * t89 = gm_l1;
        gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t89) + 128));
        void * t91 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t88, t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t91;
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
