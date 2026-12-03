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
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { void * a[2]; } gm_t5fru0lp11n7t;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { void * a[3]; } gm_thmgeksj5pdth;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { void * a[1]; } gm_tn3r4rvlh0rsv;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t5fru0lp11n7t) == 16 && _Alignof(gm_t5fru0lp11n7t) == 8 && offsetof(gm_t5fru0lp11n7t, a) == 0, "layout of `[2]?^Expr`");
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
_Static_assert(sizeof(gm_thmgeksj5pdth) == 24 && _Alignof(gm_thmgeksj5pdth) == 8 && offsetof(gm_thmgeksj5pdth, a) == 0, "layout of `[3]^Expr`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3r4rvlh0rsv) == 8 && _Alignof(gm_tn3r4rvlh0rsv) == 8 && offsetof(gm_tn3r4rvlh0rsv, a) == 0, "layout of `[1]^Expr`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; } gm_tq3m5qgvkpje8;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
_Static_assert(sizeof(gm_tabb710d9mq2e) == 24 && _Alignof(gm_tabb710d9mq2e) == 8 && offsetof(gm_tabb710d9mq2e, f0) == 0 && offsetof(gm_tabb710d9mq2e, f1) == 8, "layout of `AllocError![]u8`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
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
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tq3m5qgvkpje8) == 40 && _Alignof(gm_tq3m5qgvkpje8) == 8 && offsetof(gm_tq3m5qgvkpje8, f0) == 0 && offsetof(gm_tq3m5qgvkpje8, f1) == 16 && offsetof(gm_tq3m5qgvkpje8, f2) == 24, "layout of `(string, usize, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(i: usize, x: FieldDef)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; } gm_tioi3jh9v22g5;
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tioi3jh9v22g5 v11; void * v12; void * v13; gm_t3mf58gv9kf3n v14; void * v15; gm_tlljg61a2ctgq v16; gm_t3mf58gv9kf3n v17; gm_tao63pk3r18v5 v18; gm_tioie2ju3q4ul v19; gm_tupk62cr6lbdu v20; void * v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_tgtub0v94d5u5 v24; gm_t3mf58gv9kf3n v25; gm_t3mf58gv9kf3n v26; void * v27; void * v28; void * v29; void * v30; void * v31; gm_tpe1hv3fekn05 v32; void * v33; void * v34; gm_tibupt4dmcqai v35; void * v36; void * v37; void * v38; void * v39; void * v40; gm_t79rbdv4rafe5 v41; void * v42; gm_tchr52g0ema53 v43; gm_t1s75i08qtptd v44; gm_t3mf58gv9kf3n v45; gm_tet9guhev5r4u v46; } f1; } gm_t2gtbh39ptekd;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tioi3jh9v22g5) == 56 && _Alignof(gm_tioi3jh9v22g5) == 8 && offsetof(gm_tioi3jh9v22g5, f0) == 0 && offsetof(gm_tioi3jh9v22g5, f1) == 8 && offsetof(gm_tioi3jh9v22g5, f2) == 48, "layout of `ElseExpr`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_t2gtbh39ptekd) == 64 && _Alignof(gm_t2gtbh39ptekd) == 8 && offsetof(gm_t2gtbh39ptekd, f0) == 0 && offsetof(gm_t2gtbh39ptekd, f1) == 8, "layout of `ExprKind`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t2gtbh39ptekd f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tc3oht4ksth9d;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { gm_t08olq97rscn3 f0; gm_tc3oht4ksth9d f1; } gm_t56mj5hnm2uc6;
_Static_assert(sizeof(gm_tc3oht4ksth9d) == 88 && _Alignof(gm_tc3oht4ksth9d) == 8 && offsetof(gm_tc3oht4ksth9d, f0) == 0 && offsetof(gm_tc3oht4ksth9d, f1) == 8 && offsetof(gm_tc3oht4ksth9d, f2) == 72, "layout of `Expr`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tc3oht4ksth9d v0; gm_t56mj5hnm2uc6 v1; gm_tc3oht4ksth9d v2; } f1; } gm_t22mtv3sd9prf;
_Static_assert(sizeof(gm_t56mj5hnm2uc6) == 120 && _Alignof(gm_t56mj5hnm2uc6) == 8 && offsetof(gm_t56mj5hnm2uc6, f0) == 0 && offsetof(gm_t56mj5hnm2uc6, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_t22mtv3sd9prf) == 128 && _Alignof(gm_t22mtv3sd9prf) == 8 && offsetof(gm_t22mtv3sd9prf, f0) == 0 && offsetof(gm_t22mtv3sd9prf, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t22mtv3sd9prf f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t7te2tdpebbt4;
_Static_assert(sizeof(gm_t7te2tdpebbt4) == 144 && _Alignof(gm_t7te2tdpebbt4) == 8 && offsetof(gm_t7te2tdpebbt4, f0) == 0 && offsetof(gm_t7te2tdpebbt4, f1) == 128, "layout of `Arg`");
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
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
struct gm_fr_empty_slice_ose1ba9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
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
struct gm_fr_format_4hl9u7b {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_60vq8qs {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_8g701o0 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_amt7kei {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_blrf705 {
    gm_frame h;
    gm_tq3m5qgvkpje8 l0; /* args */
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_htqqv8t {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_jp1a7ai {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_kgkjlf6 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_n8a3chu {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_pkmkakl {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_qu7vf4f {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_qvsrn69 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_rh16oh6 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_te2qqk4 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_given_27f1vc1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_epvducg {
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
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_t1h2m2d {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_3ef746b {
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
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_pf02nv6 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_result_o9ras10 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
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
struct gm_fr_soa_args_mnec87i {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_soa_bound_61nh2oj {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_coerce_c57qnm7 {
    gm_frame h;
    gm_trqfvmjtt4sij l14; /* stmts */
    void * ret;
};
struct gm_fr_soa_column_once_ads8l3i {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* stmts */
    void * ret;
};
struct gm_fr_soa_columns_tuple_ns477md {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* stmts */
    gm_trqfvmjtt4sij l8; /* cols */
    gm_trqfvmjtt4sij l9; /* elems */
    gm_trqfvmjtt4sij l10; /* names */
    gm_t0mglksrkfa5e l14; /* f */
    void * ret;
};
struct gm_fr_soa_construct_8nun9tl {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* stmts */
    gm_trqfvmjtt4sij l9; /* columns */
    gm_t56mj5hnm2uc6 l11; /* a */
    gm_t0mglksrkfa5e l16; /* f */
    gm_trqfvmjtt4sij l18; /* elems */
    gm_t7te2tdpebbt4 l21; /* a */
    gm_tc3oht4ksth9d l22; /* e */
    gm_t0mglksrkfa5e l27; /* f */
    gm_trqfvmjtt4sij l28; /* parts */
    void * ret;
};
struct gm_fr_soa_copy_from_vrsguuh {
    gm_frame h;
    gm_trqfvmjtt4sij l10; /* stmts */
    void * ret;
};
struct gm_fr_soa_core_use_n5drmrl {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_deref_uiefo9t {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_element_04p1d8c {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* stmts */
    void * ret;
};
struct gm_fr_soa_element_field_lo71q0l {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_eq_ho8ji9t {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* stmts */
    void * ret;
};
struct gm_fr_soa_field_index_tas8jh7 {
    gm_frame h;
    gm_t0mglksrkfa5e l5; /* f */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_soa_fields_dg06fgc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_soa_for_ovoqsoj {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* stmts */
    void * ret;
};
struct gm_fr_soa_free_9554eha {
    gm_frame h;
    gm_trqfvmjtt4sij l7; /* stmts */
    void * ret;
};
struct gm_fr_soa_gather_7oos4rn {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_generic_kvk21mq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_soa_index_value_rabl6gs {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_len_m9p2hp1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_make_5imjrl1 {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* stmts */
    void * ret;
};
struct gm_fr_soa_member_vkrr5kf {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* stmts */
    void * ret;
};
struct gm_fr_soa_needs_fields_vtvc2fa {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_of_jufdcj2 {
    gm_frame h;
    gm_t8cc1mtbrhlpt ret;
};
struct gm_fr_soa_operand_eohpslm {
    gm_frame h;
    void * ret;
};
struct gm_fr_soa_slice_4dujfr9 {
    gm_frame h;
    gm_trqfvmjtt4sij l10; /* stmts */
    gm_trqfvmjtt4sij l15; /* args */
    void * ret;
};
struct gm_fr_soa_store_d7ivlu4 {
    gm_frame h;
    gm_trqfvmjtt4sij l10; /* stmts */
    gm_trcmmd12cefb1 ret;
};
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_lit_a8hojea {
    gm_frame h;
    void * ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint8_t gm_f_arity_vmamjfj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_clone_expr_af0u1qc(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_core_fn_uts2vhe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ose1ba9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_field_value_19vleud(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_field_visible_here_20vnoda(void * a0, gm_t9qkh0rsooc8d a1, gm_csguankko4lmhd a2);
inline __attribute__((aligned(4))) void gm_f_format_4hl9u7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_60vq8qs(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_8g701o0(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_amt7kei(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_blrf705(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_fdoda7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_htqqv8t(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_jp1a7ai(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_kgkjlf6(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_lo2svpj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_n8a3chu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) void gm_f_format_pkmkakl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_qu7vf4f(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_qvsrn69(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_format_rh16oh6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_format_roumpdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_tbupn9l(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_te2qqk4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_given_27f1vc1(void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_hidden_field_message_b0pdek7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_place_mutability_0tlm4g8(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_0mk7udh(void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_3ef746b(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d6c76ud_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_k3l9nic(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_push_o4ckdr1(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_pf02nv6(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_effects_0eel5vu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_0jmnnpk(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_5719f1b(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h08har5_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j4iu2lk(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_raw_4ag1s1i(void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_v0p8ic9(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_result_o9ras10(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_soa_args_mnec87i(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_soa_block_ir2b1jv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_soa_bound_61nh2oj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_soa_coerce_c57qnm7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_soa_column_7a5htvb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint64_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_column_once_ads8l3i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint64_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_columns_tuple_ns477md(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_soa_construct_8nun9tl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_copy_columns_s4nhe5h(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_copy_from_vrsguuh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_core_use_n5drmrl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_soa_deref_uiefo9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_soa_element_04p1d8c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_element_field_lo71q0l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, const void * a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_soa_eq_ho8ji9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3, uint8_t a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_soa_field_index_tas8jh7(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_soa_fields_dg06fgc(void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_soa_for_ovoqsoj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3);
__attribute__((aligned(4))) void * gm_f_soa_free_9554eha(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_free_columns_n1tvn1j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_gather_7oos4rn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_gather_of_4timqsa(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_soa_generic_kvk21mq(void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_soa_index_value_rabl6gs(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_soa_info_pq4q43l(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_soa_len_m9p2hp1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_soa_len_of_4l5vk85(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_soa_make_5imjrl1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_make_columns_ardr0ua(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, const void * a3, void * a4, void * a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void * gm_f_soa_member_vkrr5kf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_needs_fields_vtvc2fa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_soa_operand_eohpslm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3);
__attribute__((aligned(4))) uint8_t gm_f_soa_repeatable_rqn3pcn(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_soa_scatter_h5ruqu8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, void * a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_soa_slice_4dujfr9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, void * a4, uint8_t a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void * gm_f_soa_slice_columns_kqq8dfr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint8_t a3, void * a4, void * a5, uint8_t a6, gm_tl874t2atnlh3 a7);
__attribute__((aligned(4))) void gm_f_soa_store_d7ivlu4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, void * a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_soa_to_const_hhiu49k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_soa_type_42lvsj0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tf5srh4mp4b3i a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_source_location_nc1oola(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_usize_lit_a8hojea(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_value_arg_i5l23i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
extern const uint8_t gm_s06mk2gjnlvf8[73];
extern const uint8_t gm_s0etnbnk4miq5[5];
extern const uint8_t gm_s1h7h9updp99l[54];
extern const uint8_t gm_s626miklr3ggr[34];
extern const uint8_t gm_s68nsnvq9a8da[20];
extern const uint8_t gm_s8do3iqjvck3j[45];
extern const uint8_t gm_saovklm35s57t[184];
extern const uint8_t gm_scnj362636897[25];
extern const uint8_t gm_sdj9af8hu07uk[18];
extern const uint8_t gm_sedq394prkqe4[10];
extern const uint8_t gm_sf24jo61ba8vn[23];
extern const uint8_t gm_sfflovsm8rlpo[51];
extern const uint8_t gm_sfled84a022e2[50];
extern const uint8_t gm_sg7n1u5l63uaa[9];
extern const uint8_t gm_sgb0oed9c3voo[5];
extern const uint8_t gm_sgsvgcmirhojs[28];
extern const uint8_t gm_sgvvkov5kvprt[10];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_shvoch74oh0kq[59];
extern const uint8_t gm_sj66n4fl4pp5d[18];
extern const uint8_t gm_skr3v6bd9t3ir[59];
extern const uint8_t gm_sm2k5tp7dtg07[4];
extern const uint8_t gm_spevct0q3cjgb[5];
extern const uint8_t gm_sr5or4g6pm2gc[26];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_src5cfou479ljhn[];
extern const char gm_srcb4m5qm2daehm[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srv4cua6q51nq[5];
extern const uint8_t gm_ss496b65r9omj[6];
extern const uint8_t gm_ssvnvjq0tn1qr[70];
extern const uint8_t gm_st9n2vprlv3c1[22];
extern const uint8_t gm_suh0878eve8t9[10];
extern const uint8_t gm_suki713bapaoe[7];
extern const uint8_t gm_suskhmu5llblc[67];
extern const uint8_t gm_sv12lv80frbvd[29];
extern const gm_tmpl gm_tpl5fhcgp5i42cd;
extern const gm_tmpl gm_tpl7eehu7c1eqka;
extern const gm_tmpl gm_tplc5prn5jeukj6;
extern const gm_tmpl gm_tplceqrbdtcd9p5;
extern const gm_tmpl gm_tpldhmlf1n8qcdi;
extern const gm_tmpl gm_tplf28d52hmmd2n;
extern const gm_tmpl gm_tplfg7j0v7js1f7;
extern const gm_tmpl gm_tplipqn9urt53l3;
extern const gm_tmpl gm_tpllp752obmvr55;
extern const gm_tmpl gm_tplpd6kdal33co2;
extern const gm_tmpl gm_tplqp3jlt332oq5;
extern const gm_tmpl gm_tplsf1c5t6qt3u3;
extern const gm_tmpl gm_tplubod389iot6h;
extern const gm_tmpl gm_tplvc30qsg5hfc6;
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
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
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
inline __attribute__((aligned(4))) void gm_f_format_4hl9u7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4hl9u7b F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfled84a022e2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(49));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplvc30qsg5hfc6), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_60vq8qs(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_60vq8qs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdj9af8hu07uk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplsf1c5t6qt3u3), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_8g701o0(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8g701o0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj66n4fl4pp5d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplipqn9urt53l3), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_amt7kei(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_amt7kei F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1h7h9updp99l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplf28d52hmmd2n), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_blrf705(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_blrf705 F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8do3iqjvck3j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(44));
    gm_tq3m5qgvkpje8 t3 = GM_LD(gm_tq3m5qgvkpje8, ((uint8_t *)a0));
    gm_f_format_tbupn9l((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tpldhmlf1n8qcdi), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_htqqv8t(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_htqqv8t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgsvgcmirhojs));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplfg7j0v7js1f7), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_jp1a7ai(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jp1a7ai F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saovklm35s57t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(183));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplpd6kdal33co2), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_kgkjlf6(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_kgkjlf6 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s68nsnvq9a8da));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(19));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpllp752obmvr55), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_n8a3chu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_n8a3chu F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suki713bapaoe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_f_format_lo2svpj((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplceqrbdtcd9p5), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_pkmkakl(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pkmkakl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skr3v6bd9t3ir));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplubod389iot6h), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_qu7vf4f(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qu7vf4f F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suskhmu5llblc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7eehu7c1eqka), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_qvsrn69(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qvsrn69 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s626miklr3ggr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(33));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplqp3jlt332oq5), t3);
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
inline __attribute__((aligned(4))) void gm_f_format_rh16oh6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rh16oh6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sv12lv80frbvd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplc5prn5jeukj6), t2);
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
inline __attribute__((aligned(4))) void gm_f_format_te2qqk4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_te2qqk4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sedq394prkqe4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5fhcgp5i42cd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_given_27f1vc1(void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_given_27f1vc1 F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_tabb710d9mq2e gm_l2;
    uint64_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s0etnbnk4miq5));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(4));
        gm_l1 = t4;
    } else {
        uint64_t t5 = gm_l0;
        gm_t4ce0jd3tdro4 t6;
        GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t5);
        gm_f_format_n8a3chu((void *)&gm_l2, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
        if (!t7) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l2) + 8, gm_src5cfou479ljhn, 244, 76);
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 8));
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        gm_l1 = t9;
    }
    gm_b16_8 t10 = gm_l1;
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_param_u9t0efs F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = (uint64_t)t5;
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_src0ih77f43mhf2, 249, 57);
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t6 * 1));
    uint8_t t8 = (uint8_t)(t7 & ((uint8_t)1ULL));
    uint8_t t9 = (!(t8 == ((uint8_t)0ULL)));
    F.ret = t9;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_jcnt4hm F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = (uint64_t)t5;
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_src0ih77f43mhf2, 151, 54);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t6 * 56), 56);
    goto gm_fdone;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_0mk7udh(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_v0p8ic9(t8, ((uint64_t)1ULL), t10);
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
    gm_tl874t2atnlh3 t18 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t16) + (uintptr_t)t17 * 12), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 12)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_pf02nv6(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_pf02nv6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_5719f1b(t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_5719f1b(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_5719f1b F;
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
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_v0p8ic9(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_v0p8ic9 F;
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
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)12ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_result_o9ras10(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_result_o9ras10 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* err */
    gm_t88rcucg1b7uk gm_l2; /* ok */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tgglga8ro3isc t5;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_t53at80pfdus3 t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)14ULL));
    GM_ST(gm_tgglga8ro3isc, ((uint8_t *)&t6 + 8), t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_soa_fields_dg06fgc(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_soa_fields_dg06fgc F;
    void * gm_l0; /* s */
    gm_tjpqvfd72o62u gm_l1; /* info */
    GM_STACK_CHECK_SHALLOW(&F, 189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l2;
    gm_th2lqbo77pvsc gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a1));
    gm_f_struct_fields_chqu3it((void *)&gm_l3, t2, GM_CONV(gm_csguankko4lmhd, t3));
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t4) {
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l2 = t5;
    } else {
        gm_b16_8 t6 = gm_f_empty_slice_ose1ba9();
        gm_l2 = t6;
    }
    gm_b16_8 t7 = gm_l2;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_soa_generic_kvk21mq(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_soa_generic_kvk21mq F;
    void * gm_l0; /* s */
    gm_tjpqvfd72o62u gm_l1; /* info */
    GM_STACK_CHECK_SHALLOW(&F, 63u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a1));
    uint8_t t5 = gm_f_has_param_u9t0efs(t3, GM_CONV(gm_csguankko4lmhd, t4));
    F.ret = t5;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void * gm_f_usize_lit_a8hojea(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_usize_lit_a8hojea F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* v */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 204u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_l1;
    gm_tbci5ospk5nnn t6;
    gm_f_from_u64_ud13q5v((void *)&t6, (void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t7 = gm_l2;
    gm_tmun1frmr8p8u t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 56, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t8 + 8), t6);
    void * t9 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t4, &t8, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_soa_args_mnec87i(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_soa_args_mnec87i F;
    gm_b16_8 gm_l0; /* items */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l4; /* a */
    GM_STACK_CHECK(&F, 238u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l5;
    gm_trqfvmjtt4sij t7;
    gm_f_list_vp1djv1_2((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t7;
    gm_b16_8 t8 = gm_l0;
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        void * t15 = GM_LD(void *, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
                        gm_l4 = t15;
                        void * t16 = (void *)((uint8_t *)&F.l1);
                        void * t17 = gm_l4;
                        gm_tftb1odc739t5 t18 = gm_f_push_d943vgp_2(t16, &(*(gm_th7vjdre624ls *)((uint8_t *)t17)));
                        gm_l5 = t18;
                        uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                        if (!t19) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l5) + 1, gm_srcb4m5qm2daehm, 30, 22);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 30, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t r21; bool o22 = __builtin_add_overflow(t20, ((uint64_t)1ULL), &r21);
            uint64_t t23 = r21;
            gm_l3 = t23;
        }
    }
gm_lb1:;
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) void * gm_f_soa_bound_61nh2oj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_soa_bound_61nh2oj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    void * gm_l2; /* stmts */
    void * gm_l3; /* v */
    void * gm_l4; /* tys */
    GM_STACK_CHECK(&F, 355u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tabb710d9mq2e gm_l5;
    uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
        gm_l3 = t5;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_l4 = t8;
    {
        {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 96);
            void * t11 = gm_l4;
            void * t12 = gm_l3;
            gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
            gm_t9qkh0rsooc8d t14;
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)1ULL));
            uint8_t t15 = gm_f_require_unsigned_0fhlknt((void *)NULL, cx, NULL, t10, t11, t13, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t16 = (uint8_t)!t15;
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = gm_l4;
            void * t18 = gm_l3;
            gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
            uint8_t t20 = gm_f_is_error_8k27gd1(t17, GM_CONV(gm_csguankko4lmhd, t19));
            uint8_t t21 = (uint8_t)!t20;
            if (!t21) {
                goto gm_lb2;
            }
            void * t22 = gm_l0;
            void * t23 = gm_l3;
            gm_tl874t2atnlh3 t24 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t23) + 72));
            void * t25 = gm_l0;
            void * t26 = gm_l0;
            void * t27 = (void *)(((uint8_t *)t26) + 96);
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, ((uint8_t *)t28));
            void * t30 = gm_l3;
            gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t30));
            gm_t88rcucg1b7uk t32 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t27, t29, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t33 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t25, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t34;
            GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
            gm_f_format_pkmkakl((void *)&gm_l5, (void *)NULL, cx, NULL, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (!t35) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l5) + 8, gm_srcb4m5qm2daehm, 187, 26);
            gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
            gm_b0_1 t38 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t22, t24, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t39 = gm_l0;
    void * t40 = gm_l3;
    void * t41 = gm_l2;
    void * t42 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t39, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t42;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_soa_coerce_c57qnm7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_soa_coerce_c57qnm7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* src */
    gm_t88rcucg1b7uk gm_l3; /* target */
    void * gm_l4; /* tys */
    gm_tjpqvfd72o62u gm_l5; /* to */
    gm_tl874t2atnlh3 gm_l6; /* span */
    uint8_t gm_l7; /* is_const */
    gm_t88rcucg1b7uk gm_l8; /* pointee */
    gm_tjpqvfd72o62u gm_l9; /* from */
    void * gm_l10; /* arr */
    void * gm_l11; /* s */
    void * gm_l12; /* c */
    gm_tjpqvfd72o62u gm_l13; /* from */
    void * gm_l15; /* v */
    gm_tn3r4rvlh0rsv gm_l16; /* <temporary array> */
    void * gm_l17; /* c */
    GM_STACK_CHECK(&F, 1123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t8cc1mtbrhlpt gm_l18;
    uint8_t gm_l19;
    gm_t53at80pfdus3 gm_l20;
    gm_t8cc1mtbrhlpt gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    void * gm_l24;
    gm_t8cc1mtbrhlpt gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    void * t21 = (void *)(((uint8_t *)t20) + 8);
    gm_l4 = t21;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, ((uint8_t *)t22));
        gm_t88rcucg1b7uk t24 = gm_l3;
        gm_f_soa_info_pq4q43l((void *)&gm_l18, t23, GM_CONV(gm_csguankko4lmhd, t24));
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l18))[32] != 0);
    if (t25) {
        memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l18), 32);
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t26 = (uint8_t)(((((uint8_t *)&gm_l5) + 8))[8] != 0);
            if (t26) {
                goto gm_lb2;
            }
            gm_l19 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l19 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 225, 8);
    }
gm_lb1:;
    uint8_t t27 = gm_l19;
    if (t27) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t28 = gm_l1;
    gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 72));
    gm_l6 = t29;
    {
        {
            void * t30 = gm_l4;
            gm_t88rcucg1b7uk t31 = gm_l2;
            gm_f_kind_jcnt4hm((void *)&gm_l20, t30, GM_CONV(gm_csguankko4lmhd, t31));
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)8ULL));
            if (!t33) {
                goto gm_lb5;
            }
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 8));
            gm_l7 = t34;
            gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l20) + 8) + 4));
            gm_l8 = t35;
            {
                {
                    {
                        void * t36 = gm_l0;
                        void * t37 = GM_LD(void *, ((uint8_t *)t36));
                        gm_t88rcucg1b7uk t38 = gm_l8;
                        gm_f_soa_info_pq4q43l((void *)&gm_l21, t37, GM_CONV(gm_csguankko4lmhd, t38));
                    }
                    uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l21))[32] != 0);
                    if (!t39) {
                        goto gm_lb7;
                    }
                    {
                        memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l21), 32);
                    }
                    {
                        {
                            {
                                {
                                    uint8_t t40 = (uint8_t)(((((uint8_t *)&gm_l9) + 8))[8] != 0);
                                    if (t40) {
                                        goto gm_lb11;
                                    }
                                    gm_l22 = ((uint8_t)0);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    gm_l22 = ((uint8_t)1);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 229, 16);
                            }
gm_lb10:;
                            uint8_t t41 = gm_l22;
                            if (!t41) {
                                goto gm_lb9;
                            }
                            gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l9));
                            gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
                            uint8_t t44 = (gm_eq9m6mvtmgde(((uint8_t *)&t42), ((uint8_t *)&t43)));
                            if (!t44) {
                                goto gm_lb9;
                            }
                            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 24));
                            if (t45) {
                                gm_l23 = ((uint8_t)1);
                            } else {
                                uint8_t t46 = gm_l7;
                                uint8_t t47 = (uint8_t)!t46;
                                gm_l23 = t47;
                            }
                            uint8_t t48 = gm_l23;
                            if (!t48) {
                                goto gm_lb9;
                            }
                            {
                                gm_t88rcucg1b7uk t49 = gm_l8;
                                void * t50 = gm_l1;
                                gm_tl874t2atnlh3 t51 = gm_l6;
                                gm_tmun1frmr8p8u t52;
                                memset(&t52, 0, sizeof t52);
                                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)17ULL));
                                GM_ST(void *, ((uint8_t *)&t52 + 8), t50);
                                void * t53 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t49, &t52, t51);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l10 = t53;
                            }
                            {
                                void * t54 = gm_l0;
                                void * t55 = gm_l10;
                                gm_tl874t2atnlh3 t56 = gm_l6;
                                void * t57 = gm_f_soa_slice_4dujfr9((void *)NULL, cx, NULL, t54, t55, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l9)), ((void *)0), ((void *)0), ((uint8_t)0), t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l11 = t57;
                            }
                            uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 24));
                            if (t58) {
                                {
                                    {
                                        void * t59 = gm_l0;
                                        void * t60 = gm_l11;
                                        void * t61 = gm_l11;
                                        gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
                                        gm_t88rcucg1b7uk t63 = gm_l3;
                                        void * t64 = gm_f_soa_coerce_c57qnm7((void *)NULL, cx, NULL, t59, t60, t62, t63);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l24 = t64;
                                        uint8_t t65 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l24)) != 0);
                                        if (!t65) {
                                            goto gm_lb14;
                                        }
                                        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                        gm_l12 = t66;
                                        void * t67 = gm_l12;
                                        F.ret = t67;
                                        goto gm_fret;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                            }
                            void * t68 = gm_l11;
                            F.ret = t68;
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
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t69 = gm_l0;
        void * t70 = GM_LD(void *, ((uint8_t *)t69));
        gm_t88rcucg1b7uk t71 = gm_l2;
        gm_f_soa_info_pq4q43l((void *)&gm_l25, t70, GM_CONV(gm_csguankko4lmhd, t71));
    }
    uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l25))[32] != 0);
    if (t72) {
        memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l25), 32);
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t73 = (uint8_t)(((((uint8_t *)&gm_l13) + 8))[8] != 0);
            if (t73) {
                goto gm_lb16;
            }
            gm_l29 = ((uint8_t)0);
            goto gm_lb15;
        }
gm_lb16:;
        {
            gm_l29 = ((uint8_t)1);
            goto gm_lb15;
        }
gm_lb17:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 240, 8);
    }
gm_lb15:;
    uint8_t t74 = gm_l29;
    if (t74) {
        gm_l28 = ((uint8_t)1);
    } else {
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l13));
        gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l5));
        uint8_t t77 = (!gm_eq9m6mvtmgde(((uint8_t *)&t75), ((uint8_t *)&t76)));
        gm_l28 = t77;
    }
    uint8_t t78 = gm_l28;
    if (t78) {
        gm_l27 = ((uint8_t)1);
    } else {
        uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 24));
        gm_l27 = t79;
    }
    uint8_t t80 = gm_l27;
    if (t80) {
        gm_l26 = ((uint8_t)1);
    } else {
        uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 24));
        uint8_t t82 = (uint8_t)!t81;
        gm_l26 = t82;
    }
    uint8_t t83 = gm_l26;
    if (t83) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t84;
        gm_f_list_ir0h3tc_2((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t84;
    }
    void * t85 = gm_l0;
    void * t86 = gm_l1;
    void * t87 = (void *)((uint8_t *)&F.l14);
    void * t88 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t85, t86, t87);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t88;
    {
        void * t89 = gm_l0;
        void * t90 = GM_LD(void *, ((uint8_t *)t89));
        uint8_t t91 = gm_f_soa_generic_kvk21mq(t90, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l13)));
        if (t91) {
            gm_t88rcucg1b7uk t92 = gm_l3;
            void * t93 = gm_l15;
            gm_tn3r4rvlh0rsv t94;
            GM_ST(void *, ((uint8_t *)&t94 + 0), t93);
            gm_tesaltf0mhcki t95;
            GM_ST(uint8_t, (uint8_t *)&t95 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t95 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)4ULL));
            gm_l16 = t94;
            void * t96 = (void *)((uint8_t *)&gm_l16);
            uint64_t t97 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t98;
            GM_ST(void *, (uint8_t *)&t98, (void *)(((uint8_t *)t96 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(t97));
            gm_b16_8 t99 = gm_f_soa_args_mnec87i((void *)NULL, cx, NULL, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tandvbt63uk7n t100;
            GM_ST(uint32_t, (uint8_t *)&t100 + 4, 0);
            GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t100 + 0), t95);
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 8), t99);
            gm_tl874t2atnlh3 t101 = gm_l6;
            gm_tmun1frmr8p8u t102;
            memset(&t102, 0, sizeof t102);
            GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)57ULL));
            GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t102 + 8), t100);
            void * t103 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t92, &t102, t101);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l17 = t103;
        } else {
            void * t104 = gm_l0;
            void * t105 = GM_LD(void *, ((uint8_t *)t104));
            void * t106 = gm_l15;
            gm_t88rcucg1b7uk t107 = gm_l2;
            gm_t88rcucg1b7uk t108 = gm_l3;
            gm_tl874t2atnlh3 t109 = gm_l6;
            void * t110 = gm_f_soa_to_const_hhiu49k((void *)NULL, cx, NULL, t105, t106, t107, t108, t109);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l17 = t110;
        }
    }
    gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
    void * t112 = gm_l17;
    gm_tl874t2atnlh3 t113 = gm_l6;
    void * t114 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t111, t112, t113);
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
inline __attribute__((aligned(4))) void * gm_f_soa_column_once_ads8l3i(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint64_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_column_once_ads8l3i F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_tjpqvfd72o62u gm_l2; /* info */
    uint64_t gm_l3; /* k */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l6; /* v */
    void * gm_l7; /* col */
    GM_STACK_CHECK(&F, 334u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l8;
    uint8_t gm_l9;
    {
        {
            uint8_t t5 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
            if (t5) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 68, 8);
    }
gm_lb1:;
    uint8_t t6 = gm_l9;
    if (t6) {
        gm_l8 = ((uint8_t)1);
    } else {
        void * t7 = gm_l1;
        uint8_t t8 = gm_f_soa_repeatable_rqn3pcn(t7);
        gm_l8 = t8;
    }
    uint8_t t9 = gm_l8;
    if (t9) {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = gm_l1;
        uint64_t t13 = gm_l3;
        gm_tl874t2atnlh3 t14 = gm_l4;
        void * t15 = gm_f_soa_column_7a5htvb((void *)NULL, cx, NULL, t11, t12, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t15;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_ir0h3tc_2((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t16;
    }
    void * t17 = gm_l0;
    void * t18 = gm_l1;
    void * t19 = (void *)((uint8_t *)&F.l5);
    void * t20 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t17, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t20;
    {
        void * t21 = gm_l0;
        void * t22 = GM_LD(void *, ((uint8_t *)t21));
        void * t23 = gm_l6;
        uint64_t t24 = gm_l3;
        gm_tl874t2atnlh3 t25 = gm_l4;
        void * t26 = gm_f_soa_column_7a5htvb((void *)NULL, cx, NULL, t22, t23, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t26;
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    void * t28 = gm_l7;
    gm_tl874t2atnlh3 t29 = gm_l4;
    void * t30 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t27, t28, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_soa_columns_tuple_ns477md(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_soa_columns_tuple_ns477md F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_b16_8 gm_l2; /* what */
    gm_tjpqvfd72o62u gm_l3; /* info */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l6; /* v */
    gm_b16_8 gm_l7; /* fields */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    void * gm_l15; /* c */
    gm_t88rcucg1b7uk gm_l16; /* ty */
    GM_STACK_CHECK(&F, 1173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t8cc1mtbrhlpt gm_l17;
    uint8_t gm_l18;
    gm_t8ta482bl6be0 gm_l19;
    gm_tftb1odc739t5 gm_l20;
    gm_tftb1odc739t5 gm_l21;
    gm_tftb1odc739t5 gm_l22;
    {
        void * t10 = gm_l0;
        void * t11 = gm_l1;
        gm_f_soa_of_jufdcj2((void *)&gm_l17, (void *)NULL, cx, NULL, t10, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l17))[32] != 0);
    if (t12) {
        memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l17), 32);
    } else {
        void * t13 = gm_l1;
        F.ret = t13;
        goto gm_fret;
    }
    {
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        uint8_t t16 = gm_f_soa_generic_kvk21mq(t15, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)));
        if (t16) {
            void * t17 = gm_l0;
            gm_b16_8 t18 = gm_l2;
            void * t19 = gm_l1;
            gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 72));
            void * t21 = gm_f_soa_needs_fields_vtvc2fa((void *)NULL, cx, NULL, t17, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t18, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t21;
            goto gm_fret;
        }
    }
    {
        {
            uint8_t t22 = (uint8_t)(((((uint8_t *)&gm_l3) + 8))[8] != 0);
            if (t22) {
                goto gm_lb2;
            }
            gm_l18 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l18 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 350, 8);
    }
gm_lb1:;
    uint8_t t23 = gm_l18;
    if (t23) {
        void * t24 = gm_l1;
        F.ret = t24;
        goto gm_fret;
    }
    void * t25 = gm_l1;
    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
    gm_l4 = t26;
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_ir0h3tc_2((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t27;
    }
    {
        void * t28 = gm_l0;
        void * t29 = gm_l1;
        void * t30 = (void *)((uint8_t *)&F.l5);
        void * t31 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t28, t29, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t31;
    }
    {
        void * t32 = gm_l0;
        void * t33 = GM_LD(void *, ((uint8_t *)t32));
        gm_b16_8 t34 = gm_f_soa_fields_dg06fgc(t33, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)));
        gm_l7 = t34;
    }
    {
        gm_trqfvmjtt4sij t35;
        gm_f_list_vp1djv1_2((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t35;
    }
    {
        gm_trqfvmjtt4sij t36;
        gm_f_list_nof7vfj((void *)&t36, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t36;
    }
    {
        gm_trqfvmjtt4sij t37;
        gm_f_list_epvducg((void *)&t37, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t37;
    }
    gm_b16_8 t38 = gm_l7;
    gm_l11 = t38;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t39 = gm_l12;
            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb4;
            }
            {
                {
                    uint64_t t42 = gm_l12;
                    void * t43 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t45 = gm_l12;
                    gm_t0mglksrkfa5e t46 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t43) + (uintptr_t)t45 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t42);
                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l19 + 8), t46);
                }
                {
                    {
                        uint64_t t47 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                        gm_l13 = t47;
                        {
                            memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l19) + 8), 40);
                        }
                        {
                            void * t48 = gm_l0;
                            void * t49 = GM_LD(void *, ((uint8_t *)t48));
                            void * t50 = gm_l6;
                            uint64_t t51 = gm_l13;
                            gm_tl874t2atnlh3 t52 = gm_l4;
                            void * t53 = gm_f_soa_column_7a5htvb((void *)NULL, cx, NULL, t49, t50, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t51, t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l15 = t53;
                        }
                        void * t54 = (void *)((uint8_t *)&F.l9);
                        void * t55 = gm_l15;
                        gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t55));
                        gm_tftb1odc739t5 t57 = gm_f_push_k3l9nic(t54, GM_CONV(gm_csguankko4lmhd, t56));
                        gm_l20 = t57;
                        uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (!t58) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 1, gm_srcb4m5qm2daehm, 360, 9);
                        void * t59 = (void *)((uint8_t *)&F.l10);
                        gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                        gm_tftb1odc739t5 t61 = gm_f_push_3ef746b(t59, t60);
                        gm_l21 = t61;
                        uint8_t t62 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (!t62) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 1, gm_srcb4m5qm2daehm, 361, 9);
                        {
                            void * t63 = (void *)((uint8_t *)&F.l8);
                            void * t64 = gm_l15;
                            gm_tftb1odc739t5 t65 = gm_f_push_d943vgp_2(t63, &(*(gm_th7vjdre624ls *)((uint8_t *)t64)));
                            gm_l22 = t65;
                        }
                        uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                        if (!t66) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srcb4m5qm2daehm, 362, 9);
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 358, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t67 = gm_l12;
            uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
            uint64_t t70 = r68;
            gm_l12 = t70;
        }
    }
gm_lb4:;
    {
        void * t71 = gm_l0;
        void * t72 = GM_LD(void *, ((uint8_t *)t71));
        void * t73 = (void *)(((uint8_t *)t72) + 8);
        gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
        gm_t6j6smj7qoctu t78;
        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t75);
        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 16), t77);
        gm_t53at80pfdus3 t79;
        GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t79 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t79 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t79 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t79 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)12ULL));
        GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t79 + 8), t78);
        gm_t88rcucg1b7uk t80 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t73, &t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t80;
    }
    {
        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_t88rcucg1b7uk t82 = gm_l16;
        gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        gm_tl874t2atnlh3 t84 = gm_l4;
        gm_tmun1frmr8p8u t85;
        memset(&t85, 0, sizeof t85);
        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)34ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 8), t83);
        void * t86 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t82, &t85, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t87 = gm_l4;
        void * t88 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t81, t86, t87);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t88;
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
__attribute__((aligned(4))) void * gm_f_soa_construct_8nun9tl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_construct_8nun9tl F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tjpqvfd72o62u gm_l2; /* info */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    uint64_t gm_l6; /* n */
    gm_b16_8 gm_l7; /* fields */
    uint8_t gm_l10; /* fill */
    void * gm_l12; /* x */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    void * gm_l17; /* part */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    void * gm_l23; /* x */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* k */
    gm_b16_8 gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    void * gm_l31; /* x */
    GM_STACK_CHECK(&F, 2523u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tabb710d9mq2e gm_l32;
    gm_tabb710d9mq2e gm_l33;
    gm_t8ta482bl6be0 gm_l34;
    gm_tftb1odc739t5 gm_l35;
    gm_tftb1odc739t5 gm_l36;
    gm_tabb710d9mq2e gm_l37;
    gm_t8ta482bl6be0 gm_l38;
    gm_tftb1odc739t5 gm_l39;
    gm_tftb1odc739t5 gm_l40;
    {
        void * t27 = gm_l0;
        void * t28 = GM_LD(void *, ((uint8_t *)t27));
        void * t29 = (void *)(((uint8_t *)t28) + 8);
        gm_l5 = t29;
        uint8_t t30 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
        if (t30) {
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)a2) + 8));
            gm_l6 = t31;
        } else {
            void * t32 = gm_l0;
            gm_tl874t2atnlh3 t33 = gm_l4;
            void * t34 = gm_l0;
            gm_t88rcucg1b7uk t35 = gm_l1;
            gm_b16_8 t36 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t34, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t37;
            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
            gm_f_format_qu7vf4f((void *)&gm_l32, (void *)NULL, cx, NULL, t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
            if (!t38) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l32) + 8, gm_srcb4m5qm2daehm, 255, 24);
            gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
            gm_b0_1 t41 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t32, t33, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t42 = gm_l0;
            void * t43 = GM_LD(void *, ((uint8_t *)t42));
            gm_tl874t2atnlh3 t44 = gm_l4;
            void * t45 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t45;
            goto gm_fret;
        }
        void * t46 = gm_l0;
        void * t47 = GM_LD(void *, ((uint8_t *)t46));
        uint8_t t48 = gm_f_soa_generic_kvk21mq(t47, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t48) {
            void * t49 = gm_l0;
            void * t50 = gm_l0;
            gm_t88rcucg1b7uk t51 = gm_l1;
            gm_tjpqvfd72o62u t52 = GM_LD(gm_tjpqvfd72o62u, ((uint8_t *)a2));
            gm_b16_8 t53 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t50, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t54;
            GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t53);
            gm_f_format_60vq8qs((void *)&gm_l33, (void *)NULL, cx, NULL, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l33))[0] != 0);
            if (!t55) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l33) + 8, gm_srcb4m5qm2daehm, 259, 42);
            gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l33) + 8));
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
            gm_tl874t2atnlh3 t58 = gm_l4;
            void * t59 = gm_f_soa_needs_fields_vtvc2fa((void *)NULL, cx, NULL, t49, &t52, t57, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t59;
            goto gm_fret;
        }
        void * t60 = gm_l0;
        void * t61 = GM_LD(void *, ((uint8_t *)t60));
        gm_b16_8 t62 = gm_f_soa_fields_dg06fgc(t61, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        gm_l7 = t62;
        gm_trqfvmjtt4sij t63;
        gm_f_list_ir0h3tc_2((void *)&t63, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t63;
        gm_trqfvmjtt4sij t64;
        gm_f_list_vp1djv1_2((void *)&t64, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t64;
        gm_l10 = ((uint8_t)0);
        {
            {
                uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t66 = ((t65 == ((uint64_t)1ULL)));
                if (!t66) {
                    goto gm_lb2;
                }
                void * t67 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t68)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t68, gm_srcb4m5qm2daehm, 265, 39);
                uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t67) + (uintptr_t)((uint64_t)0ULL) * 144) + 0));
                uint8_t t70 = (uint8_t)(t69 == ((uint8_t)1ULL));
                if (!t70) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t67) + (uintptr_t)((uint64_t)0ULL) * 144) + 8), 120);
                gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                gm_b16_8 t72;
                GM_ST(void *, (uint8_t *)&t72, (void *)(gm_spevct0q3cjgb));
                GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(4));
                uint8_t t73 = (gm_eq0iqiubfm7e(((uint8_t *)&t71), ((uint8_t *)&t72)));
                if (t73) {
                    gm_l10 = ((uint8_t)1);
                    void * t74 = gm_l0;
                    void * t75 = (void *)(((uint8_t *)&F.l11) + 32);
                    gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
                    void * t77 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t74, t75, t76);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t77;
                    void * t78 = gm_l0;
                    void * t79 = gm_l12;
                    void * t80 = (void *)((uint8_t *)&F.l8);
                    void * t81 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t78, t79, t80);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l12 = t81;
                    gm_b16_8 t82 = gm_l7;
                    gm_l13 = t82;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t83 = gm_l14;
                            uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t85 = (t83 < t84);
                            if (!t85) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    uint64_t t86 = gm_l14;
                                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t89 = gm_l14;
                                    gm_t0mglksrkfa5e t90 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t87) + (uintptr_t)t89 * 40));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l34 + 0), t86);
                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l34 + 8), t90);
                                }
                                {
                                    {
                                        uint64_t t91 = GM_LD(uint64_t, ((uint8_t *)&gm_l34));
                                        gm_l15 = t91;
                                        {
                                            memmove(((uint8_t *)&F.l16), (((uint8_t *)&gm_l34) + 8), 40);
                                        }
                                        {
                                            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                                            void * t93 = gm_l12;
                                            void * t94 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t93);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint64_t t95 = gm_l15;
                                            if (!((uint64_t)(t95) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcb4m5qm2daehm, 271, 64);
                                            uint32_t t96 = (uint32_t)t95;
                                            gm_tbl8il92l97ut t97;
                                            GM_ST(uint32_t, (uint8_t *)&t97 + 12, 0);
                                            GM_ST(void *, ((uint8_t *)&t97 + 0), t94);
                                            GM_ST(uint32_t, ((uint8_t *)&t97 + 8), t96);
                                            gm_tl874t2atnlh3 t98 = gm_l4;
                                            gm_tmun1frmr8p8u t99;
                                            memset(&t99, 0, sizeof t99);
                                            GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)18ULL));
                                            GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t99 + 8), t97);
                                            void * t100 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t92, &t99, t98);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l17 = t100;
                                        }
                                        {
                                            void * t101 = (void *)((uint8_t *)&F.l9);
                                            void * t102 = gm_l5;
                                            uint64_t t103 = gm_l6;
                                            gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l16) + 16));
                                            gm_t88rcucg1b7uk t105 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t102, t103, t104);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t106 = gm_l17;
                                            gm_tl874t2atnlh3 t107 = gm_l4;
                                            gm_tmun1frmr8p8u t108;
                                            memset(&t108, 0, sizeof t108);
                                            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)36ULL));
                                            GM_ST(void *, ((uint8_t *)&t108 + 8), t106);
                                            void * t109 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t105, &t108, t107);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tftb1odc739t5 t110 = gm_f_push_d943vgp_2(t101, &(*(gm_th7vjdre624ls *)((uint8_t *)t109)));
                                            gm_l35 = t110;
                                        }
                                        uint8_t t111 = (uint8_t)!((((uint8_t *)&gm_l35))[0] != 0);
                                        if (!t111) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l35) + 1, gm_srcb4m5qm2daehm, 272, 17);
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 270, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t112 = gm_l14;
                            uint64_t r113; bool o114 = __builtin_add_overflow(t112, ((uint64_t)1ULL), &r113);
                            uint64_t t115 = r113;
                            gm_l14 = t115;
                        }
                    }
gm_lb3:;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        uint8_t t116 = gm_l10;
        uint8_t t117 = (uint8_t)!t116;
        if (t117) {
            gm_trqfvmjtt4sij t118;
            gm_f_list_s1kpkpr((void *)&t118, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l18 = t118;
            gm_b16_8 t119 = gm_l3;
            gm_l19 = t119;
            gm_l20 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t120 = gm_l20;
                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint8_t t122 = (t120 < t121);
                    if (!t122) {
                        goto gm_lb8;
                    }
                    {
                        void * t123 = GM_LD(void *, ((uint8_t *)&gm_l19));
                        uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                        uint64_t t125 = gm_l20;
                        {
                            {
                                memmove(((uint8_t *)&F.l21), (((uint8_t *)t123) + (uintptr_t)t125 * 144), 144);
                                {
                                    {
                                        uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&F.l21) + 0));
                                        uint8_t t127 = (uint8_t)(t126 == ((uint8_t)0ULL));
                                        if (!t127) {
                                            goto gm_lb14;
                                        }
                                        memmove(((uint8_t *)&F.l22), (((uint8_t *)&F.l21) + 8), 88);
                                        void * t128 = gm_l0;
                                        void * t129 = (void *)((uint8_t *)&F.l22);
                                        gm_t88rcucg1b7uk t130 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
                                        void * t131 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t128, t129, t130);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l23 = t131;
                                        void * t132 = (void *)((uint8_t *)&F.l18);
                                        void * t133 = gm_l0;
                                        void * t134 = gm_l23;
                                        void * t135 = (void *)((uint8_t *)&F.l8);
                                        void * t136 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t133, t134, t135);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tftb1odc739t5 t137 = gm_f_push_pf02nv6(t132, t136);
                                        gm_l36 = t137;
                                        uint8_t t138 = (uint8_t)!((((uint8_t *)&gm_l36))[0] != 0);
                                        if (!t138) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l36) + 1, gm_srcb4m5qm2daehm, 282, 21);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        void * t139 = gm_l0;
                                        gm_tl874t2atnlh3 t140 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l21) + 128));
                                        gm_b16_8 t141;
                                        GM_ST(void *, (uint8_t *)&t141, (void *)(gm_s06mk2gjnlvf8));
                                        GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(72));
                                        gm_b0_1 t142 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t139, t140, t141);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t143 = gm_l0;
                                        void * t144 = GM_LD(void *, ((uint8_t *)t143));
                                        gm_tl874t2atnlh3 t145 = gm_l4;
                                        void * t146 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t144, t145);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t146;
                                        goto gm_fret;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 279, 13);
                                }
gm_lb13:;
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 278, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t147 = gm_l20;
                    uint64_t r148; bool o149 = __builtin_add_overflow(t147, ((uint64_t)1ULL), &r148);
                    uint64_t t150 = r148;
                    gm_l20 = t150;
                }
            }
gm_lb8:;
            uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
            uint64_t t152 = (uint64_t)t151;
            uint64_t t153 = gm_l6;
            uint8_t t154 = (!(t152 == t153));
            if (t154) {
                {
                    void * t155 = gm_l0;
                    gm_tl874t2atnlh3 t156 = gm_l4;
                    void * t157 = gm_l0;
                    gm_t88rcucg1b7uk t158 = gm_l1;
                    gm_b16_8 t159 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t157, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t160 = gm_l6;
                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
                    gm_b16_8 t162 = gm_f_given_27f1vc1((void *)NULL, cx, NULL, t161);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tq3m5qgvkpje8 t163;
                    GM_ST(gm_b16_8, ((uint8_t *)&t163 + 0), t159);
                    GM_ST(uint64_t, ((uint8_t *)&t163 + 16), t160);
                    GM_ST(gm_b16_8, ((uint8_t *)&t163 + 24), t162);
                    gm_f_format_blrf705((void *)&gm_l37, (void *)NULL, cx, NULL, &t163);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t164 = (uint8_t)!((((uint8_t *)&gm_l37))[0] != 0);
                    if (!t164) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l37) + 8, gm_srcb4m5qm2daehm, 291, 28);
                    gm_b16_8 t165 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l37) + 8));
                    gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)&t165));
                    gm_b0_1 t167 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t155, t156, t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t168 = gm_l0;
                void * t169 = GM_LD(void *, ((uint8_t *)t168));
                gm_tl874t2atnlh3 t170 = gm_l4;
                void * t171 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t169, t170);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t171;
                goto gm_fret;
            }
            gm_b16_8 t172 = gm_l7;
            gm_l24 = t172;
            gm_l25 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t173 = gm_l25;
                    uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                    uint8_t t175 = (t173 < t174);
                    if (!t175) {
                        goto gm_lb16;
                    }
                    {
                        {
                            uint64_t t176 = gm_l25;
                            void * t177 = GM_LD(void *, ((uint8_t *)&gm_l24));
                            uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint64_t t179 = gm_l25;
                            gm_t0mglksrkfa5e t180 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t177) + (uintptr_t)t179 * 40));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l38 + 0), t176);
                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l38 + 8), t180);
                        }
                        {
                            {
                                uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&gm_l38));
                                gm_l26 = t181;
                                {
                                    memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l38) + 8), 40);
                                }
                                {
                                    gm_trqfvmjtt4sij t182;
                                    gm_f_list_vp1djv1_2((void *)&t182, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l28 = t182;
                                }
                                gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                gm_l29 = t183;
                                gm_l30 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t184 = gm_l30;
                                        uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        uint8_t t186 = (t184 < t185);
                                        if (!t186) {
                                            goto gm_lb21;
                                        }
                                        {
                                            void * t187 = GM_LD(void *, ((uint8_t *)&gm_l29));
                                            uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                            uint64_t t189 = gm_l30;
                                            {
                                                {
                                                    void * t190 = GM_LD(void *, (((uint8_t *)t187) + (uintptr_t)t189 * 8));
                                                    gm_l31 = t190;
                                                    {
                                                        void * t191 = (void *)((uint8_t *)&F.l28);
                                                        gm_t88rcucg1b7uk t192 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                                        void * t193 = gm_l31;
                                                        void * t194 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t193);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint64_t t195 = gm_l26;
                                                        if (!((uint64_t)(t195) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcb4m5qm2daehm, 296, 80);
                                                        uint32_t t196 = (uint32_t)t195;
                                                        gm_tbl8il92l97ut t197;
                                                        GM_ST(uint32_t, (uint8_t *)&t197 + 12, 0);
                                                        GM_ST(void *, ((uint8_t *)&t197 + 0), t194);
                                                        GM_ST(uint32_t, ((uint8_t *)&t197 + 8), t196);
                                                        gm_tl874t2atnlh3 t198 = gm_l4;
                                                        gm_tmun1frmr8p8u t199;
                                                        memset(&t199, 0, sizeof t199);
                                                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)18ULL));
                                                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t199 + 8), t197);
                                                        void * t200 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t192, &t199, t198);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_tftb1odc739t5 t201 = gm_f_push_d943vgp_2(t191, &(*(gm_th7vjdre624ls *)((uint8_t *)t200)));
                                                        gm_l39 = t201;
                                                    }
                                                    uint8_t t202 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                                                    if (!t202) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l39) + 1, gm_srcb4m5qm2daehm, 296, 30);
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 296, 13);
                                            }
gm_lb24:;
                                        }
gm_lb23:;
                                        uint64_t t203 = gm_l30;
                                        uint64_t r204; bool o205 = __builtin_add_overflow(t203, ((uint64_t)1ULL), &r204);
                                        uint64_t t206 = r204;
                                        gm_l30 = t206;
                                    }
                                }
gm_lb21:;
                                {
                                    void * t207 = (void *)((uint8_t *)&F.l9);
                                    void * t208 = gm_l5;
                                    uint64_t t209 = gm_l6;
                                    gm_t88rcucg1b7uk t210 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                    gm_t88rcucg1b7uk t211 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t208, t209, t210);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                    gm_tl874t2atnlh3 t213 = gm_l4;
                                    gm_tmun1frmr8p8u t214;
                                    memset(&t214, 0, sizeof t214);
                                    GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)35ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t214 + 8), t212);
                                    void * t215 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t211, &t214, t213);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tftb1odc739t5 t216 = gm_f_push_d943vgp_2(t207, &(*(gm_th7vjdre624ls *)((uint8_t *)t215)));
                                    gm_l40 = t216;
                                }
                                uint8_t t217 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                                if (!t217) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l40) + 1, gm_srcb4m5qm2daehm, 297, 13);
                                goto gm_lb19;
                            }
gm_lb20:;
                            gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 294, 9);
                        }
gm_lb19:;
                    }
gm_lb18:;
                    uint64_t t218 = gm_l25;
                    uint64_t r219; bool o220 = __builtin_add_overflow(t218, ((uint64_t)1ULL), &r219);
                    uint64_t t221 = r219;
                    gm_l25 = t221;
                }
            }
gm_lb16:;
        }
    }
    {
        gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        gm_t88rcucg1b7uk t223 = gm_l1;
        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_tl874t2atnlh3 t225 = gm_l4;
        gm_tmun1frmr8p8u t226;
        memset(&t226, 0, sizeof t226);
        GM_ST(uint8_t, ((uint8_t *)&t226 + 0), ((uint8_t)34ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t226 + 8), t224);
        void * t227 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t223, &t226, t225);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t228 = gm_l4;
        void * t229 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t222, t227, t228);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t229;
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
__attribute__((aligned(4))) void * gm_f_soa_copy_from_vrsguuh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_copy_from_vrsguuh F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_tjpqvfd72o62u gm_l2; /* info */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    gm_tqs5p4n2tq19v gm_l6; /* mutability */
    uint8_t gm_l7; /* writable */
    uint8_t gm_l8; /* m */
    gm_b16_8 gm_l9; /* what */
    void * gm_l11; /* dst */
    gm_t88rcucg1b7uk gm_l12; /* src_ty */
    void * gm_l13; /* src */
    gm_t5fru0lp11n7t gm_l14; /* <temporary array> */
    void * gm_l15; /* copy */
    GM_STACK_CHECK(&F, 1081u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_b16_8 gm_l18;
    uint8_t gm_l19;
    gm_tabb710d9mq2e gm_l20;
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    void * t15 = (void *)(((uint8_t *)t14) + 8);
    gm_l5 = t15;
    gm_tqs5p4n2tq19v t16;
    memset(&t16, 0, sizeof t16);
    gm_l6 = t16;
    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a2) + 24));
    uint8_t t18 = (uint8_t)!t17;
    gm_l7 = t18;
    {
        {
            uint8_t t19 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
            if (t19) {
                goto gm_lb2;
            }
            gm_l16 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l16 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 430, 8);
    }
gm_lb1:;
    uint8_t t20 = gm_l16;
    if (t20) {
        void * t21 = gm_l0;
        void * t22 = gm_l1;
        gm_tqs5p4n2tq19v t23 = gm_f_place_mutability_0tlm4g8(t21, t22);
        gm_l6 = t23;
        gm_l7 = ((uint8_t)0);
        {
            {
                uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (!t24) {
                    goto gm_lb5;
                }
                uint8_t t25 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                gm_l8 = t25;
                uint8_t t26 = gm_l8;
                gm_l7 = t26;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
    }
    uint8_t t27 = gm_l7;
    uint8_t t28 = (uint8_t)!t27;
    if (t28) {
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sf24jo61ba8vn));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(22));
        gm_l9 = t29;
        {
            {
                uint8_t t30 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
                if (t30) {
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
            gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 437, 12);
        }
gm_lb6:;
        uint8_t t31 = gm_l17;
        if (t31) {
            {
                {
                    uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                    if (t32) {
                        goto gm_lb10;
                    }
                    gm_l19 = ((uint8_t)1);
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    gm_l19 = ((uint8_t)0);
                    goto gm_lb9;
                }
gm_lb11:;
                gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 438, 23);
            }
gm_lb9:;
            uint8_t t33 = gm_l19;
            if (t33) {
                gm_b16_8 t34;
                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_scnj362636897));
                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(24));
                gm_l18 = t34;
            } else {
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sr5or4g6pm2gc));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(25));
                gm_l18 = t35;
            }
            gm_b16_8 t36 = gm_l18;
            gm_l9 = t36;
        }
        void * t37 = gm_l0;
        gm_tl874t2atnlh3 t38 = gm_l4;
        gm_b16_8 t39 = gm_l9;
        gm_tnpifv20irnph t40;
        GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t39);
        gm_f_format_kgkjlf6((void *)&gm_l20, (void *)NULL, cx, NULL, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
        if (!t41) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 8, gm_srcb4m5qm2daehm, 440, 24);
        gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
        gm_b0_1 t44 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t37, t38, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t45 = gm_l0;
    gm_b16_8 t46 = gm_l3;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sgvvkov5kvprt));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(9));
    gm_tl874t2atnlh3 t48 = gm_l4;
    uint8_t t49 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t45, t46, ((uint64_t)1ULL), t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t50 = (uint8_t)!t49;
    if (t50) {
        void * t51 = gm_l0;
        void * t52 = GM_LD(void *, ((uint8_t *)t51));
        gm_tl874t2atnlh3 t53 = gm_l4;
        void * t54 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t52, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t54;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t55;
        gm_f_list_ir0h3tc_2((void *)&t55, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t55;
    }
    {
        void * t56 = gm_l0;
        void * t57 = gm_l1;
        void * t58 = (void *)((uint8_t *)&F.l10);
        void * t59 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t56, t57, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t59;
    }
    void * t60 = gm_l0;
    void * t61 = GM_LD(void *, ((uint8_t *)t60));
    gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
    gm_tf5srh4mp4b3i t63;
    memset(&t63, 0, sizeof t63);
    gm_tl874t2atnlh3 t64 = gm_l4;
    gm_t88rcucg1b7uk t65 = gm_f_soa_type_42lvsj0((void *)NULL, cx, NULL, t61, t62, t63, ((uint8_t)1), t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t65;
    void * t66 = gm_l0;
    gm_b16_8 t67 = gm_l3;
    gm_t88rcucg1b7uk t68 = gm_l12;
    gm_tl874t2atnlh3 t69 = gm_l4;
    void * t70 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t66, t67, ((uint64_t)0ULL), t68, t69);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t70;
    void * t71 = gm_l5;
    void * t72 = gm_l13;
    gm_t88rcucg1b7uk t73 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t72));
    uint8_t t74 = gm_f_is_error_8k27gd1(t71, GM_CONV(gm_csguankko4lmhd, t73));
    if (t74) {
        void * t75 = gm_l0;
        void * t76 = GM_LD(void *, ((uint8_t *)t75));
        gm_tl874t2atnlh3 t77 = gm_l4;
        void * t78 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t76, t77);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t78;
        goto gm_fret;
    }
    void * t79 = gm_l0;
    void * t80 = gm_l13;
    void * t81 = (void *)((uint8_t *)&F.l10);
    void * t82 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t79, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t82;
    {
        void * t83 = gm_l0;
        void * t84 = GM_LD(void *, ((uint8_t *)t83));
        uint8_t t85 = gm_f_soa_generic_kvk21mq(t84, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t85) {
            void * t86 = gm_l5;
            gm_t88rcucg1b7uk t87 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t88 = gm_l11;
            void * t89 = gm_l13;
            gm_t5fru0lp11n7t t90;
            GM_ST(void *, ((uint8_t *)&t90 + 0), t88);
            GM_ST(void *, ((uint8_t *)&t90 + 8), t89);
            gm_tesaltf0mhcki t91;
            GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)7ULL));
            gm_l14 = t90;
            void * t92 = (void *)((uint8_t *)&gm_l14);
            uint64_t t93 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t94;
            GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t92 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
            gm_b16_8 t95 = gm_f_soa_args_mnec87i((void *)NULL, cx, NULL, t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tandvbt63uk7n t96;
            GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
            GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t96 + 0), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t96 + 8), t95);
            gm_tl874t2atnlh3 t97 = gm_l4;
            gm_tmun1frmr8p8u t98;
            memset(&t98, 0, sizeof t98);
            GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)57ULL));
            GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t98 + 8), t96);
            void * t99 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t87, &t98, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t99;
        } else {
            void * t100 = gm_l0;
            void * t101 = GM_LD(void *, ((uint8_t *)t100));
            void * t102 = gm_l11;
            void * t103 = gm_l13;
            gm_tl874t2atnlh3 t104 = gm_l4;
            void * t105 = gm_f_soa_copy_columns_s4nhe5h((void *)NULL, cx, NULL, t101, t102, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t105;
        }
    }
    gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    void * t107 = gm_l15;
    gm_tl874t2atnlh3 t108 = gm_l4;
    void * t109 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t106, t107, t108);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t109;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_soa_core_use_n5drmrl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_soa_core_use_n5drmrl F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint32_t gm_l3; /* f */
    gm_tnpifv20irnph gm_l4; /* effects */
    GM_STACK_CHECK(&F, 285u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l5;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss496b65r9omj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_l1;
    gm_t9805qtonbsag t5 = gm_f_core_fn_uts2vhe((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l5))[4] != 0);
    if (t6) {
        uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l5));
        gm_l3 = t7;
    } else {
        void * t8 = gm_l0;
        gm_tl874t2atnlh3 t9 = gm_l2;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sfflovsm8rlpo));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(50));
        gm_b0_1 t11 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t8, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 344));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 344) + 8));
    uint32_t t16 = gm_l3;
    uint64_t t17 = (uint64_t)t16;
    if ((uintptr_t)t17 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t17, t15, gm_srcb4m5qm2daehm, 375, 16);
    gm_tnpifv20irnph t18 = GM_LD(gm_tnpifv20irnph, ((((uint8_t *)t14) + (uintptr_t)t17 * 136) + 64));
    gm_l4 = t18;
    void * t19 = gm_l0;
    void * t20 = (void *)((uint8_t *)&gm_l4);
    gm_tl874t2atnlh3 t21 = gm_l2;
    gm_b0_1 t22 = gm_f_record_effects_0eel5vu((void *)NULL, cx, NULL, t19, t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t23 = gm_l0;
    gm_tl874t2atnlh3 t24 = gm_l2;
    void * t25 = gm_f_source_location_nc1oola((void *)NULL, cx, NULL, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_soa_deref_uiefo9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_soa_deref_uiefo9t F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* pointee */
    GM_STACK_CHECK(&F, 353u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t53at80pfdus3 gm_l4;
    uint8_t gm_l5;
    gm_t8cc1mtbrhlpt gm_l6;
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 96);
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = gm_l1;
    gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t11));
    gm_t88rcucg1b7uk t13 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t8, t10, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t13;
    {
        {
            {
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, ((uint8_t *)t14));
                void * t16 = (void *)(((uint8_t *)t15) + 8);
                gm_t88rcucg1b7uk t17 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l4, t16, GM_CONV(gm_csguankko4lmhd, t17));
            }
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)8ULL));
            if (!t19) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l4) + 8) + 4));
            gm_l3 = t20;
            {
                void * t21 = gm_l0;
                void * t22 = GM_LD(void *, ((uint8_t *)t21));
                gm_t88rcucg1b7uk t23 = gm_l3;
                gm_f_soa_info_pq4q43l((void *)&gm_l6, t22, GM_CONV(gm_csguankko4lmhd, t23));
            }
            {
                {
                    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l6))[32] != 0);
                    if (t24) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 22, 12);
            }
gm_lb3:;
            uint8_t t25 = gm_l5;
            if (t25) {
                gm_t88rcucg1b7uk t26 = gm_l3;
                void * t27 = gm_l1;
                void * t28 = gm_l1;
                gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 72));
                gm_tmun1frmr8p8u t30;
                memset(&t30, 0, sizeof t30);
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)17ULL));
                GM_ST(void *, ((uint8_t *)&t30 + 8), t27);
                void * t31 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t26, &t30, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t31;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t32 = gm_l1;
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
inline __attribute__((aligned(4))) void * gm_f_soa_element_04p1d8c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_element_04p1d8c F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_tjpqvfd72o62u gm_l2; /* info */
    void * gm_l3; /* index_ast */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l6; /* v */
    void * gm_l7; /* i */
    void * gm_l8; /* g */
    GM_STACK_CHECK(&F, 412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tftb1odc739t5 gm_l9;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ir0h3tc_2((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t2;
    }
    {
        void * t3 = gm_l0;
        void * t4 = gm_l1;
        void * t5 = (void *)((uint8_t *)&F.l5);
        void * t6 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t3, t4, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t6;
    }
    void * t7 = gm_l0;
    void * t8 = gm_l3;
    void * t9 = gm_f_soa_index_value_rabl6gs((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t9;
    void * t10 = gm_l0;
    void * t11 = gm_l7;
    void * t12 = (void *)((uint8_t *)&F.l5);
    void * t13 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t10, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t13;
    {
        void * t14 = gm_l0;
        void * t15 = gm_l6;
        void * t16 = gm_l7;
        gm_tl874t2atnlh3 t17 = gm_l4;
        void * t18 = gm_f_soa_gather_7oos4rn((void *)NULL, cx, NULL, t14, t15, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t18;
    }
    gm_tl874t2atnlh3 t19 = gm_l4;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t21) + 2624));
    uint8_t t23 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t22) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t22))) + i * 12, ((uint8_t *)&t19))) { t23 = 1; break; }
    uint8_t t24 = (uint8_t)(t23);
    uint8_t t25 = (uint8_t)!t24;
    if (t25) {
        void * t26 = gm_l0;
        void * t27 = GM_LD(void *, ((uint8_t *)t26));
        void * t28 = (void *)(((uint8_t *)t27) + 2624);
        gm_tl874t2atnlh3 t29 = gm_l4;
        gm_tftb1odc739t5 t30 = gm_f_push_0mk7udh(t28, GM_CONV(gm_cseahvg8v7p0vs, t29));
        gm_l9 = t30;
        uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
        if (!t31) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l9) + 1, gm_srcb4m5qm2daehm, 108, 39);
    }
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    void * t33 = gm_l8;
    gm_tl874t2atnlh3 t34 = gm_l4;
    void * t35 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t32, t33, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_soa_element_field_lo71q0l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, const void * a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_soa_element_field_lo71q0l F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_tjpqvfd72o62u gm_l2; /* info */
    void * gm_l3; /* index_ast */
    gm_t08olq97rscn3 gm_l4; /* name */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_b16_8 gm_l6; /* fields */
    uint64_t gm_l7; /* k */
    void * gm_l8; /* col */
    void * gm_l9; /* i */
    GM_STACK_CHECK(&F, 1028u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l5 = a5;
    gm_tabb710d9mq2e gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    gm_tabb710d9mq2e gm_l12;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        uint8_t t4 = gm_f_soa_generic_kvk21mq(t3, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t4) {
            void * t5 = gm_l0;
            void * t6 = gm_l3;
            gm_tkn42u7na3t81 t7;
            memset(&t7, 0, sizeof t7);
            void * t8 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t5, t6, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t9 = gm_l0;
                gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)a4));
                gm_tnpifv20irnph t11;
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t10);
                gm_tjpqvfd72o62u t12 = GM_LD(gm_tjpqvfd72o62u, ((uint8_t *)a2));
                gm_f_format_te2qqk4((void *)&gm_l10, (void *)NULL, cx, NULL, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (!t13) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l10) + 8, gm_srcb4m5qm2daehm, 116, 42);
                gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
                gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
                gm_tl874t2atnlh3 t16 = gm_l5;
                void * t17 = gm_f_soa_needs_fields_vtvc2fa((void *)NULL, cx, NULL, t9, &t12, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t17;
                goto gm_fret;
            }
        }
    }
    {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        gm_b16_8 t20 = gm_f_soa_fields_dg06fgc(t19, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        gm_l6 = t20;
    }
    gm_b16_8 t21 = gm_l6;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)a4));
    gm_tf5srh4mp4b3i t23 = gm_f_soa_field_index_tas8jh7(t21, t22);
    gm_l11 = t23;
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
    if (t24) {
        uint64_t t25 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
        gm_l7 = t25;
    } else {
        void * t26 = gm_l0;
        void * t27 = gm_l3;
        gm_tkn42u7na3t81 t28;
        memset(&t28, 0, sizeof t28);
        void * t29 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t26, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t30 = gm_l0;
            gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a4) + 16));
            void * t32 = gm_l0;
            gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
            gm_b16_8 t34 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)a4));
            gm_t6j6smj7qoctu t36;
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t34);
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 16), t35);
            gm_f_format_htqqv8t((void *)&gm_l12, (void *)NULL, cx, NULL, &t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
            if (!t37) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 8, gm_srcb4m5qm2daehm, 121, 29);
            gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_b0_1 t40 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t30, t31, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t41 = gm_l0;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        gm_tl874t2atnlh3 t43 = gm_l5;
        void * t44 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t42, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t44;
        goto gm_fret;
    }
    void * t45 = gm_l0;
    void * t46 = GM_LD(void *, ((uint8_t *)&gm_l6));
    uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
    uint64_t t48 = gm_l7;
    if ((uintptr_t)t48 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t48, t47, gm_srcb4m5qm2daehm, 124, 34);
    gm_t9qkh0rsooc8d t49 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t46) + (uintptr_t)t48 * 40) + 20));
    gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
    uint8_t t51 = gm_f_field_visible_here_20vnoda(t45, t49, GM_CONV(gm_csguankko4lmhd, t50));
    uint8_t t52 = (uint8_t)!t51;
    if (t52) {
        void * t53 = gm_l0;
        gm_tl874t2atnlh3 t54 = gm_l5;
        void * t55 = gm_l0;
        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)a4));
        gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t t60 = gm_l7;
        if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srcb4m5qm2daehm, 125, 71);
        gm_t9qkh0rsooc8d t61 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t58) + (uintptr_t)t60 * 40) + 20));
        gm_b16_8 t62 = gm_f_hidden_field_message_b0pdek7((void *)NULL, cx, NULL, t55, t56, t57, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t63 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t54, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t64 = gm_l0;
        void * t65 = gm_l1;
        uint64_t t66 = gm_l7;
        gm_tl874t2atnlh3 t67 = gm_l5;
        void * t68 = gm_f_soa_column_once_ads8l3i((void *)NULL, cx, NULL, t64, t65, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t68;
    }
    void * t69 = gm_l0;
    void * t70 = gm_l3;
    void * t71 = gm_f_soa_index_value_rabl6gs((void *)NULL, cx, NULL, t69, t70);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t71;
    {
        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t t74 = gm_l7;
        if ((uintptr_t)t74 >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)t74, t73, gm_srcb4m5qm2daehm, 129, 19);
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t72) + (uintptr_t)t74 * 40) + 16));
        void * t76 = gm_l8;
        void * t77 = gm_l9;
        gm_tlcl4u558l6p5 t78;
        GM_ST(uint8_t, (uint8_t *)&t78 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t78 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t78 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t78 + 0), t76);
        GM_ST(void *, ((uint8_t *)&t78 + 8), t77);
        GM_ST(uint8_t, ((uint8_t *)&t78 + 16), ((uint8_t)1));
        gm_tl874t2atnlh3 t79 = gm_l5;
        gm_tmun1frmr8p8u t80;
        memset(&t80, 0, sizeof t80);
        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)19ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t80 + 8), t78);
        void * t81 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t75, &t80, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t81;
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
__attribute__((aligned(4))) void * gm_f_soa_eq_ho8ji9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3, uint8_t a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_soa_eq_ho8ji9t F;
    void * gm_l0; /* cx */
    void * gm_l1; /* l */
    void * gm_l2; /* r */
    gm_tjpqvfd72o62u gm_l3; /* info */
    uint8_t gm_l4; /* negated */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    void * gm_l8; /* lv */
    void * gm_l9; /* rv */
    void * gm_l10; /* all */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    void * gm_l14; /* a */
    void * gm_l15; /* b */
    void * gm_l16; /* eq */
    void * gm_l17; /* x */
    void * gm_l18; /* e */
    GM_STACK_CHECK(&F, 1071u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    gm_l5 = a5;
    gm_b16_8 gm_l19;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_l6 = t11;
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, ((uint8_t *)t12));
        uint8_t t14 = gm_f_soa_generic_kvk21mq(t13, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)));
        if (t14) {
            void * t15 = gm_l0;
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_st9n2vprlv3c1));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(21));
            gm_tl874t2atnlh3 t17 = gm_l5;
            void * t18 = gm_f_soa_needs_fields_vtvc2fa((void *)NULL, cx, NULL, t15, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t18;
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_ir0h3tc_2((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t19;
    }
    {
        void * t20 = gm_l0;
        void * t21 = gm_l1;
        void * t22 = (void *)((uint8_t *)&F.l7);
        void * t23 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t20, t21, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t23;
    }
    {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        void * t26 = (void *)((uint8_t *)&F.l7);
        void * t27 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t24, t25, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t27;
    }
    gm_l10 = ((void *)0);
    gm_l12 = ((uint64_t)0ULL);
    {
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_b16_8 t30 = gm_f_soa_fields_dg06fgc(t29, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)));
        gm_l19 = t30;
    }
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
    gm_l11 = t31;
    {
        for (;;) {
            uint64_t t32 = gm_l12;
            uint64_t t33 = gm_l11;
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t35 = gm_l12;
                        gm_l13 = t35;
                        {
                            void * t36 = gm_l0;
                            void * t37 = GM_LD(void *, ((uint8_t *)t36));
                            void * t38 = gm_l8;
                            uint64_t t39 = gm_l13;
                            gm_tl874t2atnlh3 t40 = gm_l5;
                            void * t41 = gm_f_soa_column_7a5htvb((void *)NULL, cx, NULL, t37, t38, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t39, t40);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l14 = t41;
                        }
                        {
                            void * t42 = gm_l0;
                            void * t43 = GM_LD(void *, ((uint8_t *)t42));
                            void * t44 = gm_l9;
                            uint64_t t45 = gm_l13;
                            gm_tl874t2atnlh3 t46 = gm_l5;
                            void * t47 = gm_f_soa_column_7a5htvb((void *)NULL, cx, NULL, t43, t44, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l3)), t45, t46);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l15 = t47;
                        }
                        {
                            void * t48 = gm_l6;
                            gm_t88rcucg1b7uk t49 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t48);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t50 = gm_l14;
                            void * t51 = gm_l15;
                            gm_tlcl4u558l6p5 t52;
                            GM_ST(uint8_t, (uint8_t *)&t52 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t52 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t52 + 20, 0);
                            GM_ST(void *, ((uint8_t *)&t52 + 0), t50);
                            GM_ST(void *, ((uint8_t *)&t52 + 8), t51);
                            GM_ST(uint8_t, ((uint8_t *)&t52 + 16), ((uint8_t)0));
                            gm_tl874t2atnlh3 t53 = gm_l5;
                            gm_tmun1frmr8p8u t54;
                            memset(&t54, 0, sizeof t54);
                            GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)42ULL));
                            GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t54 + 8), t52);
                            void * t55 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t49, &t54, t53);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l16 = t55;
                        }
                        {
                            {
                                uint8_t t56 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
                                if (!t56) {
                                    goto gm_lb7;
                                }
                                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                gm_l17 = t57;
                                {
                                    void * t58 = gm_l6;
                                    gm_t88rcucg1b7uk t59 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t58);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t60 = gm_l17;
                                    void * t61 = gm_l16;
                                    gm_ta612fil812pm t62;
                                    GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t62 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)1));
                                    GM_ST(void *, ((uint8_t *)&t62 + 8), t60);
                                    GM_ST(void *, ((uint8_t *)&t62 + 16), t61);
                                    gm_tl874t2atnlh3 t63 = gm_l5;
                                    gm_tmun1frmr8p8u t64;
                                    memset(&t64, 0, sizeof t64);
                                    GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)30ULL));
                                    GM_ST(gm_ta612fil812pm, ((uint8_t *)&t64 + 8), t62);
                                    void * t65 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t59, &t64, t63);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l10 = t65;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t66 = gm_l16;
                            gm_l10 = t66;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 329, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l12;
            uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
            uint64_t t70 = r68;
            gm_l12 = t70;
        }
    }
gm_lb1:;
    uint8_t t71 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
    if (t71) {
        void * t72 = GM_LD(void *, ((uint8_t *)&gm_l10));
        gm_l18 = t72;
    } else {
        void * t73 = gm_l0;
        void * t74 = GM_LD(void *, ((uint8_t *)t73));
        gm_tl874t2atnlh3 t75 = gm_l5;
        void * t76 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t74, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t76;
        goto gm_fret;
    }
    uint8_t t77 = gm_l4;
    if (t77) {
        void * t78 = gm_l6;
        gm_t88rcucg1b7uk t79 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t80 = gm_l18;
        gm_t9qkh0rsooc8d t81;
        GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)2ULL));
        gm_t8ghgl2jj0qha t82;
        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t82 + 0), t81);
        GM_ST(void *, ((uint8_t *)&t82 + 8), t80);
        gm_tl874t2atnlh3 t83 = gm_l5;
        gm_tmun1frmr8p8u t84;
        memset(&t84, 0, sizeof t84);
        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)28ULL));
        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t84 + 8), t82);
        void * t85 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t79, &t84, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t85;
    }
    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    void * t87 = gm_l18;
    gm_tl874t2atnlh3 t88 = gm_l5;
    void * t89 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t86, t87, t88);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_soa_field_index_tas8jh7(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_soa_field_index_tas8jh7 F;
    gm_b16_8 gm_l0; /* fields */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t8ta482bl6be0 gm_l6;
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
                    gm_t0mglksrkfa5e t15 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t12) + (uintptr_t)t14 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l6 + 0), t11);
                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l6 + 8), t15);
                }
                {
                    {
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t16;
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l6) + 8), 40);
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
                    gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 60, 5);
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
__attribute__((aligned(4))) void * gm_f_soa_for_ovoqsoj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3) {
    struct gm_fr_soa_for_ovoqsoj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* src */
    gm_tjpqvfd72o62u gm_l3; /* info */
    void * gm_l4; /* tys */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_t88rcucg1b7uk gm_l6; /* usize_ */
    void * gm_l8; /* v */
    uint32_t gm_l9; /* i */
    uint32_t gm_l10; /* n */
    void * gm_l11; /* len */
    void * gm_l12; /* item */
    void * gm_l13; /* lp */
    GM_STACK_CHECK(&F, 931u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tftb1odc739t5 gm_l14;
    gm_tftb1odc739t5 gm_l15;
    gm_tftb1odc739t5 gm_l16;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_l4 = t4;
    void * t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t5) + 104));
    gm_l5 = t6;
    void * t7 = gm_l4;
    gm_t88rcucg1b7uk t8 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t8;
    {
        gm_trqfvmjtt4sij t9;
        gm_f_list_ir0h3tc_2((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t9;
    }
    {
        void * t10 = gm_l0;
        void * t11 = gm_l2;
        void * t12 = (void *)((uint8_t *)&F.l7);
        void * t13 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t10, t11, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a3)), t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t13;
    }
    void * t14 = gm_l0;
    gm_t88rcucg1b7uk t15 = gm_l6;
    gm_tl874t2atnlh3 t16 = gm_l5;
    uint32_t t17 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t14, t15, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t17;
    void * t18 = gm_l0;
    gm_t88rcucg1b7uk t19 = gm_l6;
    gm_tl874t2atnlh3 t20 = gm_l5;
    uint32_t t21 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t18, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t21;
    {
        void * t22 = gm_l0;
        void * t23 = gm_l8;
        gm_tl874t2atnlh3 t24 = gm_l5;
        void * t25 = gm_f_soa_len_m9p2hp1((void *)NULL, cx, NULL, t22, t23, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a3)), t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t25;
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l7);
        uint32_t t27 = gm_l9;
        void * t28 = gm_l0;
        void * t29 = GM_LD(void *, ((uint8_t *)t28));
        gm_tl874t2atnlh3 t30 = gm_l5;
        void * t31 = gm_f_usize_lit_a8hojea((void *)NULL, cx, NULL, t29, ((uint64_t)0ULL), t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t32;
        GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t32 + 0), t27);
        GM_ST(void *, ((uint8_t *)&t32 + 8), t31);
        gm_trcmmd12cefb1 t33;
        GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t33 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t33 + 8), t32);
        gm_tftb1odc739t5 t34 = gm_f_push_d6c76ud_2(t26, &t33);
        gm_l14 = t34;
    }
    uint8_t t35 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (!t35) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l14) + 1, gm_srcb4m5qm2daehm, 313, 5);
    {
        void * t36 = (void *)((uint8_t *)&F.l7);
        uint32_t t37 = gm_l10;
        void * t38 = gm_l11;
        gm_ttggq7ng4kp3p t39;
        GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t37);
        GM_ST(void *, ((uint8_t *)&t39 + 8), t38);
        gm_trcmmd12cefb1 t40;
        GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t40 + 8), t39);
        gm_tftb1odc739t5 t41 = gm_f_push_d6c76ud_2(t36, &t40);
        gm_l15 = t41;
    }
    uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (!t42) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srcb4m5qm2daehm, 314, 5);
    {
        void * t43 = gm_l0;
        void * t44 = gm_l8;
        gm_t88rcucg1b7uk t45 = gm_l6;
        uint32_t t46 = gm_l9;
        gm_tl874t2atnlh3 t47 = gm_l5;
        gm_tjpqvfd72o62u t48 = GM_LD(gm_tjpqvfd72o62u, ((uint8_t *)a3));
        gm_tmun1frmr8p8u t49;
        memset(&t49, 0, sizeof t49);
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t49 + 8), t46);
        void * t50 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t45, &t49, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t51 = gm_l5;
        void * t52 = gm_f_soa_gather_7oos4rn((void *)NULL, cx, NULL, t43, t44, &t48, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t52;
    }
    {
        void * t53 = gm_l0;
        void * t54 = gm_l1;
        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a3));
        uint32_t t56 = gm_l9;
        gm_t88rcucg1b7uk t57 = gm_l6;
        gm_t88rcucg1b7uk t58 = gm_l6;
        uint32_t t59 = gm_l10;
        gm_tl874t2atnlh3 t60 = gm_l5;
        gm_tmun1frmr8p8u t61;
        memset(&t61, 0, sizeof t61);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t61 + 8), t59);
        void * t62 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t58, &t61, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t63 = gm_l12;
        void * t64 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t53, t54, t55, t56, t57, t62, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t64;
    }
    {
        void * t65 = (void *)((uint8_t *)&F.l7);
        void * t66 = gm_l13;
        gm_trcmmd12cefb1 t67;
        GM_ST(uint8_t, (uint8_t *)&t67 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t67 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t67 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t67 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t67 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t67 + 8), t66);
        gm_tftb1odc739t5 t68 = gm_f_push_d6c76ud_2(t65, &t67);
        gm_l16 = t68;
    }
    uint8_t t69 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (!t69) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 1, gm_srcb4m5qm2daehm, 317, 5);
    void * t70 = gm_l0;
    void * t71 = GM_LD(void *, ((uint8_t *)t70));
    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_tl874t2atnlh3 t73 = gm_l5;
    void * t74 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t71, t72, t73);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_soa_free_9554eha(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_free_9554eha F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_tjpqvfd72o62u gm_l2; /* info */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* site */
    void * gm_l8; /* v */
    gm_t5fru0lp11n7t gm_l9; /* <temporary array> */
    void * gm_l10; /* call */
    GM_STACK_CHECK(&F, 778u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l11;
    void * gm_l12;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = (void *)(((uint8_t *)t6) + 8);
    gm_l5 = t7;
    {
        {
            uint8_t t8 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
            if (t8) {
                goto gm_lb2;
            }
            gm_l11 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l11 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 408, 8);
    }
gm_lb1:;
    uint8_t t9 = gm_l11;
    if (t9) {
        void * t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l4;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_shvoch74oh0kq));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(58));
        gm_b0_1 t13 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t10, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        gm_tl874t2atnlh3 t16 = gm_l4;
        void * t17 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t17;
        goto gm_fret;
    }
    void * t18 = gm_l0;
    gm_b16_8 t19 = gm_l3;
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(gm_srv4cua6q51nq));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(4));
    gm_tl874t2atnlh3 t21 = gm_l4;
    uint8_t t22 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t18, t19, ((uint64_t)0ULL), t20, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t23 = gm_l0;
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sg7n1u5l63uaa));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(8));
    gm_tl874t2atnlh3 t25 = gm_l4;
    void * t26 = gm_f_soa_core_use_n5drmrl((void *)NULL, cx, NULL, t23, t24, t25);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t26;
    uint8_t t27 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l12)) != 0);
    if (t27) {
        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l12));
        gm_l6 = t28;
    } else {
        void * t29 = gm_l0;
        void * t30 = GM_LD(void *, ((uint8_t *)t29));
        gm_tl874t2atnlh3 t31 = gm_l4;
        void * t32 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t30, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t32;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t33;
        gm_f_list_ir0h3tc_2((void *)&t33, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t33;
    }
    {
        void * t34 = gm_l0;
        void * t35 = gm_l1;
        void * t36 = (void *)((uint8_t *)&F.l7);
        void * t37 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t34, t35, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t37;
    }
    {
        void * t38 = gm_l0;
        void * t39 = GM_LD(void *, ((uint8_t *)t38));
        uint8_t t40 = gm_f_soa_generic_kvk21mq(t39, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t40) {
            void * t41 = gm_l5;
            gm_t88rcucg1b7uk t42 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t43 = gm_l8;
            void * t44 = gm_l6;
            gm_t5fru0lp11n7t t45;
            GM_ST(void *, ((uint8_t *)&t45 + 0), t43);
            GM_ST(void *, ((uint8_t *)&t45 + 8), t44);
            gm_tesaltf0mhcki t46;
            GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)6ULL));
            gm_l9 = t45;
            void * t47 = (void *)((uint8_t *)&gm_l9);
            uint64_t t48 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t49;
            GM_ST(void *, (uint8_t *)&t49, (void *)(((uint8_t *)t47 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(t48));
            gm_b16_8 t50 = gm_f_soa_args_mnec87i((void *)NULL, cx, NULL, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tandvbt63uk7n t51;
            GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
            GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t51 + 0), t46);
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 8), t50);
            gm_tl874t2atnlh3 t52 = gm_l4;
            gm_tmun1frmr8p8u t53;
            memset(&t53, 0, sizeof t53);
            GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)57ULL));
            GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t53 + 8), t51);
            void * t54 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t42, &t53, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t54;
        } else {
            void * t55 = gm_l0;
            void * t56 = GM_LD(void *, ((uint8_t *)t55));
            void * t57 = gm_l8;
            void * t58 = gm_l6;
            gm_tl874t2atnlh3 t59 = gm_l4;
            void * t60 = gm_f_soa_free_columns_n1tvn1j((void *)NULL, cx, NULL, t56, t57, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t58, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t60;
        }
    }
    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    void * t62 = gm_l10;
    gm_tl874t2atnlh3 t63 = gm_l4;
    void * t64 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t61, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t64;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_soa_gather_7oos4rn(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_gather_7oos4rn F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_tjpqvfd72o62u gm_l2; /* info */
    void * gm_l3; /* i */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_t5fru0lp11n7t gm_l5; /* <temporary array> */
    GM_STACK_CHECK(&F, 365u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        uint8_t t4 = gm_f_soa_generic_kvk21mq(t3, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t4) {
            gm_t88rcucg1b7uk t5 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
            void * t6 = gm_l1;
            void * t7 = gm_l3;
            gm_t5fru0lp11n7t t8;
            GM_ST(void *, ((uint8_t *)&t8 + 0), t6);
            GM_ST(void *, ((uint8_t *)&t8 + 8), t7);
            gm_tesaltf0mhcki t9;
            GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
            gm_l5 = t8;
            void * t10 = (void *)((uint8_t *)&gm_l5);
            uint64_t t11 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t12;
            GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t10 + (uintptr_t)((uint64_t)0ULL) * 8)));
            GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
            gm_b16_8 t13 = gm_f_soa_args_mnec87i((void *)NULL, cx, NULL, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tandvbt63uk7n t14;
            GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
            GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t14 + 0), t9);
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 8), t13);
            gm_tl874t2atnlh3 t15 = gm_l4;
            gm_tmun1frmr8p8u t16;
            memset(&t16, 0, sizeof t16);
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)57ULL));
            GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t16 + 8), t14);
            void * t17 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t5, &t16, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t17;
            goto gm_fret;
        }
    }
    {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        void * t20 = gm_l1;
        void * t21 = gm_l3;
        gm_tl874t2atnlh3 t22 = gm_l4;
        void * t23 = gm_f_soa_gather_of_4timqsa((void *)NULL, cx, NULL, t19, t20, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t23;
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
inline __attribute__((aligned(4))) void * gm_f_soa_index_value_rabl6gs(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_soa_index_value_rabl6gs F;
    void * gm_l0; /* cx */
    void * gm_l1; /* index_ast */
    void * gm_l2; /* tys */
    void * gm_l3; /* i */
    GM_STACK_CHECK(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tabb710d9mq2e gm_l4;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_l2 = t6;
    void * t7 = gm_l0;
    void * t8 = gm_l1;
    gm_tkn42u7na3t81 t9;
    memset(&t9, 0, sizeof t9);
    void * t10 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t7, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t10;
    {
        {
            void * t11 = gm_l0;
            void * t12 = (void *)(((uint8_t *)t11) + 96);
            void * t13 = gm_l2;
            void * t14 = gm_l3;
            gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
            gm_t9qkh0rsooc8d t16;
            GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
            uint8_t t17 = gm_f_require_unsigned_0fhlknt((void *)NULL, cx, NULL, t12, t13, t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t18 = (uint8_t)!t17;
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = gm_l2;
            void * t20 = gm_l3;
            gm_t88rcucg1b7uk t21 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t20));
            uint8_t t22 = gm_f_is_error_8k27gd1(t19, GM_CONV(gm_csguankko4lmhd, t21));
            uint8_t t23 = (uint8_t)!t22;
            if (!t23) {
                goto gm_lb2;
            }
            void * t24 = gm_l0;
            void * t25 = gm_l3;
            gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
            void * t27 = gm_l0;
            void * t28 = gm_l0;
            void * t29 = (void *)(((uint8_t *)t28) + 96);
            void * t30 = gm_l0;
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            void * t32 = gm_l3;
            gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t32));
            gm_t88rcucg1b7uk t34 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t29, t31, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t35 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t27, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t36;
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t35);
            gm_f_format_amt7kei((void *)&gm_l4, (void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
            if (!t37) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l4) + 8, gm_srcb4m5qm2daehm, 96, 26);
            gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_b0_1 t40 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t24, t26, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t41 = gm_l3;
    F.ret = t41;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_soa_len_m9p2hp1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_soa_len_m9p2hp1 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_tjpqvfd72o62u gm_l2; /* info */
    gm_tl874t2atnlh3 gm_l3; /* span */
    gm_tn3r4rvlh0rsv gm_l4; /* <temporary array> */
    GM_STACK_CHECK(&F, 352u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    uint8_t gm_l5;
    {
        {
            {
                {
                    uint8_t t7 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
                    if (t7) {
                        goto gm_lb4;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 77, 8);
            }
gm_lb3:;
            uint8_t t8 = gm_l5;
            if (!t8) {
                goto gm_lb2;
            }
            {
                void * t9 = gm_l0;
                void * t10 = GM_LD(void *, ((uint8_t *)t9));
                uint8_t t11 = gm_f_soa_generic_kvk21mq(t10, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
                if (!t11) {
                    goto gm_lb2;
                }
            }
            {
                void * t12 = gm_l0;
                void * t13 = GM_LD(void *, ((uint8_t *)t12));
                void * t14 = (void *)(((uint8_t *)t13) + 8);
                gm_t88rcucg1b7uk t15 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t16 = gm_l1;
                gm_tn3r4rvlh0rsv t17;
                GM_ST(void *, ((uint8_t *)&t17 + 0), t16);
                gm_tesaltf0mhcki t18;
                GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)2ULL));
                gm_l4 = t17;
                void * t19 = (void *)((uint8_t *)&gm_l4);
                uint64_t t20 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t21;
                GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t19 + (uintptr_t)((uint64_t)0ULL) * 8)));
                GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
                gm_b16_8 t22 = gm_f_soa_args_mnec87i((void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tandvbt63uk7n t23;
                GM_ST(uint32_t, (uint8_t *)&t23 + 4, 0);
                GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t23 + 0), t18);
                GM_ST(gm_b16_8, ((uint8_t *)&t23 + 8), t22);
                gm_tl874t2atnlh3 t24 = gm_l3;
                gm_tmun1frmr8p8u t25;
                memset(&t25, 0, sizeof t25);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)57ULL));
                GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t25 + 8), t23);
                void * t26 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t15, &t25, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t26;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    void * t29 = gm_l1;
    gm_tl874t2atnlh3 t30 = gm_l3;
    void * t31 = gm_f_soa_len_of_4l5vk85((void *)NULL, cx, NULL, t28, t29, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_soa_make_5imjrl1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_make_5imjrl1 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tjpqvfd72o62u gm_l2; /* info */
    gm_b16_8 gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* n */
    void * gm_l7; /* site */
    void * gm_l9; /* m */
    gm_t88rcucg1b7uk gm_l10; /* err */
    uint32_t gm_l11; /* f */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t5fru0lp11n7t gm_l13; /* <temporary array> */
    GM_STACK_CHECK(&F, 1195u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l14;
    gm_tabb710d9mq2e gm_l15;
    void * gm_l16;
    gm_t9805qtonbsag gm_l17;
    gm_t53at80pfdus3 gm_l18;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_l5 = t11;
    {
        {
            uint8_t t12 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
            if (t12) {
                goto gm_lb2;
            }
            gm_l14 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l14 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 383, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l14;
    if (t13) {
        void * t14 = gm_l0;
        gm_tl874t2atnlh3 t15 = gm_l4;
        void * t16 = gm_l0;
        gm_t88rcucg1b7uk t17 = gm_l1;
        gm_b16_8 t18 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t18);
        gm_f_format_4hl9u7b((void *)&gm_l15, (void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (!t20) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 8, gm_srcb4m5qm2daehm, 384, 24);
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
        gm_b0_1 t23 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t14, t15, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, ((uint8_t *)t24));
        gm_tl874t2atnlh3 t26 = gm_l4;
        void * t27 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t27;
        goto gm_fret;
    }
    void * t28 = gm_l0;
    gm_b16_8 t29 = gm_l3;
    gm_b16_8 t30;
    GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sgb0oed9c3voo));
    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(4));
    gm_tl874t2atnlh3 t31 = gm_l4;
    uint8_t t32 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t28, t29, ((uint64_t)1ULL), t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t33 = (uint8_t)!t32;
    if (t33) {
        void * t34 = gm_l0;
        void * t35 = GM_LD(void *, ((uint8_t *)t34));
        gm_tl874t2atnlh3 t36 = gm_l4;
        void * t37 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t35, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t37;
        goto gm_fret;
    }
    void * t38 = gm_l0;
    gm_b16_8 t39 = gm_l3;
    void * t40 = gm_l5;
    gm_t88rcucg1b7uk t41 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t42 = gm_l4;
    void * t43 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t38, t39, ((uint64_t)0ULL), t41, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t43;
    void * t44 = gm_l0;
    gm_b16_8 t45;
    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_suh0878eve8t9));
    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(9));
    gm_tl874t2atnlh3 t46 = gm_l4;
    void * t47 = gm_f_soa_core_use_n5drmrl((void *)NULL, cx, NULL, t44, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t47;
    uint8_t t48 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l16)) != 0);
    if (t48) {
        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l16));
        gm_l7 = t49;
    } else {
        void * t50 = gm_l0;
        void * t51 = GM_LD(void *, ((uint8_t *)t50));
        gm_tl874t2atnlh3 t52 = gm_l4;
        void * t53 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t53;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t54;
        gm_f_list_ir0h3tc_2((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t54;
    }
    void * t55 = gm_l0;
    void * t56 = gm_l6;
    void * t57 = (void *)((uint8_t *)&F.l8);
    void * t58 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t55, t56, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t58;
    void * t59 = gm_l6;
    gm_l9 = t59;
    {
        void * t60 = gm_l0;
        void * t61 = GM_LD(void *, ((uint8_t *)t60));
        uint8_t t62 = gm_f_soa_generic_kvk21mq(t61, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t62) {
            void * t63 = gm_l5;
            gm_t88rcucg1b7uk t64 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t64;
            {
                {
                    void * t65 = gm_l0;
                    gm_b16_8 t66;
                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_ss496b65r9omj));
                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(5));
                    gm_b16_8 t67;
                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_suh0878eve8t9));
                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(9));
                    gm_t9805qtonbsag t68 = gm_f_core_fn_uts2vhe((void *)NULL, cx, NULL, t65, t66, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t68;
                    uint8_t t69 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
                    if (!t69) {
                        goto gm_lb5;
                    }
                    uint32_t t70 = GM_LD(uint32_t, ((uint8_t *)&gm_l17));
                    gm_l11 = t70;
                    {
                        {
                            void * t71 = gm_l5;
                            void * t72 = gm_l0;
                            void * t73 = GM_LD(void *, ((uint8_t *)t72));
                            void * t74 = GM_LD(void *, (((uint8_t *)t73) + 344));
                            uint64_t t75 = GM_LD(uint64_t, ((((uint8_t *)t73) + 344) + 8));
                            uint32_t t76 = gm_l11;
                            uint64_t t77 = (uint64_t)t76;
                            if ((uintptr_t)t77 >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)t77, t75, gm_srcb4m5qm2daehm, 396, 42);
                            gm_t88rcucg1b7uk t78 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t74) + (uintptr_t)t77 * 136) + 56));
                            gm_f_kind_jcnt4hm((void *)&gm_l18, t71, GM_CONV(gm_csguankko4lmhd, t78));
                            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)14ULL));
                            if (!t80) {
                                goto gm_lb7;
                            }
                            gm_t88rcucg1b7uk t81 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l18) + 8));
                            gm_l12 = t81;
                            gm_t88rcucg1b7uk t82 = gm_l12;
                            gm_l10 = t82;
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    goto gm_lb4;
                }
gm_lb5:;
            }
gm_lb4:;
            {
                void * t83 = gm_l5;
                gm_t88rcucg1b7uk t84 = gm_l10;
                gm_t88rcucg1b7uk t85 = gm_l1;
                gm_t88rcucg1b7uk t86 = gm_f_result_o9ras10((void *)NULL, cx, NULL, t83, t84, t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t87 = gm_l6;
                void * t88 = gm_l7;
                gm_t5fru0lp11n7t t89;
                GM_ST(void *, ((uint8_t *)&t89 + 0), t87);
                GM_ST(void *, ((uint8_t *)&t89 + 8), t88);
                gm_tesaltf0mhcki t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)5ULL));
                gm_l13 = t89;
                void * t91 = (void *)((uint8_t *)&gm_l13);
                uint64_t t92 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t93;
                GM_ST(void *, (uint8_t *)&t93, (void *)(((uint8_t *)t91 + (uintptr_t)((uint64_t)0ULL) * 8)));
                GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(t92));
                gm_b16_8 t94 = gm_f_soa_args_mnec87i((void *)NULL, cx, NULL, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tandvbt63uk7n t95;
                GM_ST(uint32_t, (uint8_t *)&t95 + 4, 0);
                GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t95 + 0), t90);
                GM_ST(gm_b16_8, ((uint8_t *)&t95 + 8), t94);
                gm_tl874t2atnlh3 t96 = gm_l4;
                gm_tmun1frmr8p8u t97;
                memset(&t97, 0, sizeof t97);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)57ULL));
                GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t97 + 8), t95);
                void * t98 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t86, &t97, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t98;
            }
        } else {
            void * t99 = gm_l0;
            void * t100 = GM_LD(void *, ((uint8_t *)t99));
            void * t101 = gm_l0;
            void * t102 = (void *)(((uint8_t *)t101) + 16);
            gm_t88rcucg1b7uk t103 = gm_l1;
            void * t104 = gm_l6;
            void * t105 = gm_l7;
            gm_tl874t2atnlh3 t106 = gm_l4;
            void * t107 = gm_f_soa_make_columns_ardr0ua((void *)NULL, cx, NULL, t100, t102, t103, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t104, t105, t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t107;
        }
    }
    gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
    void * t109 = gm_l9;
    gm_tl874t2atnlh3 t110 = gm_l4;
    void * t111 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t108, t109, t110);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t111;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_soa_member_vkrr5kf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_soa_member_vkrr5kf F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_tjpqvfd72o62u gm_l2; /* info */
    gm_t08olq97rscn3 gm_l3; /* name */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l6; /* v */
    void * gm_l7; /* len */
    gm_b16_8 gm_l8; /* fields */
    gm_t88rcucg1b7uk gm_l9; /* t */
    uint64_t gm_l10; /* k */
    GM_STACK_CHECK(&F, 1036u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l4 = a4;
    uint8_t gm_l11;
    gm_tabb710d9mq2e gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    gm_tabb710d9mq2e gm_l14;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a3));
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_sm2k5tp7dtg07));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(3));
    uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
    if (t7) {
        {
            gm_trqfvmjtt4sij t8;
            gm_f_list_ir0h3tc_2((void *)&t8, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l5 = t8;
        }
        {
            {
                uint8_t t9 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
                if (t9) {
                    goto gm_lb2;
                }
                gm_l11 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l11 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 136, 17);
        }
gm_lb1:;
        uint8_t t10 = gm_l11;
        if (t10) {
            void * t11 = gm_l1;
            gm_l6 = t11;
        } else {
            void * t12 = gm_l0;
            void * t13 = gm_l1;
            void * t14 = (void *)((uint8_t *)&F.l5);
            void * t15 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t12, t13, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t15;
        }
        {
            void * t16 = gm_l0;
            void * t17 = gm_l6;
            gm_tl874t2atnlh3 t18 = gm_l4;
            void * t19 = gm_f_soa_len_m9p2hp1((void *)NULL, cx, NULL, t16, t17, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t19;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        void * t21 = gm_l7;
        gm_tl874t2atnlh3 t22 = gm_l4;
        void * t23 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t20, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t23;
        goto gm_fret;
    }
    {
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, ((uint8_t *)t24));
        uint8_t t26 = gm_f_soa_generic_kvk21mq(t25, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t26) {
            void * t27 = gm_l0;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_tjpqvfd72o62u t30 = GM_LD(gm_tjpqvfd72o62u, ((uint8_t *)a2));
            gm_f_format_8g701o0((void *)&gm_l12, (void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
            if (!t31) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 8, gm_srcb4m5qm2daehm, 141, 42);
            gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
            gm_tl874t2atnlh3 t34 = gm_l4;
            void * t35 = gm_f_soa_needs_fields_vtvc2fa((void *)NULL, cx, NULL, t27, &t30, t33, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t35;
            goto gm_fret;
        }
    }
    {
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, ((uint8_t *)t36));
        gm_b16_8 t38 = gm_f_soa_fields_dg06fgc(t37, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        gm_l8 = t38;
    }
    gm_b16_8 t39 = gm_l8;
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)a3));
    gm_tf5srh4mp4b3i t41 = gm_f_soa_field_index_tas8jh7(t39, t40);
    gm_l13 = t41;
    uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l13))[8] != 0);
    if (t42) {
        uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
        gm_l10 = t43;
    } else {
        void * t44 = gm_l0;
        void * t45 = (void *)(((uint8_t *)t44) + 96);
        void * t46 = gm_l0;
        void * t47 = GM_LD(void *, ((uint8_t *)t46));
        void * t48 = gm_l1;
        gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t48));
        gm_t88rcucg1b7uk t50 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t45, t47, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t50;
        {
            void * t51 = gm_l0;
            gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a3) + 16));
            void * t53 = gm_l0;
            gm_t88rcucg1b7uk t54 = gm_l9;
            gm_b16_8 t55 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_t6j6smj7qoctu t57;
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t55);
            GM_ST(gm_b16_8, ((uint8_t *)&t57 + 16), t56);
            gm_f_format_rh16oh6((void *)&gm_l14, (void *)NULL, cx, NULL, &t57);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t58 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (!t58) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l14) + 8, gm_srcb4m5qm2daehm, 146, 29);
            gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
            gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
            gm_b0_1 t61 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t51, t52, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t62 = gm_l0;
        void * t63 = GM_LD(void *, ((uint8_t *)t62));
        gm_tl874t2atnlh3 t64 = gm_l4;
        void * t65 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t63, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t65;
        goto gm_fret;
    }
    uint64_t t66 = gm_l10;
    gm_l10 = t66;
    void * t67 = gm_l0;
    void * t68 = GM_LD(void *, ((uint8_t *)&gm_l8));
    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    uint64_t t70 = gm_l10;
    if ((uintptr_t)t70 >= (uintptr_t)(t69)) gm_trap_index((uintptr_t)t70, t69, gm_srcb4m5qm2daehm, 149, 34);
    gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t68) + (uintptr_t)t70 * 40) + 20));
    gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
    uint8_t t73 = gm_f_field_visible_here_20vnoda(t67, t71, GM_CONV(gm_csguankko4lmhd, t72));
    uint8_t t74 = (uint8_t)!t73;
    if (t74) {
        void * t75 = gm_l0;
        gm_tl874t2atnlh3 t76 = gm_l4;
        void * t77 = gm_l0;
        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
        void * t80 = GM_LD(void *, ((uint8_t *)&gm_l8));
        uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t t82 = gm_l10;
        if ((uintptr_t)t82 >= (uintptr_t)(t81)) gm_trap_index((uintptr_t)t82, t81, gm_srcb4m5qm2daehm, 150, 71);
        gm_t9qkh0rsooc8d t83 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t80) + (uintptr_t)t82 * 40) + 20));
        gm_b16_8 t84 = gm_f_hidden_field_message_b0pdek7((void *)NULL, cx, NULL, t77, t78, t79, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t85 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t75, t76, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t86 = gm_l0;
        void * t87 = gm_l1;
        uint64_t t88 = gm_l10;
        gm_tl874t2atnlh3 t89 = gm_l4;
        void * t90 = gm_f_soa_column_once_ads8l3i((void *)NULL, cx, NULL, t86, t87, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t88, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t90;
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
inline __attribute__((aligned(4))) void * gm_f_soa_needs_fields_vtvc2fa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_soa_needs_fields_vtvc2fa F;
    void * gm_l0; /* cx */
    gm_tjpqvfd72o62u gm_l1; /* info */
    gm_b16_8 gm_l2; /* what */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tabb710d9mq2e gm_l4;
    {
        void * t2 = gm_l0;
        gm_tl874t2atnlh3 t3 = gm_l3;
        gm_b16_8 t4 = gm_l2;
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a1));
        gm_b16_8 t7 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t4);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t7);
        gm_f_format_jp1a7ai((void *)&gm_l4, (void *)NULL, cx, NULL, &t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (!t9) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l4) + 8, gm_srcb4m5qm2daehm, 54, 20);
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t2, t3, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    gm_tl874t2atnlh3 t15 = gm_l3;
    void * t16 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_soa_of_jufdcj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_soa_of_jufdcj2 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tjpqvfd72o62u gm_l3; /* info */
    GM_STACK_CHECK(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t8cc1mtbrhlpt gm_l4;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 96);
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t6));
    gm_t88rcucg1b7uk t8 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t3, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t8;
    {
        void * t9 = gm_l0;
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        gm_t88rcucg1b7uk t11 = gm_l2;
        gm_f_soa_info_pq4q43l((void *)&gm_l4, t10, GM_CONV(gm_csguankko4lmhd, t11));
    }
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l4))[32] != 0);
    if (t12) {
        memmove(((uint8_t *)&gm_l3), ((uint8_t *)&gm_l4), 32);
    } else {
        memset(&(*(gm_t8cc1mtbrhlpt *)gm_out), 0, sizeof (*(gm_t8cc1mtbrhlpt *)gm_out));
        goto gm_fdone;
    }
    void * t13 = gm_l1;
    gm_t88rcucg1b7uk t14 = gm_l2;
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)t13), t14);
    {
        gm_tjpqvfd72o62u t15 = GM_LD(gm_tjpqvfd72o62u, ((uint8_t *)&gm_l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8cc1mtbrhlpt *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8cc1mtbrhlpt *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8cc1mtbrhlpt *)gm_out) + 36, 0);
        GM_ST(gm_tjpqvfd72o62u, ((uint8_t *)&(*(gm_t8cc1mtbrhlpt *)gm_out)), t15);
        ((uint8_t *)&(*(gm_t8cc1mtbrhlpt *)gm_out))[32] = 1;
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
inline __attribute__((aligned(4))) void * gm_f_soa_operand_eohpslm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3) {
    struct gm_fr_soa_operand_eohpslm F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_tjpqvfd72o62u gm_l2; /* info */
    void * gm_l3; /* stmts */
    uint8_t gm_l4; /* m */
    gm_t88rcucg1b7uk gm_l5; /* t */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_t88rcucg1b7uk gm_l7; /* pty */
    uint32_t gm_l8; /* p */
    GM_STACK_CHECK(&F, 606u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    uint8_t gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tftb1odc739t5 gm_l11;
    void * t7 = gm_l1;
    uint8_t t8 = gm_f_soa_repeatable_rqn3pcn(t7);
    if (t8) {
        void * t9 = gm_l1;
        F.ret = t9;
        goto gm_fret;
    }
    {
        {
            uint8_t t10 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
            if (t10) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 39, 8);
    }
gm_lb1:;
    uint8_t t11 = gm_l9;
    if (t11) {
        {
            {
                void * t12 = gm_l0;
                void * t13 = gm_l1;
                gm_tqs5p4n2tq19v t14 = gm_f_place_mutability_0tlm4g8(t12, t13);
                gm_l10 = t14;
                uint8_t t15 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
                if (!t15) {
                    goto gm_lb5;
                }
                uint8_t t16 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                gm_l4 = t16;
                void * t17 = gm_l1;
                gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
                gm_l5 = t18;
                void * t19 = gm_l1;
                gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 72));
                gm_l6 = t20;
                void * t21 = gm_l0;
                void * t22 = GM_LD(void *, ((uint8_t *)t21));
                void * t23 = (void *)(((uint8_t *)t22) + 8);
                uint8_t t24 = gm_l4;
                uint8_t t25 = (uint8_t)!t24;
                gm_t88rcucg1b7uk t26 = gm_l5;
                gm_t88rcucg1b7uk t27 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t23, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t27;
                void * t28 = gm_l0;
                gm_t88rcucg1b7uk t29 = gm_l7;
                gm_tl874t2atnlh3 t30 = gm_l6;
                uint32_t t31 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t28, t29, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t31;
                {
                    void * t32 = gm_l3;
                    uint32_t t33 = gm_l8;
                    gm_t88rcucg1b7uk t34 = gm_l7;
                    void * t35 = gm_l1;
                    gm_tl874t2atnlh3 t36 = gm_l6;
                    gm_tmun1frmr8p8u t37;
                    memset(&t37, 0, sizeof t37);
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)23ULL));
                    GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
                    void * t38 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t34, &t37, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_ttggq7ng4kp3p t39;
                    GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t33);
                    GM_ST(void *, ((uint8_t *)&t39 + 8), t38);
                    gm_trcmmd12cefb1 t40;
                    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t40 + 8), t39);
                    gm_tftb1odc739t5 t41 = gm_f_push_d6c76ud_2(t32, &t40);
                    gm_l11 = t41;
                }
                uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
                if (!t42) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l11) + 1, gm_srcb4m5qm2daehm, 45, 13);
                {
                    gm_t88rcucg1b7uk t43 = gm_l5;
                    gm_t88rcucg1b7uk t44 = gm_l7;
                    uint32_t t45 = gm_l8;
                    gm_tl874t2atnlh3 t46 = gm_l6;
                    gm_tmun1frmr8p8u t47;
                    memset(&t47, 0, sizeof t47);
                    GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)14ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t47 + 8), t45);
                    void * t48 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t44, &t47, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t49 = gm_l6;
                    gm_tmun1frmr8p8u t50;
                    memset(&t50, 0, sizeof t50);
                    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)17ULL));
                    GM_ST(void *, ((uint8_t *)&t50 + 8), t48);
                    void * t51 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t43, &t50, t49);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t51;
                    goto gm_fret;
                }
            }
gm_lb5:;
        }
gm_lb4:;
    }
    void * t52 = gm_l0;
    void * t53 = gm_l1;
    void * t54 = gm_l3;
    void * t55 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t52, t53, t54);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_soa_slice_4dujfr9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, void * a4, uint8_t a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_soa_slice_4dujfr9 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_tjpqvfd72o62u gm_l2; /* info */
    void * gm_l3; /* lo */
    void * gm_l4; /* hi */
    uint8_t gm_l5; /* inclusive */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_tl874t2atnlh3 gm_l7; /* base_span */
    uint8_t gm_l8; /* is_const */
    uint8_t gm_l9; /* m */
    void * gm_l11; /* v */
    void * gm_l12; /* lo2 */
    void * gm_l13; /* hi2 */
    gm_t88rcucg1b7uk gm_l14; /* t */
    void * gm_l16; /* x */
    void * gm_l17; /* x */
    gm_tesaltf0mhcki gm_l18; /* op */
    void * gm_l19; /* s */
    GM_STACK_CHECK(&F, 898u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    uint8_t gm_l20;
    gm_tqs5p4n2tq19v gm_l21;
    gm_tftb1odc739t5 gm_l22;
    gm_tftb1odc739t5 gm_l23;
    gm_tftb1odc739t5 gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    void * t15 = gm_l1;
    gm_tl874t2atnlh3 t16 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t15) + 72));
    gm_l7 = t16;
    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)a2) + 24));
    gm_l8 = t17;
    {
        {
            uint8_t t18 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
            if (t18) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 196, 8);
    }
gm_lb1:;
    uint8_t t19 = gm_l20;
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l1;
        gm_tqs5p4n2tq19v t22 = gm_f_place_mutability_0tlm4g8(t20, t21);
        gm_l21 = t22;
        uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l21))[1] != 0);
        if (t23) {
            uint8_t t24 = GM_LD(uint8_t, ((uint8_t *)&gm_l21));
            gm_l9 = t24;
        } else {
            void * t25 = gm_l0;
            gm_tl874t2atnlh3 t26 = gm_l7;
            gm_b16_8 t27;
            GM_ST(void *, (uint8_t *)&t27, (void *)(gm_ssvnvjq0tn1qr));
            GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(69));
            gm_b0_1 t28 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t25, t26, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            gm_tl874t2atnlh3 t31 = gm_l6;
            void * t32 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t30, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t32;
            goto gm_fret;
        }
        uint8_t t33 = gm_l9;
        uint8_t t34 = (uint8_t)!t33;
        gm_l8 = t34;
    }
    {
        gm_trqfvmjtt4sij t35;
        gm_f_list_ir0h3tc_2((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t35;
    }
    {
        void * t36 = gm_l0;
        void * t37 = gm_l1;
        void * t38 = (void *)((uint8_t *)&F.l10);
        void * t39 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t36, t37, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t39;
    }
    void * t40 = gm_l0;
    void * t41 = gm_l3;
    void * t42 = (void *)((uint8_t *)&F.l10);
    void * t43 = gm_f_soa_bound_61nh2oj((void *)NULL, cx, NULL, t40, t41, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t43;
    void * t44 = gm_l0;
    void * t45 = gm_l4;
    void * t46 = (void *)((uint8_t *)&F.l10);
    void * t47 = gm_f_soa_bound_61nh2oj((void *)NULL, cx, NULL, t44, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t47;
    {
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, ((uint8_t *)t48));
        uint8_t t50 = gm_f_soa_generic_kvk21mq(t49, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t50) {
            void * t51 = gm_l0;
            void * t52 = GM_LD(void *, ((uint8_t *)t51));
            gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
            gm_tf5srh4mp4b3i t54;
            memset(&t54, 0, sizeof t54);
            uint8_t t55 = gm_l8;
            gm_tl874t2atnlh3 t56 = gm_l6;
            gm_t88rcucg1b7uk t57 = gm_f_soa_type_42lvsj0((void *)NULL, cx, NULL, t52, t53, t54, t55, t56);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t57;
            {
                gm_trqfvmjtt4sij t58;
                gm_f_list_vp1djv1_2((void *)&t58, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l15 = t58;
            }
            {
                void * t59 = (void *)((uint8_t *)&F.l15);
                void * t60 = gm_l11;
                gm_tftb1odc739t5 t61 = gm_f_push_d943vgp_2(t59, &(*(gm_th7vjdre624ls *)((uint8_t *)t60)));
                gm_l22 = t61;
            }
            uint8_t t62 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
            if (!t62) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srcb4m5qm2daehm, 210, 9);
            {
                {
                    uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l12)) != 0);
                    if (!t63) {
                        goto gm_lb5;
                    }
                    void * t64 = GM_LD(void *, ((uint8_t *)&gm_l12));
                    gm_l16 = t64;
                    void * t65 = (void *)((uint8_t *)&F.l15);
                    void * t66 = gm_l16;
                    gm_tftb1odc739t5 t67 = gm_f_push_d943vgp_2(t65, &(*(gm_th7vjdre624ls *)((uint8_t *)t66)));
                    gm_l23 = t67;
                    uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                    if (!t68) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 1, gm_srcb4m5qm2daehm, 211, 23);
                    goto gm_lb4;
                }
gm_lb5:;
            }
gm_lb4:;
            {
                {
                    uint8_t t69 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
                    if (!t69) {
                        goto gm_lb7;
                    }
                    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l13));
                    gm_l17 = t70;
                    void * t71 = (void *)((uint8_t *)&F.l15);
                    void * t72 = gm_l17;
                    gm_tftb1odc739t5 t73 = gm_f_push_d943vgp_2(t71, &(*(gm_th7vjdre624ls *)((uint8_t *)t72)));
                    gm_l24 = t73;
                    uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                    if (!t74) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l24) + 1, gm_srcb4m5qm2daehm, 212, 23);
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
            {
                {
                    uint8_t t75 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l12)) != 0);
                    if (t75) {
                        goto gm_lb9;
                    }
                    gm_l25 = ((uint8_t)0);
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    gm_l25 = ((uint8_t)1);
                    goto gm_lb8;
                }
gm_lb10:;
                gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 213, 35);
            }
gm_lb8:;
            uint8_t t76 = gm_l25;
            {
                {
                    uint8_t t77 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
                    if (t77) {
                        goto gm_lb12;
                    }
                    gm_l26 = ((uint8_t)0);
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    gm_l26 = ((uint8_t)1);
                    goto gm_lb11;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 213, 56);
            }
gm_lb11:;
            uint8_t t78 = gm_l26;
            uint8_t t79 = gm_l5;
            gm_toh0ootodhjue t80;
            GM_ST(uint8_t, ((uint8_t *)&t80 + 0), t76);
            GM_ST(uint8_t, ((uint8_t *)&t80 + 1), t78);
            GM_ST(uint8_t, ((uint8_t *)&t80 + 2), t79);
            gm_tesaltf0mhcki t81;
            GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)3ULL));
            GM_ST(gm_toh0ootodhjue, ((uint8_t *)&t81 + 1), t80);
            gm_l18 = t81;
            {
                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                gm_t88rcucg1b7uk t83 = gm_l14;
                gm_tesaltf0mhcki t84 = gm_l18;
                gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                gm_tandvbt63uk7n t86;
                GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t86 + 0), t84);
                GM_ST(gm_b16_8, ((uint8_t *)&t86 + 8), t85);
                gm_tl874t2atnlh3 t87 = gm_l6;
                gm_tmun1frmr8p8u t88;
                memset(&t88, 0, sizeof t88);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)57ULL));
                GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t88 + 8), t86);
                void * t89 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t83, &t88, t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tl874t2atnlh3 t90 = gm_l6;
                void * t91 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t82, t89, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t91;
                goto gm_fret;
            }
        }
    }
    {
        void * t92 = gm_l0;
        void * t93 = GM_LD(void *, ((uint8_t *)t92));
        void * t94 = gm_l11;
        uint8_t t95 = gm_l8;
        void * t96 = gm_l12;
        void * t97 = gm_l13;
        uint8_t t98 = gm_l5;
        gm_tl874t2atnlh3 t99 = gm_l6;
        void * t100 = gm_f_soa_slice_columns_kqq8dfr((void *)NULL, cx, NULL, t93, t94, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t95, t96, t97, t98, t99);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t100;
    }
    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    void * t102 = gm_l19;
    gm_tl874t2atnlh3 t103 = gm_l6;
    void * t104 = gm_f_soa_block_ir2b1jv((void *)NULL, cx, NULL, t101, t102, t103);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t104;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_soa_store_d7ivlu4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, void * a3, void * a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_soa_store_d7ivlu4 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    gm_tjpqvfd72o62u gm_l2; /* info */
    void * gm_l3; /* index_ast */
    void * gm_l4; /* value */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    uint8_t gm_l7; /* writable */
    uint8_t gm_l8; /* m */
    gm_b16_8 gm_l9; /* what */
    void * gm_l11; /* v */
    void * gm_l12; /* i */
    void * gm_l13; /* x */
    gm_thmgeksj5pdth gm_l14; /* <temporary array> */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_trcmmd12cefb1 gm_l17; /* st */
    GM_STACK_CHECK(&F, 1100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l18;
    gm_tqs5p4n2tq19v gm_l19;
    uint8_t gm_l20;
    gm_tabb710d9mq2e gm_l21;
    gm_tftb1odc739t5 gm_l22;
    gm_tftb1odc739t5 gm_l23;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    void * t17 = (void *)(((uint8_t *)t16) + 8);
    gm_l6 = t17;
    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a2) + 24));
    uint8_t t19 = (uint8_t)!t18;
    gm_l7 = t19;
    {
        {
            uint8_t t20 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
            if (t20) {
                goto gm_lb2;
            }
            gm_l18 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l18 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 159, 8);
    }
gm_lb1:;
    uint8_t t21 = gm_l18;
    if (t21) {
        gm_l7 = ((uint8_t)0);
        {
            {
                void * t22 = gm_l0;
                void * t23 = gm_l1;
                gm_tqs5p4n2tq19v t24 = gm_f_place_mutability_0tlm4g8(t22, t23);
                gm_l19 = t24;
                uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l19))[1] != 0);
                if (!t25) {
                    goto gm_lb5;
                }
                uint8_t t26 = GM_LD(uint8_t, ((uint8_t *)&gm_l19));
                gm_l8 = t26;
                uint8_t t27 = gm_l8;
                gm_l7 = t27;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
    }
    uint8_t t28 = gm_l7;
    uint8_t t29 = (uint8_t)!t28;
    if (t29) {
        {
            {
                uint8_t t30 = (uint8_t)(((((uint8_t *)a2) + 8))[8] != 0);
                if (t30) {
                    goto gm_lb7;
                }
                gm_l20 = ((uint8_t)0);
                goto gm_lb6;
            }
gm_lb7:;
            {
                gm_l20 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 164, 20);
        }
gm_lb6:;
        uint8_t t31 = gm_l20;
        if (t31) {
            gm_b16_8 t32;
            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_sr5or4g6pm2gc));
            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(25));
            gm_l9 = t32;
        } else {
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sf24jo61ba8vn));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(22));
            gm_l9 = t33;
        }
        void * t34 = gm_l0;
        gm_tl874t2atnlh3 t35 = gm_l5;
        gm_b16_8 t36 = gm_l9;
        gm_tnpifv20irnph t37;
        GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
        gm_f_format_qvsrn69((void *)&gm_l21, (void *)NULL, cx, NULL, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
        if (!t38) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 8, gm_srcb4m5qm2daehm, 165, 24);
        gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
        gm_b0_1 t41 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t34, t35, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_trqfvmjtt4sij t42;
        gm_f_list_ir0h3tc_2((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t42;
    }
    {
        void * t43 = gm_l0;
        void * t44 = gm_l1;
        void * t45 = (void *)((uint8_t *)&F.l10);
        void * t46 = gm_f_soa_operand_eohpslm((void *)NULL, cx, NULL, t43, t44, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t46;
    }
    void * t47 = gm_l0;
    void * t48 = gm_l3;
    void * t49 = gm_f_soa_index_value_rabl6gs((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t49;
    void * t50 = gm_l0;
    void * t51 = gm_l12;
    void * t52 = (void *)((uint8_t *)&F.l10);
    void * t53 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t50, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t53;
    void * t54 = gm_l0;
    void * t55 = gm_l4;
    gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
    gm_tkn42u7na3t81 t57;
    GM_ST(uint8_t, (uint8_t *)&t57 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t57 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t57), t56);
    ((uint8_t *)&t57)[4] = 1;
    void * t58 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t54, t55, t57);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t58;
    void * t59 = gm_l0;
    void * t60 = gm_l13;
    gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)a2));
    void * t62 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t59, t60, t61);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t62;
    void * t63 = gm_l0;
    void * t64 = gm_l13;
    void * t65 = (void *)((uint8_t *)&F.l10);
    void * t66 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t63, t64, t65);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t66;
    {
        void * t67 = gm_l0;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        uint8_t t69 = gm_f_soa_generic_kvk21mq(t68, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)));
        if (t69) {
            {
                void * t70 = (void *)((uint8_t *)&F.l10);
                void * t71 = gm_l6;
                gm_t88rcucg1b7uk t72 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t73 = gm_l11;
                void * t74 = gm_l12;
                void * t75 = gm_l13;
                gm_thmgeksj5pdth t76;
                GM_ST(void *, ((uint8_t *)&t76 + 0), t73);
                GM_ST(void *, ((uint8_t *)&t76 + 8), t74);
                GM_ST(void *, ((uint8_t *)&t76 + 16), t75);
                gm_tesaltf0mhcki t77;
                GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)1ULL));
                gm_l14 = t76;
                void * t78 = (void *)((uint8_t *)&gm_l14);
                uint64_t t79 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t80;
                GM_ST(void *, (uint8_t *)&t80, (void *)(((uint8_t *)t78 + (uintptr_t)((uint64_t)0ULL) * 8)));
                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(t79));
                gm_b16_8 t81 = gm_f_soa_args_mnec87i((void *)NULL, cx, NULL, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tandvbt63uk7n t82;
                GM_ST(uint32_t, (uint8_t *)&t82 + 4, 0);
                GM_ST(gm_tesaltf0mhcki, ((uint8_t *)&t82 + 0), t77);
                GM_ST(gm_b16_8, ((uint8_t *)&t82 + 8), t81);
                gm_tl874t2atnlh3 t83 = gm_l5;
                gm_tmun1frmr8p8u t84;
                memset(&t84, 0, sizeof t84);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)57ULL));
                GM_ST(gm_tandvbt63uk7n, ((uint8_t *)&t84 + 8), t82);
                void * t85 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t72, &t84, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trcmmd12cefb1 t86;
                GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t86 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t86 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t86 + 8), t85);
                gm_tftb1odc739t5 t87 = gm_f_push_d6c76ud_2(t70, &t86);
                gm_l22 = t87;
            }
            uint8_t t88 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
            if (!t88) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srcb4m5qm2daehm, 175, 9);
        } else {
            void * t89 = gm_l0;
            void * t90 = GM_LD(void *, ((uint8_t *)t89));
            void * t91 = gm_l11;
            void * t92 = gm_l12;
            void * t93 = gm_l13;
            gm_tl874t2atnlh3 t94 = gm_l5;
            gm_b16_8 t95 = gm_f_soa_scatter_h5ruqu8((void *)NULL, cx, NULL, t90, t91, &(*(gm_tjpqvfd72o62u *)((uint8_t *)a2)), t92, t93, t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l15 = t95;
            gm_l16 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t96 = gm_l16;
                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint8_t t98 = (t96 < t97);
                    if (!t98) {
                        goto gm_lb9;
                    }
                    {
                        void * t99 = GM_LD(void *, ((uint8_t *)&gm_l15));
                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint64_t t101 = gm_l16;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l17), (((uint8_t *)t99) + (uintptr_t)t101 * 32), 32);
                                }
                                {
                                    void * t102 = (void *)((uint8_t *)&F.l10);
                                    gm_tftb1odc739t5 t103 = gm_f_push_d6c76ud_2(t102, &(*(gm_trcmmd12cefb1 *)((uint8_t *)&gm_l17)));
                                    gm_l23 = t103;
                                }
                                uint8_t t104 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                                if (!t104) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 1, gm_srcb4m5qm2daehm, 177, 59);
                                goto gm_lb12;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcb4m5qm2daehm, 177, 9);
                        }
gm_lb12:;
                    }
gm_lb11:;
                    uint64_t t105 = gm_l16;
                    uint64_t r106; bool o107 = __builtin_add_overflow(t105, ((uint64_t)1ULL), &r106);
                    uint64_t t108 = r106;
                    gm_l16 = t108;
                }
            }
gm_lb9:;
        }
    }
    {
        void * t109 = gm_l0;
        void * t110 = GM_LD(void *, ((uint8_t *)t109));
        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
        gm_tl874t2atnlh3 t112 = gm_l5;
        void * t113 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t110, t111, t112);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t113);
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
