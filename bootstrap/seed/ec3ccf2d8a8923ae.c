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
typedef struct gm_csr3mh7spg80kh { uint32_t f0; uint32_t f1; _Bool f2; _Bool f3; _Bool f4; } gm_csr3mh7spg80kh;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int16_t f0; uint8_t f1; uint8_t pe[1]; } gm_t407o7g9g56uv;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t pe[1]; } gm_t5ogmjn0ml54c;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { int32_t f0; uint8_t f1; uint8_t f2; uint8_t pe[2]; } gm_teamvef8a65le;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; } gm_tglsobi2b8441;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
_Static_assert(sizeof(gm_csr3mh7spg80kh) == 12 && _Alignof(gm_csr3mh7spg80kh) == 4 && offsetof(gm_csr3mh7spg80kh, f0) == 0 && offsetof(gm_csr3mh7spg80kh, f1) == 4 && offsetof(gm_csr3mh7spg80kh, f2) == 8 && offsetof(gm_csr3mh7spg80kh, f3) == 9 && offsetof(gm_csr3mh7spg80kh, f4) == 10, "layout of `StringMetrics`");
typedef struct { gm_tglsobi2b8441 f0; uint8_t f1; uint8_t pe[3]; } gm_t1ndeq366i37e;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_b16_8 v1; } f1; } gm_t3ujhu6qph7de;
_Static_assert(sizeof(gm_t407o7g9g56uv) == 4 && _Alignof(gm_t407o7g9g56uv) == 2 && offsetof(gm_t407o7g9g56uv, f0) == 0 && offsetof(gm_t407o7g9g56uv, f1) == 2, "layout of `?i16`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t5ogmjn0ml54c) == 12 && _Alignof(gm_t5ogmjn0ml54c) == 4 && offsetof(gm_t5ogmjn0ml54c, f0) == 0 && offsetof(gm_t5ogmjn0ml54c, f1) == 4 && offsetof(gm_t5ogmjn0ml54c, f2) == 8 && offsetof(gm_t5ogmjn0ml54c, f3) == 9 && offsetof(gm_t5ogmjn0ml54c, f4) == 10, "layout of `StringMetrics`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; gm_b16_8 v1; } f1; } gm_tabb710d9mq2e;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_teamvef8a65le) == 8 && _Alignof(gm_teamvef8a65le) == 4 && offsetof(gm_teamvef8a65le, f0) == 0 && offsetof(gm_teamvef8a65le, f1) == 4 && offsetof(gm_teamvef8a65le, f2) == 5, "layout of `Date`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; } f1; } gm_tftb1odc739t5;
_Static_assert(sizeof(gm_tglsobi2b8441) == 8 && _Alignof(gm_tglsobi2b8441) == 4 && offsetof(gm_tglsobi2b8441, f0) == 0 && offsetof(gm_tglsobi2b8441, f1) == 1 && offsetof(gm_tglsobi2b8441, f2) == 2 && offsetof(gm_tglsobi2b8441, f3) == 4, "layout of `Time`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_t9qkh0rsooc8d v1; } f1; } gm_tj5jn79kq9pnm;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_teamvef8a65le f0; uint8_t f1; uint8_t pe[3]; } gm_tmj88sb67iu07;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t1ndeq366i37e) == 12 && _Alignof(gm_t1ndeq366i37e) == 4 && offsetof(gm_t1ndeq366i37e, f0) == 0 && offsetof(gm_t1ndeq366i37e, f1) == 8, "layout of `?Time`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbccvikg6b96e v0; gm_b16_8 v1; } f1; } gm_t26btp89ipqmq;
_Static_assert(sizeof(gm_t3ujhu6qph7de) == 24 && _Alignof(gm_t3ujhu6qph7de) == 8 && offsetof(gm_t3ujhu6qph7de, f0) == 0 && offsetof(gm_t3ujhu6qph7de, f1) == 8, "layout of `string!string`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_tabb710d9mq2e) == 24 && _Alignof(gm_tabb710d9mq2e) == 8 && offsetof(gm_tabb710d9mq2e, f0) == 0 && offsetof(gm_tabb710d9mq2e, f1) == 8, "layout of `AllocError![]u8`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { gm_tmj88sb67iu07 f0; gm_t1ndeq366i37e f1; gm_t407o7g9g56uv f2; } gm_tdt8gkqcl7b0m;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(i: usize, x: string)`");
_Static_assert(sizeof(gm_tftb1odc739t5) == 2 && _Alignof(gm_tftb1odc739t5) == 1 && offsetof(gm_tftb1odc739t5, f0) == 0 && offsetof(gm_tftb1odc739t5, f1) == 1, "layout of `AllocError!()`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tj5jn79kq9pnm v0; gm_b16_8 v1; } f1; } gm_tgvh15qshf643;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tj5jn79kq9pnm) == 12 && _Alignof(gm_tj5jn79kq9pnm) == 4 && offsetof(gm_tj5jn79kq9pnm, f0) == 0 && offsetof(gm_tj5jn79kq9pnm, f1) == 4, "layout of `ReadError`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tmj88sb67iu07) == 12 && _Alignof(gm_tmj88sb67iu07) == 4 && offsetof(gm_tmj88sb67iu07, f0) == 0 && offsetof(gm_tmj88sb67iu07, f1) == 8, "layout of `?Date`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_b16_8 f4; gm_b16_8 f5; gm_th2lqbo77pvsc f6; gm_b16_8 f7; gm_b16_8 f8; } gm_ts1nru0t7g7aj;
_Static_assert(sizeof(gm_t26btp89ipqmq) == 40 && _Alignof(gm_t26btp89ipqmq) == 8 && offsetof(gm_t26btp89ipqmq, f0) == 0 && offsetof(gm_t26btp89ipqmq, f1) == 8, "layout of `TomlError![]Entry`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tin97tt4ud0s1 v1; } f1; } gm_t62efos6ssciq;
_Static_assert(sizeof(gm_tdt8gkqcl7b0m) == 28 && _Alignof(gm_tdt8gkqcl7b0m) == 4 && offsetof(gm_tdt8gkqcl7b0m, f0) == 0 && offsetof(gm_tdt8gkqcl7b0m, f1) == 12 && offsetof(gm_tdt8gkqcl7b0m, f2) == 24, "layout of `Datetime`");
_Static_assert(sizeof(gm_tgvh15qshf643) == 24 && _Alignof(gm_tgvh15qshf643) == 8 && offsetof(gm_tgvh15qshf643, f0) == 0 && offsetof(gm_tgvh15qshf643, f1) == 8, "layout of `ReadError![]u8`");
typedef struct { gm_ts1nru0t7g7aj f0; uint8_t f1; uint8_t pe[7]; } gm_tie69pa8pplgc;
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
_Static_assert(sizeof(gm_ts1nru0t7g7aj) == 168 && _Alignof(gm_ts1nru0t7g7aj) == 8 && offsetof(gm_ts1nru0t7g7aj, f0) == 0 && offsetof(gm_ts1nru0t7g7aj, f1) == 16 && offsetof(gm_ts1nru0t7g7aj, f2) == 32 && offsetof(gm_ts1nru0t7g7aj, f3) == 56 && offsetof(gm_ts1nru0t7g7aj, f4) == 80 && offsetof(gm_ts1nru0t7g7aj, f5) == 96 && offsetof(gm_ts1nru0t7g7aj, f6) == 112 && offsetof(gm_ts1nru0t7g7aj, f7) == 136 && offsetof(gm_ts1nru0t7g7aj, f8) == 152, "layout of `LockedPackage`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; int64_t v1; double v2; uint8_t v3; gm_tdt8gkqcl7b0m v4; gm_b16_8 v5; gm_b16_8 v6; } f1; } gm_ts70rdvc2i1hf;
typedef struct { gm_tin97tt4ud0s1 f0; uint8_t f1; uint8_t pe[7]; } gm_tv37d3dpt2opu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tv37d3dpt2opu v1; } f1; } gm_t074vrl1hb4f6;
_Static_assert(sizeof(gm_t62efos6ssciq) == 48 && _Alignof(gm_t62efos6ssciq) == 8 && offsetof(gm_t62efos6ssciq, f0) == 0 && offsetof(gm_t62efos6ssciq, f1) == 8, "layout of `string!VersionReq`");
typedef struct { gm_b16_8 f0; gm_ts70rdvc2i1hf f1; uint64_t f2; } gm_tep2d78qpo8mq;
_Static_assert(sizeof(gm_tie69pa8pplgc) == 176 && _Alignof(gm_tie69pa8pplgc) == 8 && offsetof(gm_tie69pa8pplgc, f0) == 0 && offsetof(gm_tie69pa8pplgc, f1) == 168, "layout of `?LockedPackage`");
_Static_assert(sizeof(gm_ts70rdvc2i1hf) == 40 && _Alignof(gm_ts70rdvc2i1hf) == 8 && offsetof(gm_ts70rdvc2i1hf, f0) == 0 && offsetof(gm_ts70rdvc2i1hf, f1) == 8, "layout of `Value`");
_Static_assert(sizeof(gm_tv37d3dpt2opu) == 48 && _Alignof(gm_tv37d3dpt2opu) == 8 && offsetof(gm_tv37d3dpt2opu, f0) == 0 && offsetof(gm_tv37d3dpt2opu, f1) == 40, "layout of `?Resolution`");
_Static_assert(sizeof(gm_t074vrl1hb4f6) == 56 && _Alignof(gm_t074vrl1hb4f6) == 8 && offsetof(gm_t074vrl1hb4f6, f0) == 0 && offsetof(gm_t074vrl1hb4f6, f1) == 8, "layout of `string!?Resolution`");
typedef struct { gm_tep2d78qpo8mq f0; uint8_t f1; uint8_t pe[7]; } gm_tc5kq8ijf8v7q;
_Static_assert(sizeof(gm_tep2d78qpo8mq) == 64 && _Alignof(gm_tep2d78qpo8mq) == 8 && offsetof(gm_tep2d78qpo8mq, f0) == 0 && offsetof(gm_tep2d78qpo8mq, f1) == 16 && offsetof(gm_tep2d78qpo8mq, f2) == 56, "layout of `Entry`");
_Static_assert(sizeof(gm_tc5kq8ijf8v7q) == 72 && _Alignof(gm_tc5kq8ijf8v7q) == 8 && offsetof(gm_tc5kq8ijf8v7q, f0) == 0 && offsetof(gm_tc5kq8ijf8v7q, f1) == 64, "layout of `?Entry`");
struct gm_fr_as_string_ueek2kh {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_as_table_njgivq6 {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_basic_string_3q58uai {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_basic_string_ml_n90kq9h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_check_package_hgpf1l9 {
    gm_frame h;
    gm_tl572d7579hns ret;
};
struct gm_fr_display_version_94faa6b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n8lsnom {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_find_locked_83oh60j {
    gm_frame h;
    gm_ts1nru0t7g7aj l5; /* p */
    gm_tie69pa8pplgc ret;
};
struct gm_fr_fn_6gkpg0v {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_04pispc {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_0t23jv4 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_3aass3a {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_484p9e9 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_ane7f49 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_f6rro2t {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_g5opmgl {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_g9g5b0g {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_hcca65h {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_hum25d9 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_k399iof {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_kvsrtt1 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_lk5ln6l {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_m2o7vq2 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_nlu0p4d {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_qvc703s {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_r8c6rs0 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_sa1940l {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_is_archive_vibcvpj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_sha256_3g83n88 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pfs7ocg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_option_less_72r3i7m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_package_less_4m46djp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_package_string_rn5sliu {
    gm_frame h;
    gm_tep2d78qpo8mq l2; /* e */
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_parse_error_ghm43oi {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* out */
    gm_b16_8 ret;
};
struct gm_fr_parse_lock_87bbbka {
    gm_frame h;
    gm_tin97tt4ud0s1 l3; /* lock */
    gm_tc5kq8ijf8v7q l4; /* ver */
    gm_tep2d78qpo8mq l6; /* pkgs */
    gm_ts70rdvc2i1hf l10; /* it */
    gm_tep2d78qpo8mq l14; /* a */
    gm_trqfvmjtt4sij l19; /* deps */
    gm_tep2d78qpo8mq l20; /* d */
    gm_ts70rdvc2i1hf l24; /* x */
    gm_tep2d78qpo8mq l27; /* s */
    gm_tep2d78qpo8mq l29; /* s */
    gm_ts1nru0t7g7aj l32; /* package */
    gm_t62efos6ssciq ret;
};
struct gm_fr_push_1htqqaf {
    gm_frame h;
    gm_ts1nru0t7g7aj l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_read_lock_8pmv1su {
    gm_frame h;
    gm_tin97tt4ud0s1 l4; /* lock */
    gm_t074vrl1hb4f6 ret;
};
struct gm_fr_read_message_6p6ba86 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_cr2718s {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_render_lock_bj7rst0 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* pkgs */
    gm_ts1nru0t7g7aj l4; /* p */
    gm_trqfvmjtt4sij l5; /* out */
    gm_ts1nru0t7g7aj l8; /* p */
    gm_trqfvmjtt4sij l13; /* deps */
    gm_trqfvmjtt4sij l17; /* quoted */
    gm_b16_8 ret;
};
struct gm_fr_sort_by_2q4cr01 {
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
struct gm_fr_string_metrics_otdg4n0 {
    gm_frame h;
    gm_t5ogmjn0ml54c ret;
};
struct gm_fr_toml_string_cagbrmp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_write_5bn7867 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_5cc70a8 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_6s6h7ts {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_894ocpq {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_90msg31 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_dp2uuhb {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_g32vbf8 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_g6r6ugc {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_i42q2qm {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_m0brg2a {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_rv9cdbb {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_tlurko4 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_u8qima9 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_write_vt977k2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqkci3evs8m2(const uint8_t *a, const uint8_t *b);
inline bool gm_eqqa6gfa8omk(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_as_string_ueek2kh(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_as_table_njgivq6(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_3q58uai(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_ml_n90kq9h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_check_package_hgpf1l9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_read_error_uikkr59(void *env, gm_node *cx, gm_node *inst, gm_tj5jn79kq9pnm a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_display_version_94faa6b(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n8lsnom(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_0cs85gs(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_2uh93hs(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_locked_83oh60j(void *gm_out, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_tie69pa8pplgc gm_f_find_locked_83oh60j_c(void * a0, gm_b16_8 a1, gm_th2lqbo77pvsc a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_6gkpg0v(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_format_04pispc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_0t23jv4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_3aass3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_484p9e9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_ane7f49(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_eara94q(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_f6rro2t(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_fdoda7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_g5opmgl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_g9g5b0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_hcca65h(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_hum25d9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_k399iof(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_kvsrtt1(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_lk5ln6l(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
__attribute__((aligned(4))) void gm_f_format_lo2svpj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_m2o7vq2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_nlu0p4d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_qvc703s(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_r8c6rs0(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_roumpdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_sa1940l(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) void gm_f_introsort_atfr77p(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_introsort_r6p6ckl(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_archive_vibcvpj(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_sha256_3g83n88(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_join_sfknljb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m_c(gm_th2lqbo77pvsc a0, gm_th2lqbo77pvsc a1);
__attribute__((aligned(4))) uint8_t gm_f_package_less_4m46djp(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_package_string_rn5sliu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_error_ghm43oi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_lock_87bbbka(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_toml_gjtmf79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_1htqqaf(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_3ef746b(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_t83rg2m(void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_lock_8pmv1su(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86(void *env, gm_node *cx, gm_node *inst, gm_tj5jn79kq9pnm a0);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_0jmnnpk(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_3cp9o8d(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_cr2718s(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_raw_4ag1s1i(void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_render_lock_bj7rst0(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_sort_by_2q4cr01(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_csr3mh7spg80kh gm_f_string_metrics_otdg4n0(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_toml_string_cagbrmp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_url_problem_38kdh3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_5bn7867(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_5cc70a8(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_6s6h7ts(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_894ocpq(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_90msg31(void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_buk3227(void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_dp2uuhb(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_g32vbf8(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_g6r6ugc(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_i42q2qm(void * a0, gm_t2lqu8jsj511d a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_isshs6q(void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_jog5i62(void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_m0brg2a(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_rv9cdbb(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_tlurko4(void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_u8qima9(void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_uqn5uk3(void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_vq1ifl4(void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_vt977k2(void * a0, gm_tnpifv20irnph a1);
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b);
extern uint8_t gm_cduv4b53gs5[16] __attribute__((aligned(8)));
extern const uint8_t gm_s0d8prec7uqsp[12];
extern const uint8_t gm_s0g8veu8021ch[3];
extern const uint8_t gm_s0tjng49g04bk[15];
extern const uint8_t gm_s1b0nuksrh572[29];
extern const uint8_t gm_s1d982oimmu24[7];
extern const uint8_t gm_s1tkkenmpa3aa[13];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s2dog0ijtvmd2[32];
extern const uint8_t gm_s2j8t1jqamft8[5];
extern const uint8_t gm_s3o8vm6p6efhi[21];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s4bv7heri08lj[24];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s5dln0neuav6j[11];
extern const uint8_t gm_s5url3si4frr2[69];
extern const uint8_t gm_s62t7qmf3ajh5[69];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s827qun5pki1c[5];
extern const uint8_t gm_s8gf7bnv27fi9[7];
extern const uint8_t gm_s8rm42n03sfss[4];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9r72jgd5hb05[5];
extern const uint8_t gm_sb0ri502n42ab[16];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_scn17gb24fbic[16];
extern const uint8_t gm_sebidnsgqg13d[45];
extern const uint8_t gm_sf9ilivr4c86m[4];
extern const uint8_t gm_sfbr39r30psvt[4];
extern const uint8_t gm_sfvspsnv23gbt[7];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sh09ul4fvjk00[36];
extern const uint8_t gm_sh7dbt4gdrljc[19];
extern const uint8_t gm_shde4bsckk9mt[4];
extern const uint8_t gm_shoqerd2q4l99[9];
extern const uint8_t gm_sius9pki5u4e3[5];
extern const uint8_t gm_sjiaitbr3bp01[10];
extern const uint8_t gm_sjlnsaoa4hibc[8];
extern const uint8_t gm_skof48dte1s1o[13];
extern const uint8_t gm_skrj4540qohca[37];
extern const uint8_t gm_sla3alt5340mf[8];
extern const uint8_t gm_slgbfnvgul4q1[7];
extern const uint8_t gm_sllgtfi45c44a[8];
extern const uint8_t gm_sln7cduaimh0h[14];
extern const uint8_t gm_sluaq8lcmp31d[68];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_smr3sbhcj1goc[7];
extern const uint8_t gm_smtsfm57mr30u[24];
extern const uint8_t gm_snqvo5bgc2fch[8];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_son0j0k0t10ro[8];
extern const uint8_t gm_spchsf3taendr[3];
extern const uint8_t gm_sqh06nbksvl8i[17];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_src8rnfmstvlnko[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcu4ee17t4impf[];
extern const uint8_t gm_srehvgd1sod2m[18];
extern const uint8_t gm_ssahfv3fs006c[10];
extern const uint8_t gm_sso1h04lhm0cu[32];
extern const uint8_t gm_ssou2pjir6lie[9];
extern const uint8_t gm_ssu25mmrd1p46[40];
extern const uint8_t gm_stl4dqpj6esk9[14];
extern const uint8_t gm_supi6mhbcvtna[5];
extern const uint8_t gm_svi6c6nnkemmt[13];
extern const uint8_t gm_svkl3ccbc9hel[11];
extern const gm_tmpl gm_tpl0f11vet24cfp;
extern const gm_tmpl gm_tpl2aca96qot4p8;
extern const gm_tmpl gm_tpl2dnrl9bvc2hf;
extern const gm_tmpl gm_tpl2g2o9ile1980;
extern const gm_tmpl gm_tpl34lim186g0fm;
extern const gm_tmpl gm_tpl4476c5bksft1;
extern const gm_tmpl gm_tpl4npct6bth1c7;
extern const gm_tmpl gm_tpl69qlgb4nvkqp;
extern const gm_tmpl gm_tpl6f612gert49l;
extern const gm_tmpl gm_tpl6jo4mmkdq2l1;
extern const gm_tmpl gm_tpl80egqk8smgev;
extern const gm_tmpl gm_tpl8eifhruu514e;
extern const gm_tmpl gm_tplbbsc15j8h2ga;
extern const gm_tmpl gm_tplbh7305mc9stu;
extern const gm_tmpl gm_tplc47d0vivqs48;
extern const gm_tmpl gm_tplduhq10oq213m;
extern const gm_tmpl gm_tplf2fho9tvid0p;
extern const gm_tmpl gm_tplggcatbkggmn2;
extern const gm_tmpl gm_tplgih8dfq5hun7;
extern const gm_tmpl gm_tplho1kg74nlm64;
extern const gm_tmpl gm_tpli8aunvo88ks7;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tpllcvau9l0fqcd;
extern const gm_tmpl gm_tplnmm43n0jmcod;
extern const gm_tmpl gm_tplpodff9060oeo;
extern const gm_tmpl gm_tplqf2cda88og0i;
extern const gm_tmpl gm_tplr2c5vmkfj9df;
extern const gm_tmpl gm_tplslqhr3ac3ilc;
extern const gm_tmpl gm_tplua69gir871ue;
extern const gm_tmpl gm_tpluldhqdblqoav;
extern const gm_tmpl gm_tpluvp47iqcj4uv;
extern const gm_tmpl gm_tplveaglbhvc5ls;
extern const gm_type gm_tyo86ks9qkvt;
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
inline bool gm_eqkci3evs8m2(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)13) return gm_eqqa6gfa8omk(a + 4, b + 4);
    return true;
}
inline bool gm_eqqa6gfa8omk(const uint8_t *a, const uint8_t *b) {
    return GM_LD(int32_t, a) == GM_LD(int32_t, b);
}
inline __attribute__((aligned(4))) void gm_f_as_string_ueek2kh(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_as_string_ueek2kh F;
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)0ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t8);
            ((uint8_t *)&gm_l2)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            memset(&gm_l2, 0, sizeof gm_l2);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8rnfmstvlnko, 235, 45);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_as_table_njgivq6(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_as_table_njgivq6 F;
    gm_b16_8 gm_l1; /* entries */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)6ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_b16_8 t8 = gm_l1;
            GM_ST(uint8_t, (uint8_t *)&gm_l2 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l2 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l2 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l2), t8);
            ((uint8_t *)&gm_l2)[16] = 1;
            goto gm_lb1;
        }
gm_lb2:;
        {
            memset(&gm_l2, 0, sizeof gm_l2);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8rnfmstvlnko, 273, 45);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 24);
    goto gm_fdone;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n8lsnom(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n8lsnom F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 168)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_0cs85gs(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_extend_0cs85gs F;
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
        gm_tftb1odc739t5 t15 = gm_f_regrow_3cp9o8d(t12, t13, t14);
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
        GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t20 + (uintptr_t)t21 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
        gm_b16_8 t29 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t28)), GM_LD(void *, ((uint8_t *)&t29)), GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) * 1);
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
    GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t32 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_6gkpg0v(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_6gkpg0v F;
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
inline __attribute__((aligned(4))) void gm_f_format_04pispc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_04pispc F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh7dbt4gdrljc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(18));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplqf2cda88og0i), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_0t23jv4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0t23jv4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sebidnsgqg13d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplduhq10oq213m), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_3aass3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3aass3a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9r72jgd5hb05));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl80egqk8smgev), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_484p9e9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_484p9e9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1d982oimmu24));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplua69gir871ue), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_ane7f49(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ane7f49 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5dln0neuav6j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl34lim186g0fm), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_f6rro2t(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_g5opmgl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g5opmgl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sluaq8lcmp31d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0f11vet24cfp), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_g9g5b0g(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g9g5b0g F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svkl3ccbc9hel));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplr2c5vmkfj9df), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_hcca65h(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hcca65h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfbr39r30psvt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpli8aunvo88ks7), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_hum25d9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hum25d9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4bv7heri08lj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(23));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl8eifhruu514e), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_k399iof(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_k399iof F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqh06nbksvl8i));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(16));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpl69qlgb4nvkqp), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_kvsrtt1(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kvsrtt1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjlnsaoa4hibc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplbh7305mc9stu), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_lk5ln6l(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_lk5ln6l F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2dog0ijtvmd2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_f_format_eara94q((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplc47d0vivqs48), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_m2o7vq2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_m2o7vq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slgbfnvgul4q1));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplpodff9060oeo), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_nlu0p4d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nlu0p4d F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh09ul4fvjk00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(35));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpluldhqdblqoav), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_qvc703s(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qvc703s F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5url3si4frr2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplho1kg74nlm64), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_r8c6rs0(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r8c6rs0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s62t7qmf3ajh5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(68));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplf2fho9tvid0p), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_sa1940l(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_sa1940l F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_f_format_lo2svpj((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_archive_vibcvpj(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_archive_vibcvpj F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 21u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    void * t5 = gm_l0;
    {
        {
            uint8_t t6 = (uint8_t)(((((uint8_t *)t5) + 112))[16] != 0);
            if (t6) {
                goto gm_lb2;
            }
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 74, 54);
    }
gm_lb1:;
    uint8_t t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pfs7ocg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n8lsnom();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_1htqqaf(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_1htqqaf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_n8lsnom();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_cr2718s(t8, ((uint64_t)1ULL), t10);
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
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 168), ((uint8_t *)&F.l1), 168);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 168)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_t83rg2m(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_t83rg2m F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_3cp9o8d(t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_read_message_6p6ba86(void *env, gm_node *cx, gm_node *inst, gm_tj5jn79kq9pnm a0) {
    struct gm_fr_read_message_6p6ba86 F;
    gm_tj5jn79kq9pnm gm_l0; /* e */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tj5jn79kq9pnm t2 = gm_l0;
    gm_b16_8 t3 = gm_f_describe_read_error_uikkr59((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_3cp9o8d(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_3cp9o8d F;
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_cr2718s(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_cr2718s F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)168ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_sort_by_2q4cr01(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_2q4cr01 F;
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
    gm_f_introsort_atfr77p(t2, t3);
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
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_6gkpg0v), NULL, cx});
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_fdrfe6i F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_start_179crak(t2);
    gm_b16_8 t4 = gm_f_trim_end_6sjv6rg(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_5bn7867(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_5bn7867 F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_shoqerd2q4l99));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_tftb1odc739t5 t5 = gm_f_write_uqn5uk3(t2, t3, ((void *)&gm_tpl4npct6bth1c7), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_5cc70a8(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_5cc70a8 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_scn17gb24fbic));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tplslqhr3ac3ilc), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_6s6h7ts(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_6s6h7ts F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s827qun5pki1c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tpllcvau9l0fqcd), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_894ocpq(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_894ocpq F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssahfv3fs006c));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(9));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tplggcatbkggmn2), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_90msg31(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_90msg31 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_svi6c6nnkemmt));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tpl6f612gert49l), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_dp2uuhb(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_dp2uuhb F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_stl4dqpj6esk9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tpl2aca96qot4p8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_g32vbf8(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_g32vbf8 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_smtsfm57mr30u));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(23));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tpluvp47iqcj4uv), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_g6r6ugc(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_g6r6ugc F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0d8prec7uqsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_tftb1odc739t5 t4 = gm_f_write_isshs6q(t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl2g2o9ile1980), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_i42q2qm(void * a0, gm_t2lqu8jsj511d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_i42q2qm F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_ssu25mmrd1p46));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(39));
    gm_tftb1odc739t5 t5 = gm_f_write_buk3227(t2, t3, ((void *)&gm_tplgih8dfq5hun7), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_m0brg2a(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_m0brg2a F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sb0ri502n42ab));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(15));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tplnmm43n0jmcod), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_rv9cdbb(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_rv9cdbb F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0tjng49g04bk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(14));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tplveaglbhvc5ls), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_tlurko4(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_tlurko4 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s3o8vm6p6efhi));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(20));
    gm_tftb1odc739t5 t5 = gm_f_write_vq1ifl4(t2, t3, ((void *)&gm_tplbbsc15j8h2ga), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_u8qima9(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_u8qima9 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sln7cduaimh0h));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(13));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tpl2dnrl9bvc2hf), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_write_vt977k2(void * a0, gm_tnpifv20irnph a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_vt977k2 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s1tkkenmpa3aa));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_tftb1odc739t5 t5 = gm_f_write_jog5i62(t2, t3, ((void *)&gm_tpl6jo4mmkdq2l1), t4);
    F.ret = t5;
    goto gm_fret;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_3q58uai(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint8_t a1) {
    struct gm_fr_basic_string_3q58uai F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* multiline */
    uint32_t gm_l3; /* max_dq */
    uint32_t gm_l4; /* doubles */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* b */
    GM_STACK_CHECK(&F, 671u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l8;
    gm_tftb1odc739t5 gm_l9;
    gm_tftb1odc739t5 gm_l10;
    gm_tftb1odc739t5 gm_l11;
    gm_tftb1odc739t5 gm_l12;
    gm_tftb1odc739t5 gm_l13;
    gm_tftb1odc739t5 gm_l14;
    gm_tftb1odc739t5 gm_l15;
    gm_tftb1odc739t5 gm_l16;
    gm_tftb1odc739t5 gm_l17;
    uint8_t gm_l18;
    gm_tftb1odc739t5 gm_l19;
    gm_tftb1odc739t5 gm_l20;
    gm_b16_8 gm_l21;
    gm_tftb1odc739t5 gm_l22;
    gm_trqfvmjtt4sij t17;
    gm_f_list_uvfu1k1((void *)&t17, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t17;
    void * t18 = (void *)((uint8_t *)&F.l2);
    uint8_t t19 = gm_l1;
    if (t19) {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s8rm42n03sfss));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(3));
        gm_l8 = t20;
    } else {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sb54ui2amic32));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
        gm_l8 = t21;
    }
    gm_b16_8 t22 = gm_l8;
    gm_tftb1odc739t5 t23 = gm_f_extend_0cs85gs(t18, t22);
    gm_l9 = t23;
    uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (!t24) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l9) + 1, gm_srcu4ee17t4impf, 141, 5);
    uint8_t t25 = gm_l1;
    if (t25) {
        gm_l3 = ((uint32_t)2ULL);
    } else {
        gm_l3 = ((uint32_t)0ULL);
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t26 = gm_l0;
    gm_l5 = t26;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l6;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t32 = gm_l6;
                {
                    {
                        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t30) + (uintptr_t)t32 * 1));
                        gm_l7 = t33;
                        uint8_t t34 = gm_l7;
                        uint8_t t35 = ((t34 == ((uint8_t)34ULL)));
                        if (t35) {
                            uint32_t t36 = gm_l4;
                            uint32_t r37; bool o38 = __builtin_add_overflow(t36, ((uint32_t)1ULL), &r37);
                            if (o38) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 146, 13);
                            uint32_t t39 = r37;
                            gm_l4 = t39;
                        } else {
                            gm_l4 = ((uint32_t)0ULL);
                        }
                        {
                            {
                                uint8_t t40 = gm_l7;
                                uint8_t t41 = ((t40 == ((uint8_t)34ULL)));
                                if (!t41) {
                                    goto gm_lb7;
                                }
                                uint32_t t42 = gm_l4;
                                uint32_t t43 = gm_l3;
                                uint8_t t44 = (t42 > t43);
                                if (!t44) {
                                    goto gm_lb7;
                                }
                                void * t45 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t46;
                                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(2));
                                gm_tftb1odc739t5 t47 = gm_f_extend_0cs85gs(t45, t46);
                                gm_l10 = t47;
                                uint8_t t48 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                                if (!t48) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l10) + 1, gm_srcu4ee17t4impf, 151, 13);
                                gm_l4 = ((uint32_t)0ULL);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    uint8_t t49 = gm_l7;
                                    uint8_t t50 = ((t49 == ((uint8_t)8ULL)));
                                    if (!t50) {
                                        goto gm_lb9;
                                    }
                                    void * t51 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t52;
                                    GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s0g8veu8021ch));
                                    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
                                    gm_tftb1odc739t5 t53 = gm_f_extend_0cs85gs(t51, t52);
                                    gm_l11 = t53;
                                    uint8_t t54 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                                    if (!t54) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l11) + 1, gm_srcu4ee17t4impf, 155, 22);
                                    goto gm_lb8;
                                }
gm_lb9:;
                                {
                                    uint8_t t55 = gm_l7;
                                    uint8_t t56 = ((t55 == ((uint8_t)9ULL)));
                                    if (!t56) {
                                        goto gm_lb10;
                                    }
                                    void * t57 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t58;
                                    GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s22g482qk7a40));
                                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(2));
                                    gm_tftb1odc739t5 t59 = gm_f_extend_0cs85gs(t57, t58);
                                    gm_l12 = t59;
                                    uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                                    if (!t60) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 1, gm_srcu4ee17t4impf, 156, 25);
                                    goto gm_lb8;
                                }
gm_lb10:;
                                {
                                    uint8_t t61 = gm_l7;
                                    uint8_t t62 = ((t61 == ((uint8_t)10ULL)));
                                    if (!t62) {
                                        goto gm_lb11;
                                    }
                                    uint8_t t63 = gm_l1;
                                    if (t63) {
                                        void * t64 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t65 = gm_l7;
                                        gm_tftb1odc739t5 t66 = gm_f_push_t83rg2m(t64, t65);
                                        gm_l13 = t66;
                                        uint8_t t67 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                                        if (!t67) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l13) + 1, gm_srcu4ee17t4impf, 157, 40);
                                    } else {
                                        void * t68 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t69;
                                        GM_ST(void *, (uint8_t *)&t69, (void *)(gm_s6gt8b7hsisgu));
                                        GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(2));
                                        gm_tftb1odc739t5 t70 = gm_f_extend_0cs85gs(t68, t69);
                                        gm_l14 = t70;
                                        uint8_t t71 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                        if (!t71) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l14) + 1, gm_srcu4ee17t4impf, 157, 62);
                                    }
                                    goto gm_lb8;
                                }
gm_lb11:;
                                {
                                    uint8_t t72 = gm_l7;
                                    uint8_t t73 = ((t72 == ((uint8_t)12ULL)));
                                    if (!t73) {
                                        goto gm_lb12;
                                    }
                                    void * t74 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t75;
                                    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_spchsf3taendr));
                                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(2));
                                    gm_tftb1odc739t5 t76 = gm_f_extend_0cs85gs(t74, t75);
                                    gm_l15 = t76;
                                    uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                    if (!t77) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srcu4ee17t4impf, 158, 23);
                                    goto gm_lb8;
                                }
gm_lb12:;
                                {
                                    uint8_t t78 = gm_l7;
                                    uint8_t t79 = ((t78 == ((uint8_t)13ULL)));
                                    if (!t79) {
                                        goto gm_lb13;
                                    }
                                    void * t80 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_s9cb6j5ok7bdk));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(2));
                                    gm_tftb1odc739t5 t82 = gm_f_extend_0cs85gs(t80, t81);
                                    gm_l16 = t82;
                                    uint8_t t83 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                                    if (!t83) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 1, gm_srcu4ee17t4impf, 159, 25);
                                    goto gm_lb8;
                                }
gm_lb13:;
                                {
                                    uint8_t t84 = gm_l7;
                                    uint8_t t85 = ((t84 == ((uint8_t)92ULL)));
                                    if (!t85) {
                                        goto gm_lb14;
                                    }
                                    void * t86 = (void *)((uint8_t *)&F.l2);
                                    gm_b16_8 t87;
                                    GM_ST(void *, (uint8_t *)&t87, (void *)(gm_s3p8gug7bvl1p));
                                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(2));
                                    gm_tftb1odc739t5 t88 = gm_f_extend_0cs85gs(t86, t87);
                                    gm_l17 = t88;
                                    uint8_t t89 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                    if (!t89) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 1, gm_srcu4ee17t4impf, 160, 25);
                                    goto gm_lb8;
                                }
gm_lb14:;
                                {
                                    uint8_t t90 = gm_l7;
                                    uint8_t t91 = (t90 <= ((uint8_t)31ULL));
                                    if (t91) {
                                        gm_l18 = ((uint8_t)1);
                                    } else {
                                        uint8_t t92 = gm_l7;
                                        uint8_t t93 = ((t92 == ((uint8_t)127ULL)));
                                        gm_l18 = t93;
                                    }
                                    uint8_t t94 = gm_l18;
                                    if (t94) {
                                        void * t95 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t96 = gm_l7;
                                        gm_t9qkh0rsooc8d t97;
                                        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), t96);
                                        gm_tftb1odc739t5 t98 = gm_f_write_5bn7867(t95, t97);
                                        gm_l19 = t98;
                                        uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                                        if (!t99) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l19) + 1, gm_srcu4ee17t4impf, 161, 50);
                                    } else {
                                        void * t100 = (void *)((uint8_t *)&F.l2);
                                        uint8_t t101 = gm_l7;
                                        gm_tftb1odc739t5 t102 = gm_f_push_t83rg2m(t100, t101);
                                        gm_l20 = t102;
                                        uint8_t t103 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                                        if (!t103) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 1, gm_srcu4ee17t4impf, 161, 86);
                                    }
                                    goto gm_lb8;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 154, 13);
                            }
gm_lb8:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 144, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t104 = gm_l6;
            uint64_t r105; bool o106 = __builtin_add_overflow(t104, ((uint64_t)1ULL), &r105);
            uint64_t t107 = r105;
            gm_l6 = t107;
        }
    }
gm_lb1:;
    void * t108 = (void *)((uint8_t *)&F.l2);
    uint8_t t109 = gm_l1;
    if (t109) {
        gm_b16_8 t110;
        GM_ST(void *, (uint8_t *)&t110, (void *)(gm_s8rm42n03sfss));
        GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(3));
        gm_l21 = t110;
    } else {
        gm_b16_8 t111;
        GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sb54ui2amic32));
        GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(1));
        gm_l21 = t111;
    }
    gm_b16_8 t112 = gm_l21;
    gm_tftb1odc739t5 t113 = gm_f_extend_0cs85gs(t108, t112);
    gm_l22 = t113;
    uint8_t t114 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
    if (!t114) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srcu4ee17t4impf, 165, 5);
    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
    F.ret = t116;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_basic_string_ml_n90kq9h(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_basic_string_ml_n90kq9h F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* body */
    GM_STACK_CHECK(&F, 282u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5ogmjn0ml54c gm_l2;
    gm_tabb710d9mq2e gm_l3;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_basic_string_3q58uai((void *)NULL, cx, NULL, t2, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    gm_t5ogmjn0ml54c t5 = GM_CONV(gm_t5ogmjn0ml54c, gm_f_string_metrics_otdg4n0(t4));
    gm_l2 = t5;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 10));
    if (t6) {
        void * t7 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t9 = (uintptr_t)((uint64_t)3ULL);
        uint64_t t10 = (uintptr_t)t8;
        if (t9 > t10 || t10 > (uintptr_t)t8) gm_trap_slice(t9, t10, t8, gm_srcu4ee17t4impf, 186, 41);
        uint64_t t11 = ((uintptr_t)t8) - (uintptr_t)((uint64_t)3ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)3ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_f_format_m2o7vq2((void *)&gm_l3, (void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (!t14) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l3) + 8, gm_srcu4ee17t4impf, 186, 16);
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
        F.ret = t16;
        goto gm_fret;
    }
    gm_b16_8 t17 = gm_l1;
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_check_package_hgpf1l9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_package_hgpf1l9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* problem */
    gm_b16_8 gm_l2; /* url */
    gm_b16_8 gm_l3; /* problem */
    gm_b16_8 gm_l4; /* s */
    gm_b16_8 gm_l5; /* a */
    uint8_t gm_l6; /* hex */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint8_t gm_l9; /* c */
    uint8_t gm_l10; /* <tmp> */
    uint8_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 1143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    gm_th2lqbo77pvsc gm_l14;
    gm_tabb710d9mq2e gm_l15;
    gm_tabb710d9mq2e gm_l16;
    gm_tabb710d9mq2e gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    uint8_t gm_l22;
    gm_tabb710d9mq2e gm_l23;
    gm_tabb710d9mq2e gm_l24;
    {
        {
            {
                void * t15 = gm_l0;
                gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)t15));
                gm_b16_8 t17;
                GM_ST(void *, (uint8_t *)&t17, (void *)(gm_snqvo5bgc2fch));
                GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(7));
                gm_f_name_problem_6r4mp11((void *)&gm_l12, (void *)NULL, cx, NULL, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
            gm_l1 = t19;
            {
                gm_b16_8 t20 = gm_l1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t20);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t21 = gm_l0;
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 16));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s2j8t1jqamft8));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
        gm_f_strip_prefix_b4949s8((void *)&gm_l13, t22, t23);
    }
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
    if (t24) {
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l13));
        gm_l2 = t25;
    } else {
        void * t26 = gm_l0;
        gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t26) + 16));
        gm_l2 = t27;
    }
    {
        {
            {
                gm_b16_8 t28 = gm_l2;
                gm_f_url_problem_38kdh3a((void *)&gm_l14, (void *)NULL, cx, NULL, t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
            gm_l3 = t30;
            {
                void * t31 = gm_l0;
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
                gm_b16_8 t33 = gm_l3;
                gm_t6j6smj7qoctu t34;
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t32);
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 16), t33);
                gm_f_format_k399iof((void *)&gm_l15, (void *)NULL, cx, NULL, &t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
            if (!t35) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 8, gm_srcu4ee17t4impf, 48, 51);
            {
                gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t37);
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            void * t38 = gm_l0;
            uint8_t t39 = (uint8_t)(((((uint8_t *)t38) + 32))[16] != 0);
            if (!t39) {
                goto gm_lb6;
            }
            gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)t38) + 32));
            gm_l4 = t40;
            gm_b16_8 t41 = gm_l4;
            uint8_t t42 = gm_f_is_subdir_sjdvkdc((void *)NULL, cx, NULL, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t43 = (uint8_t)!t42;
            if (t43) {
                {
                    void * t44 = gm_l0;
                    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)t44));
                    gm_tnpifv20irnph t46;
                    GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t45);
                    gm_f_format_r8c6rs0((void *)&gm_l16, (void *)NULL, cx, NULL, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t47 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                if (!t47) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 8, gm_srcu4ee17t4impf, 51, 21);
                {
                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                    gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t49);
                    goto gm_fdone;
                }
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    {
        {
            void * t50 = gm_l0;
            uint8_t t51 = (uint8_t)(((((uint8_t *)t50) + 112))[16] != 0);
            if (!t51) {
                goto gm_lb8;
            }
            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t50) + 112));
            gm_l5 = t52;
            gm_b16_8 t53 = gm_l5;
            uint8_t t54 = gm_f_is_sha256_3g83n88(t53);
            uint8_t t55 = (uint8_t)!t54;
            if (t55) {
                {
                    void * t56 = gm_l0;
                    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)t56));
                    gm_tnpifv20irnph t58;
                    GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t57);
                    gm_f_format_g5opmgl((void *)&gm_l17, (void *)NULL, cx, NULL, t58);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t59 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                if (!t59) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 8, gm_srcu4ee17t4impf, 56, 21);
                {
                    gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l17) + 8));
                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t61);
                    goto gm_fdone;
                }
            }
            goto gm_lb7;
        }
gm_lb8:;
        gm_l6 = ((uint8_t)1);
        void * t62 = gm_l0;
        gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)t62) + 96));
        gm_l7 = t63;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t64 = gm_l8;
                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t66 = (t64 < t65);
                if (!t66) {
                    goto gm_lb9;
                }
                {
                    void * t67 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t69 = gm_l8;
                    {
                        {
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)t67) + (uintptr_t)t69 * 1));
                            gm_l9 = t70;
                            uint8_t t71 = gm_l9;
                            gm_l10 = t71;
                            uint8_t t72 = gm_l10;
                            uint8_t t73 = (((uint8_t)48ULL) <= t72);
                            if (t73) {
                                uint8_t t74 = gm_l10;
                                uint8_t t75 = (t74 <= ((uint8_t)57ULL));
                                gm_l19 = t75;
                            } else {
                                gm_l19 = ((uint8_t)0);
                            }
                            uint8_t t76 = gm_l19;
                            if (t76) {
                                gm_l18 = ((uint8_t)1);
                            } else {
                                uint8_t t77 = gm_l9;
                                gm_l11 = t77;
                                uint8_t t78 = gm_l11;
                                uint8_t t79 = (((uint8_t)97ULL) <= t78);
                                if (t79) {
                                    uint8_t t80 = gm_l11;
                                    uint8_t t81 = (t80 <= ((uint8_t)102ULL));
                                    gm_l20 = t81;
                                } else {
                                    gm_l20 = ((uint8_t)0);
                                }
                                uint8_t t82 = gm_l20;
                                gm_l18 = t82;
                            }
                            uint8_t t83 = gm_l18;
                            uint8_t t84 = (uint8_t)!t83;
                            if (t84) {
                                gm_l6 = ((uint8_t)0);
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 60, 9);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t85 = gm_l8;
                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
                uint64_t t88 = r86;
                gm_l8 = t88;
            }
        }
gm_lb9:;
        uint8_t t89 = gm_l6;
        if (t89) {
            void * t90 = gm_l0;
            uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t90) + 96) + 8));
            uint8_t t92 = ((t91 == ((uint64_t)40ULL)));
            if (t92) {
                gm_l22 = ((uint8_t)1);
            } else {
                void * t93 = gm_l0;
                uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t93) + 96) + 8));
                uint8_t t95 = ((t94 == ((uint64_t)64ULL)));
                gm_l22 = t95;
            }
            uint8_t t96 = gm_l22;
            gm_l21 = t96;
        } else {
            gm_l21 = ((uint8_t)0);
        }
        uint8_t t97 = gm_l21;
        uint8_t t98 = (uint8_t)!t97;
        if (t98) {
            {
                void * t99 = gm_l0;
                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)t99));
                gm_tnpifv20irnph t101;
                GM_ST(gm_b16_8, ((uint8_t *)&t101 + 0), t100);
                gm_f_format_0t23jv4((void *)&gm_l23, (void *)NULL, cx, NULL, t101);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t102 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
            if (!t102) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 8, gm_srcu4ee17t4impf, 64, 21);
            {
                gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l23) + 8));
                gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t104);
                goto gm_fdone;
            }
        }
    }
gm_lb7:;
    void * t105 = gm_l0;
    gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)t105) + 136));
    uint8_t t107 = gm_f_is_sha256_3g83n88(t106);
    uint8_t t108 = (uint8_t)!t107;
    if (t108) {
        {
            void * t109 = gm_l0;
            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)t109));
            gm_tnpifv20irnph t111;
            GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t110);
            gm_f_format_qvc703s((void *)&gm_l24, (void *)NULL, cx, NULL, t111);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
        if (!t112) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l24) + 8, gm_srcu4ee17t4impf, 68, 17);
        {
            gm_b16_8 t113 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 8));
            gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t114);
            goto gm_fdone;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_display_version_94faa6b(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_display_version_94faa6b F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* a */
    gm_b16_8 gm_l2; /* hash */
    gm_b16_8 gm_l3; /* v */
    GM_STACK_CHECK(&F, 704u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    uint64_t gm_l5;
    gm_tabb710d9mq2e gm_l6;
    gm_tabb710d9mq2e gm_l7;
    uint64_t gm_l8;
    gm_tabb710d9mq2e gm_l9;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = (uint8_t)(((((uint8_t *)t6) + 112))[16] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 112));
            gm_l1 = t8;
            {
                gm_b16_8 t9 = gm_l1;
                gm_b16_8 t10;
                GM_ST(void *, (uint8_t *)&t10, (void *)(gm_son0j0k0t10ro));
                GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(7));
                gm_f_strip_prefix_b4949s8((void *)&gm_l4, t9, t10);
            }
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (t11) {
                gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                gm_l2 = t12;
            } else {
                gm_b16_8 t13 = gm_l1;
                gm_l2 = t13;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t17 = (t16 < ((uint64_t)12ULL));
                if (t17) {
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_l5 = t18;
                } else {
                    gm_l5 = ((uint64_t)12ULL);
                }
                uint64_t t19 = gm_l5;
                uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t21 = (uintptr_t)t19;
                if (t20 > t21 || t21 > (uintptr_t)t15) gm_trap_slice(t20, t21, t15, gm_srcu4ee17t4impf, 80, 41);
                uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t14 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                gm_tnpifv20irnph t24;
                GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
                gm_f_format_ane7f49((void *)&gm_l6, (void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
            if (!t25) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l6) + 8, gm_srcu4ee17t4impf, 80, 16);
            gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
            gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
            F.ret = t27;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t28 = gm_l0;
            uint8_t t29 = (uint8_t)(((((uint8_t *)t28) + 56))[16] != 0);
            if (!t29) {
                goto gm_lb4;
            }
            gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t28) + 56));
            gm_l3 = t30;
            gm_b16_8 t31 = gm_l3;
            gm_tnpifv20irnph t32;
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t31);
            gm_f_format_hcca65h((void *)&gm_l7, (void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (!t33) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l7) + 8, gm_srcu4ee17t4impf, 82, 32);
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
            F.ret = t35;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t36 = gm_l0;
        gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)t36) + 80));
        void * t38 = gm_l0;
        void * t39 = GM_LD(void *, (((uint8_t *)t38) + 96));
        uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 96) + 8));
        void * t41 = gm_l0;
        uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)t41) + 96) + 8));
        uint8_t t43 = (t42 < ((uint64_t)12ULL));
        if (t43) {
            void * t44 = gm_l0;
            uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t44) + 96) + 8));
            gm_l8 = t45;
        } else {
            gm_l8 = ((uint64_t)12ULL);
        }
        uint64_t t46 = gm_l8;
        uint64_t t47 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t48 = (uintptr_t)t46;
        if (t47 > t48 || t48 > (uintptr_t)t40) gm_trap_slice(t47, t48, t40, gm_srcu4ee17t4impf, 83, 47);
        uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t50;
        GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t39 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
        gm_t6j6smj7qoctu t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t37);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t50);
        gm_f_format_kvsrtt1((void *)&gm_l9, (void *)NULL, cx, NULL, &t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t52 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (!t52) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l9) + 8, gm_srcu4ee17t4impf, 83, 12);
    gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
    gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
    F.ret = t54;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_find_locked_83oh60j(void *gm_out, void * a0, gm_b16_8 a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_locked_83oh60j F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* url */
    gm_th2lqbo77pvsc gm_l2; /* subdir */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 403u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t9 = gm_l0;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
    gm_l3 = t10;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l4;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t14) + (uintptr_t)t16 * 168), 168);
                        {
                            {
                                gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
                                gm_b16_8 t18 = gm_l1;
                                uint8_t t19 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t18)));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                {
                                    gm_th2lqbo77pvsc t20 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l5) + 32));
                                    gm_th2lqbo77pvsc t21 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)a2));
                                    uint8_t t22 = (gm_eq0ogca82g1f(((uint8_t *)&t20), ((uint8_t *)&t21)));
                                    if (!t22) {
                                        goto gm_lb7;
                                    }
                                }
                                {
                                    gm_ts1nru0t7g7aj t23 = GM_LD(gm_ts1nru0t7g7aj, ((uint8_t *)&F.l5));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out) + 169, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out) + 170, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out) + 172, 0);
                                    GM_ST(gm_ts1nru0t7g7aj, ((uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out)), t23);
                                    ((uint8_t *)&(*(gm_tie69pa8pplgc *)gm_out))[168] = 1;
                                    goto gm_fdone;
                                }
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 92, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l4;
            uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
            uint64_t t27 = r25;
            gm_l4 = t27;
        }
    }
gm_lb1:;
    memset(&(*(gm_tie69pa8pplgc *)gm_out), 0, sizeof (*(gm_tie69pa8pplgc *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tie69pa8pplgc gm_f_find_locked_83oh60j_c(void * a0, gm_b16_8 a1, gm_th2lqbo77pvsc a2) { gm_tie69pa8pplgc gm_r; gm_f_find_locked_83oh60j(&gm_r, a0, a1, &a2); return gm_r; }
extern __attribute__((aligned(4))) uint8_t gm_f_is_archive_vibcvpj(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_sha256_3g83n88(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_sha256_3g83n88 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* h */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 234u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_son0j0k0t10ro));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
    gm_f_strip_prefix_b4949s8((void *)&gm_l7, t7, t8);
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l1 = t10;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (!(t11 == ((uint64_t)64ULL)));
    if (t12) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t13 = gm_l1;
    gm_l2 = t13;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l3;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t19 = gm_l3;
                {
                    {
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                        gm_l4 = t20;
                        uint8_t t21 = gm_l4;
                        gm_l5 = t21;
                        uint8_t t22 = gm_l5;
                        uint8_t t23 = (((uint8_t)48ULL) <= t22);
                        if (t23) {
                            uint8_t t24 = gm_l5;
                            uint8_t t25 = (t24 <= ((uint8_t)57ULL));
                            gm_l9 = t25;
                        } else {
                            gm_l9 = ((uint8_t)0);
                        }
                        uint8_t t26 = gm_l9;
                        if (t26) {
                            gm_l8 = ((uint8_t)1);
                        } else {
                            uint8_t t27 = gm_l4;
                            gm_l6 = t27;
                            uint8_t t28 = gm_l6;
                            uint8_t t29 = (((uint8_t)97ULL) <= t28);
                            if (t29) {
                                uint8_t t30 = gm_l6;
                                uint8_t t31 = (t30 <= ((uint8_t)102ULL));
                                gm_l10 = t31;
                            } else {
                                gm_l10 = ((uint8_t)0);
                            }
                            uint8_t t32 = gm_l10;
                            gm_l8 = t32;
                        }
                        uint8_t t33 = gm_l8;
                        uint8_t t34 = (uint8_t)!t33;
                        if (t34) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 37, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t35 = gm_l3;
            uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)1ULL), &r36);
            uint64_t t38 = r36;
            gm_l3 = t38;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_option_less_72r3i7m F;
    gm_th2lqbo77pvsc gm_l0; /* a */
    gm_th2lqbo77pvsc gm_l1; /* b */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l4;
    uint8_t t5 = (uint8_t)((((uint8_t *)a0))[16] != 0);
    if (t5) {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)a0));
        gm_l2 = t6;
    } else {
        {
            {
                uint8_t t7 = (uint8_t)((((uint8_t *)a1))[16] != 0);
                if (t7) {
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
            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 203, 24);
        }
gm_lb1:;
        uint8_t t8 = gm_l4;
        F.ret = t8;
        goto gm_fret;
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)a1))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_l3 = t10;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l2;
    gm_b16_8 t12 = gm_l3;
    uint8_t t13 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t11), ((uint8_t *)&t12));
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m_c(gm_th2lqbo77pvsc a0, gm_th2lqbo77pvsc a1) { return gm_f_option_less_72r3i7m(&a0, &a1); }
inline __attribute__((aligned(4))) uint8_t gm_f_package_less_4m46djp(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_package_less_4m46djp F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (!gm_eq0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5)));
    if (t6) {
        void * t7 = gm_l0;
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
        void * t9 = gm_l1;
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
        uint8_t t11 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t8), ((uint8_t *)&t10));
        F.ret = t11;
        goto gm_fret;
    }
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 16));
    void * t14 = gm_l1;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 16));
    uint8_t t16 = (!gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t15)));
    if (t16) {
        void * t17 = gm_l0;
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 16));
        void * t19 = gm_l1;
        gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t19) + 16));
        uint8_t t21 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t18), ((uint8_t *)&t20));
        F.ret = t21;
        goto gm_fret;
    }
    {
        void * t22 = gm_l0;
        void * t23 = gm_l1;
        uint8_t t24 = gm_f_option_less_72r3i7m(&(*(gm_th2lqbo77pvsc *)(((uint8_t *)t22) + 32)), &(*(gm_th2lqbo77pvsc *)(((uint8_t *)t23) + 32)));
        F.ret = t24;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_package_string_rn5sliu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_package_string_rn5sliu F;
    gm_b16_8 gm_l0; /* t */
    gm_b16_8 gm_l1; /* key */
    GM_STACK_CHECK(&F, 420u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tc5kq8ijf8v7q gm_l3;
    gm_tabb710d9mq2e gm_l4;
    gm_t3ujhu6qph7de gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_tabb710d9mq2e gm_l7;
    {
        gm_b16_8 t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_f_find_2uh93hs((void *)&gm_l3, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
    } else {
        {
            gm_b16_8 t5 = gm_l1;
            gm_tnpifv20irnph t6;
            GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
            gm_f_format_nlu0p4d((void *)&gm_l4, (void *)NULL, cx, NULL, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (!t7) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l4) + 8, gm_srcu4ee17t4impf, 243, 41);
        {
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t9);
            goto gm_fdone;
        }
    }
    {
        gm_ts70rdvc2i1hf t10 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l2) + 16));
        gm_f_as_string_ueek2kh((void *)&gm_l6, &t10);
    }
    uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
    if (t11) {
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
        GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
        ((uint8_t *)&gm_l5)[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t12);
    } else {
        {
            gm_b16_8 t13 = gm_l1;
            gm_tnpifv20irnph t14;
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t13);
            gm_f_format_nlu0p4d((void *)&gm_l7, (void *)NULL, cx, NULL, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (!t15) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l7) + 8, gm_srcu4ee17t4impf, 244, 42);
        {
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
            ((uint8_t *)&gm_l5)[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t17);
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l5), 24);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_error_ghm43oi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_parse_error_ghm43oi F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* n */
    uint64_t gm_l4; /* nl */
    uint64_t gm_l5; /* end */
    gm_b16_8 gm_l6; /* shown */
    gm_b16_8 gm_l7; /* num */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    GM_STACK_CHECK(&F, 1004u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l15;
    gm_tabb710d9mq2e gm_l16;
    gm_tftb1odc739t5 gm_l17;
    gm_tftb1odc739t5 gm_l18;
    gm_tftb1odc739t5 gm_l19;
    gm_tftb1odc739t5 gm_l20;
    gm_tftb1odc739t5 gm_l21;
    gm_tftb1odc739t5 gm_l22;
    gm_tftb1odc739t5 gm_l23;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)1ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l3;
            uint64_t t24 = GM_LD(uint64_t, ((uint8_t *)a1));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t28 = gm_l2;
                uint64_t t29 = (uintptr_t)t28;
                uint64_t t30 = (uintptr_t)t27;
                if (t29 > t30 || t30 > (uintptr_t)t27) gm_trap_slice(t29, t30, t27, gm_srcu4ee17t4impf, 253, 24);
                uint64_t t31 = ((uintptr_t)t27) - (uintptr_t)t28;
                gm_b16_8 t32;
                GM_ST(void *, (uint8_t *)&t32, (void *)(((uint8_t *)t26 + (uintptr_t)t28 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(t31));
                gm_b16_8 t33;
                GM_ST(void *, (uint8_t *)&t33, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(1));
                gm_tf5srh4mp4b3i t34 = gm_f_find_nab29co(t32, t33);
                gm_l15 = t34;
                uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l15))[8] != 0);
                if (t35) {
                    uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                    gm_l4 = t36;
                } else {
                    goto gm_lb1;
                }
                uint64_t t37 = gm_l2;
                uint64_t t38 = gm_l4;
                uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                if (o40) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 254, 18);
                uint64_t t41 = r39;
                uint64_t r42; bool o43 = __builtin_add_overflow(t37, t41, &r42);
                if (o43) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 254, 9);
                uint64_t t44 = r42;
                gm_l2 = t44;
                uint64_t t45 = gm_l3;
                uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
                if (o47) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 255, 9);
                uint64_t t48 = r46;
                gm_l3 = t48;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t49 = gm_l2;
    gm_l5 = t49;
    {
        for (;;) {
            uint64_t t50 = gm_l5;
            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t52 = (t50 < t51);
            if (!t52) {
                goto gm_lb4;
            }
            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t55 = gm_l5;
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)t55 * 1));
            uint8_t t57 = (!(t56 == ((uint8_t)10ULL)));
            if (!t57) {
                goto gm_lb4;
            }
            {
                uint64_t t58 = gm_l5;
                uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                if (o60) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 258, 54);
                uint64_t t61 = r59;
                gm_l5 = t61;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t64 = gm_l2;
    uint64_t t65 = gm_l5;
    uint64_t t66 = (uintptr_t)t64;
    uint64_t t67 = (uintptr_t)t65;
    if (t66 > t67 || t67 > (uintptr_t)t63) gm_trap_slice(t66, t67, t63, gm_srcu4ee17t4impf, 259, 14);
    uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)t64;
    gm_b16_8 t69;
    GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t62 + (uintptr_t)t64 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
    gm_l6 = t69;
    {
        uint64_t t70 = GM_LD(uint64_t, ((uint8_t *)a1));
        gm_t4ce0jd3tdro4 t71;
        GM_ST(uint64_t, ((uint8_t *)&t71 + 0), t70);
        gm_f_format_sa1940l((void *)&gm_l16, (void *)NULL, cx, NULL, t71);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (!t72) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 8, gm_srcu4ee17t4impf, 260, 12);
    gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
    gm_l7 = t73;
    {
        gm_trqfvmjtt4sij t74;
        gm_f_list_uvfu1k1((void *)&t74, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t74;
    }
    void * t75 = (void *)((uint8_t *)&F.l8);
    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)a1));
    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_t2lqu8jsj511d t78;
    GM_ST(uint64_t, ((uint8_t *)&t78 + 0), t76);
    GM_ST(uint64_t, ((uint8_t *)&t78 + 8), t77);
    gm_tftb1odc739t5 t79 = gm_f_write_i42q2qm(t75, t78);
    gm_l17 = t79;
    uint8_t t80 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (!t80) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 1, gm_srcu4ee17t4impf, 262, 5);
    gm_l10 = ((uint64_t)0ULL);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l9 = t81;
    {
        for (;;) {
            uint64_t t82 = gm_l10;
            uint64_t t83 = gm_l9;
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb7;
            }
            {
                {
                    {
                        void * t85 = (void *)((uint8_t *)&F.l8);
                        gm_tftb1odc739t5 t86 = gm_f_push_t83rg2m(t85, ((uint8_t)32ULL));
                        gm_l18 = t86;
                        uint8_t t87 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                        if (!t87) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l18) + 1, gm_srcu4ee17t4impf, 263, 27);
                        goto gm_lb10;
                    }
gm_lb11:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 263, 5);
                }
gm_lb10:;
            }
gm_lb9:;
            uint64_t t88 = gm_l10;
            uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
            uint64_t t91 = r89;
            gm_l10 = t91;
        }
    }
gm_lb7:;
    {
        void * t92 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t93 = gm_l7;
        gm_b16_8 t94 = gm_l6;
        gm_t6j6smj7qoctu t95;
        GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t93);
        GM_ST(gm_b16_8, ((uint8_t *)&t95 + 16), t94);
        gm_tftb1odc739t5 t96 = gm_f_write_g6r6ugc(t92, &t95);
        gm_l19 = t96;
    }
    uint8_t t97 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
    if (!t97) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l19) + 1, gm_srcu4ee17t4impf, 264, 5);
    gm_l12 = ((uint64_t)0ULL);
    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    gm_l11 = t98;
    {
        for (;;) {
            uint64_t t99 = gm_l12;
            uint64_t t100 = gm_l11;
            uint8_t t101 = (t99 < t100);
            if (!t101) {
                goto gm_lb12;
            }
            {
                {
                    {
                        void * t102 = (void *)((uint8_t *)&F.l8);
                        gm_tftb1odc739t5 t103 = gm_f_push_t83rg2m(t102, ((uint8_t)32ULL));
                        gm_l20 = t103;
                        uint8_t t104 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (!t104) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 1, gm_srcu4ee17t4impf, 265, 27);
                        goto gm_lb15;
                    }
gm_lb16:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 265, 5);
                }
gm_lb15:;
            }
gm_lb14:;
            uint64_t t105 = gm_l12;
            uint64_t r106; bool o107 = __builtin_add_overflow(t105, ((uint64_t)1ULL), &r106);
            uint64_t t108 = r106;
            gm_l12 = t108;
        }
    }
gm_lb12:;
    void * t109 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t110;
    GM_ST(void *, (uint8_t *)&t110, (void *)(gm_shde4bsckk9mt));
    GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(3));
    gm_tftb1odc739t5 t111 = gm_f_extend_0cs85gs(t109, t110);
    gm_l21 = t111;
    uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (!t112) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 1, gm_srcu4ee17t4impf, 266, 5);
    gm_l14 = ((uint64_t)1ULL);
    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_l13 = t113;
    {
        for (;;) {
            uint64_t t114 = gm_l14;
            uint64_t t115 = gm_l13;
            uint8_t t116 = (t114 < t115);
            if (!t116) {
                goto gm_lb17;
            }
            {
                {
                    {
                        void * t117 = (void *)((uint8_t *)&F.l8);
                        gm_tftb1odc739t5 t118 = gm_f_push_t83rg2m(t117, ((uint8_t)32ULL));
                        gm_l22 = t118;
                        uint8_t t119 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                        if (!t119) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srcu4ee17t4impf, 267, 25);
                        goto gm_lb20;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 267, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t120 = gm_l14;
            uint64_t r121; bool o122 = __builtin_add_overflow(t120, ((uint64_t)1ULL), &r121);
            uint64_t t123 = r121;
            gm_l14 = t123;
        }
    }
gm_lb17:;
    void * t124 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
    gm_tnpifv20irnph t126;
    GM_ST(gm_b16_8, ((uint8_t *)&t126 + 0), t125);
    gm_tftb1odc739t5 t127 = gm_f_write_6s6h7ts(t124, t126);
    gm_l23 = t127;
    uint8_t t128 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
    if (!t128) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 1, gm_srcu4ee17t4impf, 268, 5);
    gm_b16_8 t129 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
    gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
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
__attribute__((aligned(4))) void gm_f_parse_lock_87bbbka(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_lock_87bbbka F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    gm_b16_8 gm_l2; /* doc */
    int64_t gm_l5; /* v */
    gm_b16_8 gm_l7; /* items */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l11; /* t */
    gm_b16_8 gm_l12; /* source */
    gm_th2lqbo77pvsc gm_l13; /* archive */
    gm_b16_8 gm_l15; /* url */
    gm_b16_8 gm_l16; /* u */
    gm_b16_8 gm_l17; /* reference */
    gm_b16_8 gm_l18; /* rev */
    gm_b16_8 gm_l21; /* ds */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_b16_8 gm_l25; /* s */
    gm_th2lqbo77pvsc gm_l26; /* subdir */
    gm_th2lqbo77pvsc gm_l28; /* version */
    gm_b16_8 gm_l30; /* name */
    gm_b16_8 gm_l31; /* checksum */
    GM_STACK_CHECK(&F, 3335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t26btp89ipqmq gm_l33;
    uint8_t gm_l34;
    gm_tep2d78qpo8mq gm_l35;
    gm_ts70rdvc2i1hf gm_l36;
    gm_tabb710d9mq2e gm_l37;
    gm_tc5kq8ijf8v7q gm_l38;
    gm_th2lqbo77pvsc gm_l39;
    gm_t3ujhu6qph7de gm_l40;
    gm_tc5kq8ijf8v7q gm_l41;
    gm_th2lqbo77pvsc gm_l42;
    uint8_t gm_l43;
    gm_tabb710d9mq2e gm_l44;
    uint8_t gm_l45;
    gm_t3ujhu6qph7de gm_l46;
    gm_t3ujhu6qph7de gm_l47;
    gm_tc5kq8ijf8v7q gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tftb1odc739t5 gm_l50;
    gm_tc5kq8ijf8v7q gm_l51;
    gm_tc5kq8ijf8v7q gm_l52;
    gm_t3ujhu6qph7de gm_l53;
    gm_t3ujhu6qph7de gm_l54;
    gm_tl572d7579hns gm_l55;
    gm_tftb1odc739t5 gm_l56;
    {
        gm_b16_8 t39 = gm_l0;
        gm_f_parse_toml_gjtmf79((void *)&gm_l33, (void *)NULL, cx, NULL, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
        if (t40) {
            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
            gm_l2 = t41;
        } else {
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l33) + 8), 32);
            }
            {
                gm_b16_8 t42 = gm_l0;
                gm_b16_8 t43 = gm_f_parse_error_ghm43oi((void *)NULL, cx, NULL, t42, &(*(gm_tbccvikg6b96e *)((uint8_t *)&gm_l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t43);
                goto gm_fdone;
            }
        }
        gm_trqfvmjtt4sij t44;
        gm_f_list_pfs7ocg((void *)&t44, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tin97tt4ud0s1 t45;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t45 + 0), t44);
        F.l3 = t45;
        gm_b16_8 t46 = gm_l2;
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
        gm_b16_8 t48;
        GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sla3alt5340mf));
        GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(7));
        gm_f_find_2uh93hs((void *)&F.l4, t47, t48);
        {
            {
                uint8_t t49 = (uint8_t)((((uint8_t *)&F.l4))[64] != 0);
                if (t49) {
                    goto gm_lb2;
                }
                gm_l34 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l34 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 280, 8);
        }
gm_lb1:;
        uint8_t t50 = gm_l34;
        if (t50) {
            gm_b16_8 t51;
            GM_ST(void *, (uint8_t *)&t51, (void *)(gm_srehvgd1sod2m));
            GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(17));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t51);
            goto gm_fdone;
        }
        {
            {
                {
                    {
                        uint8_t t52 = (uint8_t)((((uint8_t *)&F.l4))[64] != 0);
                        if (!t52) gm_trap("unwrap of null", gm_srcu4ee17t4impf, 281, 20);
                        memmove(((uint8_t *)&gm_l35), ((uint8_t *)&F.l4), 64);
                        memmove(((uint8_t *)&gm_l36), (((uint8_t *)&gm_l35) + 16), 40);
                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                        if (!t54) {
                            goto gm_lb5;
                        }
                        int64_t t55 = GM_LD(int64_t, (((uint8_t *)&gm_l36) + 8));
                        gm_l5 = t55;
                        int64_t t56 = gm_l5;
                        uint8_t t57 = (!(t56 == ((int64_t)1LL)));
                        if (t57) {
                            {
                                int64_t t58 = gm_l5;
                                gm_tm98ap4112hee t59;
                                GM_ST(int64_t, ((uint8_t *)&t59 + 0), t58);
                                gm_f_format_lk5ln6l((void *)&gm_l37, (void *)NULL, cx, NULL, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                            if (!t60) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l37) + 8, gm_srcu4ee17t4impf, 282, 29);
                            {
                                gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l37) + 8));
                                gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&t61));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t62);
                                goto gm_fdone;
                            }
                        }
                        gm_b16_8 t63 = gm_l2;
                        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                        gm_b16_8 t65;
                        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_snqvo5bgc2fch));
                        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(7));
                        gm_f_find_2uh93hs((void *)&gm_l38, t64, t65);
                        uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l38))[64] != 0);
                        if (t66) {
                            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l38), 64);
                        } else {
                            gm_tin97tt4ud0s1 t67 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l3));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 0;
                            GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t67);
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    {
                                        uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 0));
                                        uint8_t t69 = (uint8_t)(t68 == ((uint8_t)5ULL));
                                        if (!t69) {
                                            goto gm_lb7;
                                        }
                                        gm_b16_8 t70 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l6) + 16) + 8));
                                        gm_l7 = t70;
                                        gm_b16_8 t71 = gm_l7;
                                        gm_l8 = t71;
                                        gm_l9 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                {
                                                    uint64_t t72 = gm_l9;
                                                    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                    uint8_t t74 = (t72 < t73);
                                                    if (!t74) {
                                                        goto gm_lb8;
                                                    }
                                                    {
                                                        {
                                                            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                                            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                                            uint64_t t77 = gm_l9;
                                                            {
                                                                {
                                                                    {
                                                                        {
                                                                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t75) + (uintptr_t)t77 * 40), 40);
                                                                            gm_ts70rdvc2i1hf t78 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l10));
                                                                            gm_f_as_table_njgivq6((void *)&gm_l39, &t78);
                                                                            uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l39))[16] != 0);
                                                                            if (t79) {
                                                                                gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l39));
                                                                                gm_l11 = t80;
                                                                            } else {
                                                                                gm_b16_8 t81;
                                                                                GM_ST(void *, (uint8_t *)&t81, (void *)(gm_skrj4540qohca));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(36));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t81);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t82 = gm_l11;
                                                                            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
                                                                            gm_b16_8 t84;
                                                                            GM_ST(void *, (uint8_t *)&t84, (void *)(gm_smr3sbhcj1goc));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(6));
                                                                            gm_f_package_string_rn5sliu((void *)&gm_l40, (void *)NULL, cx, NULL, t83, t84);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                                                                            if (t85) {
                                                                            } else {
                                                                                gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t86);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                                                                            gm_l12 = t87;
                                                                            memset(&gm_l13, 0, sizeof gm_l13);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t88 = gm_l11;
                                                                                        gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                                                                                        gm_b16_8 t90;
                                                                                        GM_ST(void *, (uint8_t *)&t90, (void *)(gm_sllgtfi45c44a));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(7));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l41, t89, t90);
                                                                                    }
                                                                                    uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l41))[64] != 0);
                                                                                    if (!t91) {
                                                                                        goto gm_lb14;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l41), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t92 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l14) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l13, &t92);
                                                                                    }
                                                                                    goto gm_lb13;
                                                                                }
gm_lb14:;
                                                                            }
gm_lb13:;
                                                                            gm_b16_8 t93;
                                                                            GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(0));
                                                                            gm_l15 = t93;
                                                                            {
                                                                                {
                                                                                    gm_b16_8 t94 = gm_l12;
                                                                                    gm_b16_8 t95;
                                                                                    GM_ST(void *, (uint8_t *)&t95, (void *)(gm_supi6mhbcvtna));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(4));
                                                                                    gm_f_strip_prefix_b4949s8((void *)&gm_l42, t94, t95);
                                                                                    uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l42))[16] != 0);
                                                                                    if (!t96) {
                                                                                        goto gm_lb16;
                                                                                    }
                                                                                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l42));
                                                                                    gm_l16 = t97;
                                                                                    gm_b16_8 t98 = gm_l16;
                                                                                    gm_l15 = t98;
                                                                                    goto gm_lb15;
                                                                                }
gm_lb16:;
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t99 = gm_l12;
                                                                                        gm_b16_8 t100;
                                                                                        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_s2j8t1jqamft8));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(4));
                                                                                        uint8_t t101 = gm_f_starts_with_6vvt01e(t99, t100);
                                                                                        if (!t101) {
                                                                                            goto gm_lb18;
                                                                                        }
                                                                                        {
                                                                                            {
                                                                                                uint8_t t102 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                                                                                if (t102) {
                                                                                                    goto gm_lb20;
                                                                                                }
                                                                                                gm_l43 = ((uint8_t)0);
                                                                                                goto gm_lb19;
                                                                                            }
gm_lb20:;
                                                                                            {
                                                                                                gm_l43 = ((uint8_t)1);
                                                                                                goto gm_lb19;
                                                                                            }
gm_lb21:;
                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 293, 50);
                                                                                        }
gm_lb19:;
                                                                                        uint8_t t103 = gm_l43;
                                                                                        if (!t103) {
                                                                                            goto gm_lb18;
                                                                                        }
                                                                                        gm_b16_8 t104 = gm_l12;
                                                                                        gm_l15 = t104;
                                                                                        goto gm_lb17;
                                                                                    }
gm_lb18:;
                                                                                    {
                                                                                        gm_b16_8 t105 = gm_l12;
                                                                                        gm_tnpifv20irnph t106;
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t105);
                                                                                        gm_f_format_hum25d9((void *)&gm_l44, (void *)NULL, cx, NULL, t106);
                                                                                        if (gm_unw.kind) {
                                                                                            goto gm_lad;
                                                                                        }
                                                                                    }
                                                                                    uint8_t t107 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                                                                                    if (!t107) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l44) + 8, gm_srcu4ee17t4impf, 296, 21);
                                                                                    {
                                                                                        gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                                                                                        gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
                                                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                        ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t109);
                                                                                        goto gm_fdone;
                                                                                    }
                                                                                }
gm_lb17:;
                                                                            }
gm_lb15:;
                                                                        }
                                                                        {
                                                                            gm_b16_8 t110;
                                                                            GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(0));
                                                                            gm_l17 = t110;
                                                                            gm_b16_8 t111;
                                                                            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sr4qbrk6tlgaa));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(0));
                                                                            gm_l18 = t111;
                                                                            {
                                                                                {
                                                                                    uint8_t t112 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                                                                    if (t112) {
                                                                                        goto gm_lb23;
                                                                                    }
                                                                                    gm_l45 = ((uint8_t)1);
                                                                                    goto gm_lb22;
                                                                                }
gm_lb23:;
                                                                                {
                                                                                    gm_l45 = ((uint8_t)0);
                                                                                    goto gm_lb22;
                                                                                }
gm_lb24:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 300, 12);
                                                                            }
gm_lb22:;
                                                                            uint8_t t113 = gm_l45;
                                                                            if (t113) {
                                                                                {
                                                                                    gm_b16_8 t114 = gm_l11;
                                                                                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                                                                                    gm_b16_8 t116;
                                                                                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sjiaitbr3bp01));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(9));
                                                                                    gm_f_package_string_rn5sliu((void *)&gm_l46, (void *)NULL, cx, NULL, t115, t116);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                uint8_t t117 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                                                                                if (t117) {
                                                                                } else {
                                                                                    gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t118);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                gm_b16_8 t119 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l46) + 8));
                                                                                gm_l17 = t119;
                                                                                {
                                                                                    gm_b16_8 t120 = gm_l11;
                                                                                    gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                                                                                    gm_b16_8 t122;
                                                                                    GM_ST(void *, (uint8_t *)&t122, (void *)(gm_sf9ilivr4c86m));
                                                                                    GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(3));
                                                                                    gm_f_package_string_rn5sliu((void *)&gm_l47, (void *)NULL, cx, NULL, t121, t122);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                }
                                                                                uint8_t t123 = (uint8_t)!((((uint8_t *)&gm_l47))[0] != 0);
                                                                                if (t123) {
                                                                                } else {
                                                                                    gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l47) + 8));
                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t124);
                                                                                    goto gm_fdone;
                                                                                }
                                                                                gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l47) + 8));
                                                                                gm_l18 = t125;
                                                                            }
                                                                            gm_trqfvmjtt4sij t126;
                                                                            gm_f_list_epvducg((void *)&t126, (void *)NULL, cx, NULL);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            F.l19 = t126;
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t127 = gm_l11;
                                                                                        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                                                                                        gm_b16_8 t129;
                                                                                        GM_ST(void *, (uint8_t *)&t129, (void *)(gm_skof48dte1s1o));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(12));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l48, t128, t129);
                                                                                    }
                                                                                    uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l48))[64] != 0);
                                                                                    if (!t130) {
                                                                                        goto gm_lb26;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l20), ((uint8_t *)&gm_l48), 64);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint8_t t131 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 16) + 0));
                                                                                            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)5ULL));
                                                                                            if (!t132) {
                                                                                                goto gm_lb28;
                                                                                            }
                                                                                            gm_b16_8 t133 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l20) + 16) + 8));
                                                                                            gm_l21 = t133;
                                                                                            gm_b16_8 t134 = gm_l21;
                                                                                            gm_l22 = t134;
                                                                                            gm_l23 = ((uint64_t)0ULL);
                                                                                            {
                                                                                                for (;;) {
                                                                                                    uint64_t t135 = gm_l23;
                                                                                                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                                    uint8_t t137 = (t135 < t136);
                                                                                                    if (!t137) {
                                                                                                        goto gm_lb29;
                                                                                                    }
                                                                                                    {
                                                                                                        void * t138 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                                                                                        uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                                                        uint64_t t140 = gm_l23;
                                                                                                        {
                                                                                                            {
                                                                                                                {
                                                                                                                    memmove(((uint8_t *)&F.l24), (((uint8_t *)t138) + (uintptr_t)t140 * 40), 40);
                                                                                                                }
                                                                                                                {
                                                                                                                    gm_ts70rdvc2i1hf t141 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l24));
                                                                                                                    gm_f_as_string_ueek2kh((void *)&gm_l49, &t141);
                                                                                                                }
                                                                                                                uint8_t t142 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                                                                                                                if (t142) {
                                                                                                                    gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                                                                                                                    gm_l25 = t143;
                                                                                                                } else {
                                                                                                                    gm_b16_8 t144;
                                                                                                                    GM_ST(void *, (uint8_t *)&t144, (void *)(gm_s1b0nuksrh572));
                                                                                                                    GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(28));
                                                                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                                                    ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t144);
                                                                                                                    goto gm_fdone;
                                                                                                                }
                                                                                                                void * t145 = (void *)((uint8_t *)&F.l19);
                                                                                                                gm_b16_8 t146 = gm_l25;
                                                                                                                gm_tftb1odc739t5 t147 = gm_f_push_3ef746b(t145, t146);
                                                                                                                gm_l50 = t147;
                                                                                                                uint8_t t148 = (uint8_t)!((((uint8_t *)&gm_l50))[0] != 0);
                                                                                                                if (!t148) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l50) + 1, gm_srcu4ee17t4impf, 309, 17);
                                                                                                                goto gm_lb32;
                                                                                                            }
gm_lb33:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 307, 13);
                                                                                                        }
gm_lb32:;
                                                                                                    }
gm_lb31:;
                                                                                                    uint64_t t149 = gm_l23;
                                                                                                    uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
                                                                                                    uint64_t t152 = r150;
                                                                                                    gm_l23 = t152;
                                                                                                }
                                                                                            }
gm_lb29:;
                                                                                            goto gm_lb27;
                                                                                        }
gm_lb28:;
                                                                                        gm_b16_8 t153;
                                                                                        GM_ST(void *, (uint8_t *)&t153, (void *)(gm_sso1h04lhm0cu));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(31));
                                                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                        ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t153);
                                                                                        goto gm_fdone;
                                                                                    }
gm_lb27:;
                                                                                    goto gm_lb25;
                                                                                }
gm_lb26:;
                                                                            }
gm_lb25:;
                                                                        }
                                                                        {
                                                                            memset(&gm_l26, 0, sizeof gm_l26);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t154 = gm_l11;
                                                                                        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&t154));
                                                                                        gm_b16_8 t156;
                                                                                        GM_ST(void *, (uint8_t *)&t156, (void *)(gm_sfvspsnv23gbt));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t156 + 8, (uintptr_t)(6));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l51, t155, t156);
                                                                                    }
                                                                                    uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l51))[64] != 0);
                                                                                    if (!t157) {
                                                                                        goto gm_lb35;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l27), ((uint8_t *)&gm_l51), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t158 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l27) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l26, &t158);
                                                                                    }
                                                                                    goto gm_lb34;
                                                                                }
gm_lb35:;
                                                                            }
gm_lb34:;
                                                                            memset(&gm_l28, 0, sizeof gm_l28);
                                                                            {
                                                                                {
                                                                                    {
                                                                                        gm_b16_8 t159 = gm_l11;
                                                                                        gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                                                                                        gm_b16_8 t161;
                                                                                        GM_ST(void *, (uint8_t *)&t161, (void *)(gm_sla3alt5340mf));
                                                                                        GM_ST(uintptr_t, (uint8_t *)&t161 + 8, (uintptr_t)(7));
                                                                                        gm_f_find_2uh93hs((void *)&gm_l52, t160, t161);
                                                                                    }
                                                                                    uint8_t t162 = (uint8_t)((((uint8_t *)&gm_l52))[64] != 0);
                                                                                    if (!t162) {
                                                                                        goto gm_lb37;
                                                                                    }
                                                                                    {
                                                                                        memmove(((uint8_t *)&F.l29), ((uint8_t *)&gm_l52), 64);
                                                                                    }
                                                                                    {
                                                                                        gm_ts70rdvc2i1hf t163 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l29) + 16));
                                                                                        gm_f_as_string_ueek2kh((void *)&gm_l28, &t163);
                                                                                    }
                                                                                    goto gm_lb36;
                                                                                }
gm_lb37:;
                                                                            }
gm_lb36:;
                                                                            gm_b16_8 t164 = gm_l11;
                                                                            gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                                                                            gm_b16_8 t166;
                                                                            GM_ST(void *, (uint8_t *)&t166, (void *)(gm_sius9pki5u4e3));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(4));
                                                                            gm_f_package_string_rn5sliu((void *)&gm_l53, (void *)NULL, cx, NULL, t165, t166);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t167 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                                                                            if (t167) {
                                                                            } else {
                                                                                gm_b16_8 t168 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t168);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                            gm_l30 = t169;
                                                                            gm_b16_8 t170 = gm_l11;
                                                                            gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                                                                            gm_b16_8 t172;
                                                                            GM_ST(void *, (uint8_t *)&t172, (void *)(gm_ssou2pjir6lie));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(8));
                                                                            gm_f_package_string_rn5sliu((void *)&gm_l54, (void *)NULL, cx, NULL, t171, t172);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t173 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                                                                            if (t173) {
                                                                            } else {
                                                                                gm_b16_8 t174 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t174);
                                                                                goto gm_fdone;
                                                                            }
                                                                            gm_b16_8 t175 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                                                            gm_l31 = t175;
                                                                            gm_b16_8 t176 = gm_l30;
                                                                            gm_b16_8 t177 = gm_l15;
                                                                            gm_b16_8 t178 = gm_l17;
                                                                            gm_b16_8 t179 = gm_l18;
                                                                            gm_b16_8 t180 = gm_l31;
                                                                            gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                                                            gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&t181));
                                                                            gm_th2lqbo77pvsc t183 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l26));
                                                                            gm_th2lqbo77pvsc t184 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l28));
                                                                            gm_th2lqbo77pvsc t185 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l13));
                                                                            gm_ts1nru0t7g7aj t186;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t186 + 0), t176);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t186 + 16), t177);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t186 + 32), t183);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t186 + 56), t184);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t186 + 80), t178);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t186 + 96), t179);
                                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t186 + 112), t185);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t186 + 136), t180);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t186 + 152), t182);
                                                                            F.l32 = t186;
                                                                        }
                                                                        {
                                                                            void * t187 = (void *)((uint8_t *)&F.l32);
                                                                            gm_f_check_package_hgpf1l9((void *)&gm_l55, (void *)NULL, cx, NULL, t187);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            uint8_t t188 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                                                            if (t188) {
                                                                            } else {
                                                                                gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                                                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t189);
                                                                                goto gm_fdone;
                                                                            }
                                                                            void * t190 = (void *)((uint8_t *)&F.l3);
                                                                            gm_tftb1odc739t5 t191 = gm_f_push_1htqqaf(t190, &(*(gm_ts1nru0t7g7aj *)((uint8_t *)&F.l32)));
                                                                            gm_l56 = t191;
                                                                            uint8_t t192 = (uint8_t)!((((uint8_t *)&gm_l56))[0] != 0);
                                                                            if (!t192) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l56) + 1, gm_srcu4ee17t4impf, 330, 9);
                                                                            goto gm_lb11;
                                                                        }
                                                                    }
gm_lb12:;
                                                                }
                                                                {
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 285, 5);
                                                                }
                                                            }
gm_lb11:;
                                                        }
                                                    }
gm_lb10:;
                                                }
                                                {
                                                    uint64_t t193 = gm_l9;
                                                    uint64_t r194; bool o195 = __builtin_add_overflow(t193, ((uint64_t)1ULL), &r194);
                                                    uint64_t t196 = r194;
                                                    gm_l9 = t196;
                                                }
                                            }
                                        }
gm_lb8:;
                                    }
                                    {
                                        gm_tin97tt4ud0s1 t197 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l3));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 0;
                                        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t197);
                                        goto gm_fdone;
                                    }
                                }
gm_lb7:;
                            }
                            {
                                gm_b16_8 t198;
                                GM_ST(void *, (uint8_t *)&t198, (void *)(gm_skrj4540qohca));
                                GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(36));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t198);
                                goto gm_fdone;
                            }
                        }
gm_lb6:;
                    }
                }
gm_lb5:;
            }
            {
                gm_b16_8 t199;
                GM_ST(void *, (uint8_t *)&t199, (void *)(gm_srehvgd1sod2m));
                GM_ST(uintptr_t, (uint8_t *)&t199 + 8, (uintptr_t)(17));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t199);
                goto gm_fdone;
            }
        }
gm_lb4:;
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
inline __attribute__((aligned(4))) void gm_f_read_lock_8pmv1su(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_read_lock_8pmv1su F;
    gm_b16_8 gm_l0; /* path */
    gm_tj5jn79kq9pnm gm_l1; /* e */
    gm_b16_8 gm_l2; /* data */
    gm_b16_8 gm_l3; /* e */
    GM_STACK_CHECK(&F, 780u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgvh15qshf643 gm_l5;
    gm_tabb710d9mq2e gm_l6;
    gm_b16_8 gm_l7;
    gm_t62efos6ssciq gm_l8;
    gm_tabb710d9mq2e gm_l9;
    {
        gm_b16_8 t2 = gm_l0;
        gm_f_read_all_r9rh9qd((void *)&gm_l5, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
        gm_l2 = t4;
    } else {
        gm_tj5jn79kq9pnm t5 = GM_LD(gm_tj5jn79kq9pnm, (((uint8_t *)&gm_l5) + 8));
        gm_l1 = t5;
        gm_tj5jn79kq9pnm t6 = gm_l1;
        gm_toe5fmr3vvf4d t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)0ULL));
        uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
        uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
        if (t9) {
            gm_toe5fmr3vvf4d t10 = GM_LD(gm_toe5fmr3vvf4d, (((uint8_t *)&t6) + 4));
            t9 = (uint8_t)gm_eqkci3evs8m2(((uint8_t *)&t10), ((uint8_t *)&t7));
        }
        uint8_t t11 = (uint8_t)(t9);
        gm_tj5jn79kq9pnm t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_toe5fmr3vvf4d, ((uint8_t *)&t12 + 4), t7);
        if (t11) {
            gm_tv37d3dpt2opu t13;
            memset(&t13, 0, sizeof t13);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
            GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t13);
            goto gm_fdone;
        }
        {
            gm_b16_8 t14 = gm_l0;
            gm_tj5jn79kq9pnm t15 = gm_l1;
            gm_b16_8 t16 = gm_f_read_message_6p6ba86((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t17;
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t14);
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
            gm_f_format_04pispc((void *)&gm_l6, (void *)NULL, cx, NULL, &t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (!t18) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l6) + 8, gm_srcu4ee17t4impf, 339, 17);
        {
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
            gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
            memset(&(*(gm_t074vrl1hb4f6 *)gm_out), 0, sizeof (*(gm_t074vrl1hb4f6 *)gm_out));
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t20);
            goto gm_fdone;
        }
    }
    gm_b16_8 t21 = gm_l2;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
    gm_b16_8 t23 = gm_f_trim_fdrfe6i(t22);
    gm_l7 = t23;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
    if (t25) {
        gm_tv37d3dpt2opu t26;
        memset(&t26, 0, sizeof t26);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t26);
        goto gm_fdone;
    }
    {
        gm_b16_8 t27 = gm_l2;
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
        gm_f_parse_lock_87bbbka((void *)&gm_l8, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l8) + 8), 40);
    } else {
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
        gm_l3 = t30;
        {
            gm_b16_8 t31 = gm_l0;
            gm_b16_8 t32 = gm_l3;
            gm_t6j6smj7qoctu t33;
            GM_ST(gm_b16_8, ((uint8_t *)&t33 + 0), t31);
            GM_ST(gm_b16_8, ((uint8_t *)&t33 + 16), t32);
            gm_f_format_f6rro2t((void *)&gm_l9, (void *)NULL, cx, NULL, &t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (!t34) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l9) + 8, gm_srcu4ee17t4impf, 343, 50);
        {
            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
            gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
            memset(&(*(gm_t074vrl1hb4f6 *)gm_out), 0, sizeof (*(gm_t074vrl1hb4f6 *)gm_out));
            ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t36);
            goto gm_fdone;
        }
    }
    {
        gm_tin97tt4ud0s1 t37 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l4));
        gm_tv37d3dpt2opu t38;
        GM_ST(uint8_t, (uint8_t *)&t38 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 44, 0);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t38), t37);
        ((uint8_t *)&t38)[40] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out))[0] = 0;
        GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_t074vrl1hb4f6 *)gm_out) + 8), t38);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_render_lock_bj7rst0(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_render_lock_bj7rst0 F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l9; /* source */
    gm_b16_8 gm_l10; /* s */
    gm_b16_8 gm_l11; /* a */
    gm_b16_8 gm_l12; /* v */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l16; /* d */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    gm_b16_8 gm_l21; /* d */
    GM_STACK_CHECK(&F, 1869u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l22;
    gm_tftb1odc739t5 gm_l23;
    gm_tftb1odc739t5 gm_l24;
    gm_tabb710d9mq2e gm_l25;
    gm_tftb1odc739t5 gm_l26;
    gm_tftb1odc739t5 gm_l27;
    gm_tftb1odc739t5 gm_l28;
    gm_tftb1odc739t5 gm_l29;
    gm_tftb1odc739t5 gm_l30;
    gm_tftb1odc739t5 gm_l31;
    gm_tftb1odc739t5 gm_l32;
    gm_tftb1odc739t5 gm_l33;
    gm_tf1bjg81u0glv gm_l34;
    gm_tftb1odc739t5 gm_l35;
    gm_tabb710d9mq2e gm_l36;
    gm_tftb1odc739t5 gm_l37;
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_pfs7ocg((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t30;
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)t31));
        gm_l2 = t32;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l3;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb1;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint64_t t38 = gm_l3;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l4), (((uint8_t *)t36) + (uintptr_t)t38 * 168), 168);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l1);
                                gm_tftb1odc739t5 t40 = gm_f_push_1htqqaf(t39, &(*(gm_ts1nru0t7g7aj *)((uint8_t *)&F.l4)));
                                gm_l22 = t40;
                            }
                            uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                            if (!t41) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srcu4ee17t4impf, 212, 33);
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 212, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l3;
                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                uint64_t t45 = r43;
                gm_l3 = t45;
            }
        }
gm_lb1:;
        gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_closure t47 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_package_less_4m46djp)), NULL, cx});
        gm_f_sort_by_2q4cr01(t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t48;
        gm_f_list_uvfu1k1((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t48;
        void * t49 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)gm_cduv4b53gs5));
        gm_tnpifv20irnph t51;
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
        gm_tftb1odc739t5 t52 = gm_f_write_5cc70a8(t49, t51);
        gm_l23 = t52;
        uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
        if (!t53) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 1, gm_srcu4ee17t4impf, 215, 5);
        gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
        gm_l6 = t54;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t55 = gm_l7;
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t57 = (t55 < t56);
                if (!t57) {
                    goto gm_lb6;
                }
                {
                    void * t58 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t60 = gm_l7;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)t58) + (uintptr_t)t60 * 168), 168);
                            }
                            void * t61 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t63 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t64;
                            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
                            gm_tftb1odc739t5 t65 = gm_f_write_g32vbf8(t61, t64);
                            gm_l24 = t65;
                            uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                            if (!t66) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l24) + 1, gm_srcu4ee17t4impf, 217, 9);
                            void * t67 = (void *)((uint8_t *)&F.l8);
                            uint8_t t68 = gm_f_is_archive_vibcvpj(t67);
                            if (t68) {
                                gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                                gm_l9 = t69;
                            } else {
                                gm_b16_8 t70 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 16));
                                gm_tnpifv20irnph t71;
                                GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t70);
                                gm_f_format_484p9e9((void *)&gm_l25, (void *)NULL, cx, NULL, t71);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t72 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                                if (!t72) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l25) + 8, gm_srcu4ee17t4impf, 218, 54);
                                gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l25) + 8));
                                gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&t73));
                                gm_l9 = t74;
                            }
                            void * t75 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t76 = gm_l9;
                            gm_b16_8 t77 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t76);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t78;
                            GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t77);
                            gm_tftb1odc739t5 t79 = gm_f_write_vt977k2(t75, t78);
                            gm_l26 = t79;
                            uint8_t t80 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
                            if (!t80) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l26) + 1, gm_srcu4ee17t4impf, 219, 9);
                            {
                                {
                                    uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l8) + 32))[16] != 0);
                                    if (!t81) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t82 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 32));
                                    gm_l10 = t82;
                                    void * t83 = (void *)((uint8_t *)&F.l5);
                                    gm_b16_8 t84 = gm_l10;
                                    gm_b16_8 t85 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t84);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t86;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t86 + 0), t85);
                                    gm_tftb1odc739t5 t87 = gm_f_write_90msg31(t83, t86);
                                    gm_l27 = t87;
                                    uint8_t t88 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
                                    if (!t88) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l27) + 1, gm_srcu4ee17t4impf, 220, 28);
                                    goto gm_lb11;
                                }
gm_lb12:;
                            }
gm_lb11:;
                            {
                                {
                                    uint8_t t89 = (uint8_t)(((((uint8_t *)&F.l8) + 112))[16] != 0);
                                    if (!t89) {
                                        goto gm_lb14;
                                    }
                                    gm_b16_8 t90 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 112));
                                    gm_l11 = t90;
                                    void * t91 = (void *)((uint8_t *)&F.l5);
                                    gm_b16_8 t92 = gm_l11;
                                    gm_b16_8 t93 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t92);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t94;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t93);
                                    gm_tftb1odc739t5 t95 = gm_f_write_dp2uuhb(t91, t94);
                                    gm_l28 = t95;
                                    uint8_t t96 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                    if (!t96) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l28) + 1, gm_srcu4ee17t4impf, 222, 13);
                                    goto gm_lb13;
                                }
gm_lb14:;
                                {
                                    {
                                        uint8_t t97 = (uint8_t)(((((uint8_t *)&F.l8) + 56))[16] != 0);
                                        if (!t97) {
                                            goto gm_lb16;
                                        }
                                        gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 56));
                                        gm_l12 = t98;
                                        void * t99 = (void *)((uint8_t *)&F.l5);
                                        gm_b16_8 t100 = gm_l12;
                                        gm_b16_8 t101 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t100);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tnpifv20irnph t102;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t102 + 0), t101);
                                        gm_tftb1odc739t5 t103 = gm_f_write_u8qima9(t99, t102);
                                        gm_l29 = t103;
                                        uint8_t t104 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                        if (!t104) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l29) + 1, gm_srcu4ee17t4impf, 224, 33);
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                void * t105 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t106 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 80));
                                gm_b16_8 t107 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t108;
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t107);
                                gm_tftb1odc739t5 t109 = gm_f_write_m0brg2a(t105, t108);
                                gm_l30 = t109;
                                uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                if (!t110) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l30) + 1, gm_srcu4ee17t4impf, 225, 13);
                                void * t111 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t112 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 96));
                                gm_b16_8 t113 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tnpifv20irnph t114;
                                GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t113);
                                gm_tftb1odc739t5 t115 = gm_f_write_894ocpq(t111, t114);
                                gm_l31 = t115;
                                uint8_t t116 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
                                if (!t116) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l31) + 1, gm_srcu4ee17t4impf, 226, 13);
                            }
gm_lb13:;
                            void * t117 = (void *)((uint8_t *)&F.l5);
                            gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 136));
                            gm_b16_8 t119 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t120;
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t119);
                            gm_tftb1odc739t5 t121 = gm_f_write_rv9cdbb(t117, t120);
                            gm_l32 = t121;
                            uint8_t t122 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                            if (!t122) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l32) + 1, gm_srcu4ee17t4impf, 228, 9);
                            {
                                gm_trqfvmjtt4sij t123;
                                gm_f_list_epvducg((void *)&t123, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l13 = t123;
                            }
                            gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 152));
                            gm_l14 = t124;
                            gm_l15 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t125 = gm_l15;
                                    uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                    uint8_t t127 = (t125 < t126);
                                    if (!t127) {
                                        goto gm_lb17;
                                    }
                                    {
                                        void * t128 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        uint64_t t130 = gm_l15;
                                        {
                                            {
                                                gm_b16_8 t131 = GM_LD(gm_b16_8, (((uint8_t *)t128) + (uintptr_t)t130 * 16));
                                                gm_l16 = t131;
                                                void * t132 = (void *)((uint8_t *)&F.l13);
                                                gm_b16_8 t133 = gm_l16;
                                                gm_tftb1odc739t5 t134 = gm_f_push_3ef746b(t132, t133);
                                                gm_l33 = t134;
                                                uint8_t t135 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
                                                if (!t135) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l33) + 1, gm_srcu4ee17t4impf, 230, 35);
                                                goto gm_lb20;
                                            }
gm_lb21:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 230, 9);
                                        }
gm_lb20:;
                                    }
gm_lb19:;
                                    uint64_t t136 = gm_l15;
                                    uint64_t r137; bool o138 = __builtin_add_overflow(t136, ((uint64_t)1ULL), &r137);
                                    uint64_t t139 = r137;
                                    gm_l15 = t139;
                                }
                            }
gm_lb17:;
                            gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_f_sort_skeree7(t140);
                            {
                                gm_trqfvmjtt4sij t141;
                                gm_f_list_epvducg((void *)&t141, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l17 = t141;
                            }
                            gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                            gm_l18 = t143;
                            gm_l19 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t144 = gm_l19;
                                    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                    uint8_t t146 = (t144 < t145);
                                    if (!t146) {
                                        goto gm_lb22;
                                    }
                                    {
                                        uint64_t t147 = gm_l19;
                                        void * t148 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                        uint64_t t150 = gm_l19;
                                        gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)t148) + (uintptr_t)t150 * 16));
                                        GM_ST(uint64_t, ((uint8_t *)&gm_l34 + 0), t147);
                                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l34 + 8), t151);
                                        {
                                            {
                                                uint64_t t152 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                                gm_l20 = t152;
                                                gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                                                gm_l21 = t153;
                                                {
                                                    {
                                                        uint64_t t154 = gm_l20;
                                                        uint8_t t155 = (t154 > ((uint64_t)0ULL));
                                                        if (!t155) {
                                                            goto gm_lb28;
                                                        }
                                                        void * t156 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                        uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                        uint64_t t158 = gm_l20;
                                                        uint64_t r159; bool o160 = __builtin_sub_overflow(t158, ((uint64_t)1ULL), &r159);
                                                        if (o160) gm_trap("integer overflow in `-`", gm_srcu4ee17t4impf, 234, 37);
                                                        uint64_t t161 = r159;
                                                        if ((uintptr_t)t161 >= (uintptr_t)(t157)) gm_trap_index((uintptr_t)t161, t157, gm_srcu4ee17t4impf, 234, 26);
                                                        gm_b16_8 t162 = GM_LD(gm_b16_8, (((uint8_t *)t156) + (uintptr_t)t161 * 16));
                                                        gm_b16_8 t163 = gm_l21;
                                                        uint8_t t164 = (gm_eq0iqiubfm7e(((uint8_t *)&t162), ((uint8_t *)&t163)));
                                                        if (!t164) {
                                                            goto gm_lb28;
                                                        }
                                                        goto gm_lb24;
                                                    }
gm_lb28:;
                                                }
gm_lb27:;
                                                void * t165 = (void *)((uint8_t *)&F.l17);
                                                gm_b16_8 t166 = gm_l21;
                                                gm_b16_8 t167 = gm_f_toml_string_cagbrmp((void *)NULL, cx, NULL, t166);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tftb1odc739t5 t168 = gm_f_push_3ef746b(t165, t167);
                                                gm_l35 = t168;
                                                uint8_t t169 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                                                if (!t169) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l35) + 1, gm_srcu4ee17t4impf, 235, 13);
                                                goto gm_lb25;
                                            }
gm_lb26:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 233, 9);
                                        }
gm_lb25:;
                                    }
gm_lb24:;
                                    uint64_t t170 = gm_l19;
                                    uint64_t r171; bool o172 = __builtin_add_overflow(t170, ((uint64_t)1ULL), &r171);
                                    uint64_t t173 = r171;
                                    gm_l19 = t173;
                                }
                            }
gm_lb22:;
                            {
                                void * t174 = (void *)((uint8_t *)&F.l5);
                                gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                                gm_b16_8 t177;
                                GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sg5gdnrith2i6));
                                GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(2));
                                gm_f_join_sfknljb((void *)&gm_l36, (void *)NULL, cx, NULL, t176, t177);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t178 = (uint8_t)!((((uint8_t *)&gm_l36))[0] != 0);
                                if (!t178) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l36) + 8, gm_srcu4ee17t4impf, 237, 44);
                                gm_b16_8 t179 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l36) + 8));
                                gm_tnpifv20irnph t180;
                                GM_ST(gm_b16_8, ((uint8_t *)&t180 + 0), t179);
                                gm_tftb1odc739t5 t181 = gm_f_write_tlurko4(t174, t180);
                                gm_l37 = t181;
                            }
                            uint8_t t182 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                            if (!t182) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l37) + 1, gm_srcu4ee17t4impf, 237, 9);
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 216, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t183 = gm_l7;
                uint64_t r184; bool o185 = __builtin_add_overflow(t183, ((uint64_t)1ULL), &r184);
                uint64_t t186 = r184;
                gm_l7 = t186;
            }
        }
gm_lb6:;
    }
    {
        gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t188 = GM_LD(gm_b16_8, ((uint8_t *)&t187));
        F.ret = t188;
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
inline __attribute__((aligned(4))) gm_csr3mh7spg80kh gm_f_string_metrics_otdg4n0(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_string_metrics_otdg4n0 F;
    gm_b16_8 gm_l0; /* s */
    gm_t5ogmjn0ml54c gm_l1; /* m */
    uint32_t gm_l2; /* singles */
    uint32_t gm_l3; /* doubles */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l7;
    gm_t5ogmjn0ml54c t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 11, 0);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t9 + 4), ((uint32_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t9 + 8), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&t9 + 9), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&t9 + 10), ((uint8_t)0));
    gm_l1 = t9;
    gm_l2 = ((uint32_t)0ULL);
    gm_l3 = ((uint32_t)0ULL);
    gm_b16_8 t10 = gm_l0;
    gm_l4 = t10;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l5;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t16 = gm_l5;
                {
                    {
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        gm_l6 = t17;
                        uint8_t t18 = gm_l6;
                        uint8_t t19 = ((t18 == ((uint8_t)39ULL)));
                        if (t19) {
                            uint32_t t20 = gm_l2;
                            uint32_t r21; bool o22 = __builtin_add_overflow(t20, ((uint32_t)1ULL), &r21);
                            if (o22) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 116, 13);
                            uint32_t t23 = r21;
                            gm_l2 = t23;
                            uint32_t t24 = gm_l2;
                            uint32_t t25 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
                            uint8_t t26 = (t24 > t25);
                            if (t26) {
                                uint32_t t27 = gm_l2;
                                GM_ST(uint32_t, ((uint8_t *)&gm_l1), t27);
                            }
                        } else {
                            gm_l2 = ((uint32_t)0ULL);
                        }
                        uint8_t t28 = gm_l6;
                        uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                        if (t29) {
                            uint32_t t30 = gm_l3;
                            uint32_t r31; bool o32 = __builtin_add_overflow(t30, ((uint32_t)1ULL), &r31);
                            if (o32) gm_trap("integer overflow in `+`", gm_srcu4ee17t4impf, 122, 13);
                            uint32_t t33 = r31;
                            gm_l3 = t33;
                            uint32_t t34 = gm_l3;
                            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
                            uint8_t t36 = (t34 > t35);
                            if (t36) {
                                uint32_t t37 = gm_l3;
                                GM_ST(uint32_t, (((uint8_t *)&gm_l1) + 4), t37);
                            }
                        } else {
                            gm_l3 = ((uint32_t)0ULL);
                        }
                        uint8_t t38 = gm_l6;
                        uint8_t t39 = ((t38 == ((uint8_t)92ULL)));
                        if (t39) {
                            GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 9), ((uint8_t)1));
                        } else {
                            uint8_t t40 = gm_l6;
                            uint8_t t41 = ((t40 == ((uint8_t)10ULL)));
                            if (t41) {
                                GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 10), ((uint8_t)1));
                            } else {
                                {
                                    {
                                        uint8_t t42 = gm_l6;
                                        uint8_t t43 = (!(t42 == ((uint8_t)9ULL)));
                                        if (!t43) {
                                            goto gm_lb7;
                                        }
                                        uint8_t t44 = gm_l6;
                                        uint8_t t45 = (t44 <= ((uint8_t)31ULL));
                                        if (t45) {
                                            gm_l7 = ((uint8_t)1);
                                        } else {
                                            uint8_t t46 = gm_l6;
                                            uint8_t t47 = ((t46 == ((uint8_t)127ULL)));
                                            gm_l7 = t47;
                                        }
                                        uint8_t t48 = gm_l7;
                                        if (!t48) {
                                            goto gm_lb7;
                                        }
                                        GM_ST(uint8_t, (((uint8_t *)&gm_l1) + 8), ((uint8_t)1));
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                }
gm_lb6:;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcu4ee17t4impf, 114, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t49 = gm_l5;
            uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
            uint64_t t52 = r50;
            gm_l5 = t52;
        }
    }
gm_lb1:;
    gm_t5ogmjn0ml54c t53 = gm_l1;
    F.ret = t53;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csr3mh7spg80kh, F.ret);
gm_fprop:
    return GM_CONV(gm_csr3mh7spg80kh, F.ret);
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_toml_string_cagbrmp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_toml_string_cagbrmp F;
    gm_b16_8 gm_l0; /* s */
    gm_t5ogmjn0ml54c gm_l1; /* m */
    GM_STACK_CHECK(&F, 556u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_tabb710d9mq2e gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_b16_8 gm_l11;
    gm_tabb710d9mq2e gm_l12;
    gm_b16_8 gm_l13;
    gm_b16_8 t2 = gm_l0;
    gm_t5ogmjn0ml54c t3 = GM_CONV(gm_t5ogmjn0ml54c, gm_f_string_metrics_otdg4n0(t2));
    gm_l1 = t3;
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t4) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 9));
        gm_l4 = t5;
    }
    uint8_t t6 = gm_l4;
    if (t6) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
        uint8_t t8 = (t7 > ((uint32_t)0ULL));
        gm_l3 = t8;
    }
    uint8_t t9 = gm_l3;
    if (t9) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        gm_l2 = t10;
    }
    uint8_t t11 = gm_l2;
    uint8_t t12 = (uint8_t)!t11;
    if (t12) {
        gm_b16_8 t13 = gm_l0;
        gm_b16_8 t14 = gm_f_basic_string_3q58uai((void *)NULL, cx, NULL, t13, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t14;
        goto gm_fret;
    }
    uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t15) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t17 = (t16 > ((uint32_t)0ULL));
        gm_l6 = t17;
    }
    uint8_t t18 = gm_l6;
    if (t18) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        gm_l5 = t19;
    }
    uint8_t t20 = gm_l5;
    uint8_t t21 = (uint8_t)!t20;
    if (t21) {
        gm_b16_8 t22 = gm_l0;
        gm_tnpifv20irnph t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t22);
        gm_f_format_3aass3a((void *)&gm_l7, (void *)NULL, cx, NULL, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (!t24) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l7) + 8, gm_srcu4ee17t4impf, 174, 71);
        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        F.ret = t26;
        goto gm_fret;
    }
    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t27) {
        gm_l9 = ((uint8_t)1);
    } else {
        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 9));
        gm_l9 = t28;
    }
    uint8_t t29 = gm_l9;
    if (t29) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
        uint8_t t31 = (t30 > ((uint32_t)2ULL));
        gm_l8 = t31;
    }
    uint8_t t32 = gm_l8;
    uint8_t t33 = (uint8_t)!t32;
    if (t33) {
        gm_b16_8 t34 = gm_l0;
        gm_b16_8 t35 = gm_f_basic_string_ml_n90kq9h((void *)NULL, cx, NULL, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t35;
        goto gm_fret;
    }
    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 8));
    if (t36) {
        gm_l10 = ((uint8_t)1);
    } else {
        uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        uint8_t t38 = (t37 > ((uint32_t)2ULL));
        gm_l10 = t38;
    }
    uint8_t t39 = gm_l10;
    uint8_t t40 = (uint8_t)!t39;
    if (t40) {
        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
        if (t41) {
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_so514oj5nbhcu));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(1));
            gm_l11 = t42;
        } else {
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(0));
            gm_l11 = t43;
        }
        {
            gm_b16_8 t44 = gm_l11;
            gm_b16_8 t45 = gm_l0;
            gm_t6j6smj7qoctu t46;
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t44);
            GM_ST(gm_b16_8, ((uint8_t *)&t46 + 16), t45);
            gm_f_format_g9g5b0g((void *)&gm_l12, (void *)NULL, cx, NULL, &t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t47 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
        if (!t47) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 8, gm_srcu4ee17t4impf, 177, 16);
        gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
        gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&t48));
        F.ret = t49;
        goto gm_fret;
    }
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 10));
    if (t50) {
        gm_b16_8 t51 = gm_l0;
        gm_b16_8 t52 = gm_f_basic_string_ml_n90kq9h((void *)NULL, cx, NULL, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t52;
    } else {
        gm_b16_8 t53 = gm_l0;
        gm_b16_8 t54 = gm_f_basic_string_3q58uai((void *)NULL, cx, NULL, t53, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t54;
    }
    gm_b16_8 t55 = gm_l13;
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
