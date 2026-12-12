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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { int16_t f0; uint8_t f1; uint8_t pe[1]; } gm_t407o7g9g56uv;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { int32_t f0; uint8_t f1; uint8_t f2; uint8_t pe[2]; } gm_teamvef8a65le;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; } gm_tglsobi2b8441;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { gm_tglsobi2b8441 f0; uint8_t f1; uint8_t pe[3]; } gm_t1ndeq366i37e;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t407o7g9g56uv) == 4 && _Alignof(gm_t407o7g9g56uv) == 2 && offsetof(gm_t407o7g9g56uv, f0) == 0 && offsetof(gm_t407o7g9g56uv, f1) == 2, "layout of `?i16`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_b16_8 a[3]; } gm_t9bmh80edou9c;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_b16_8 a[4]; } gm_tdmi4fk9nhqa7;
_Static_assert(sizeof(gm_teamvef8a65le) == 8 && _Alignof(gm_teamvef8a65le) == 4 && offsetof(gm_teamvef8a65le, f0) == 0 && offsetof(gm_teamvef8a65le, f1) == 4 && offsetof(gm_teamvef8a65le, f2) == 5, "layout of `Date`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
_Static_assert(sizeof(gm_tglsobi2b8441) == 8 && _Alignof(gm_tglsobi2b8441) == 4 && offsetof(gm_tglsobi2b8441, f0) == 0 && offsetof(gm_tglsobi2b8441, f1) == 1 && offsetof(gm_tglsobi2b8441, f2) == 2 && offsetof(gm_tglsobi2b8441, f3) == 4, "layout of `Time`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { gm_teamvef8a65le f0; uint8_t f1; uint8_t pe[3]; } gm_tmj88sb67iu07;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tu1089hhijadf;
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
_Static_assert(sizeof(gm_t1ndeq366i37e) == 12 && _Alignof(gm_t1ndeq366i37e) == 4 && offsetof(gm_t1ndeq366i37e, f0) == 0 && offsetof(gm_t1ndeq366i37e, f1) == 8, "layout of `?Time`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbccvikg6b96e v0; gm_b16_8 v1; } f1; } gm_t26btp89ipqmq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; } f1; } gm_t6h2b31csotun;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t9bmh80edou9c) == 48 && _Alignof(gm_t9bmh80edou9c) == 8 && offsetof(gm_t9bmh80edou9c, a) == 0, "layout of `[3]string`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_th2lqbo77pvsc v1; } f1; } gm_tccklsmdasd9s;
_Static_assert(sizeof(gm_tdmi4fk9nhqa7) == 64 && _Alignof(gm_tdmi4fk9nhqa7) == 8 && offsetof(gm_tdmi4fk9nhqa7, a) == 0, "layout of `[4]string`");
typedef struct { gm_tmj88sb67iu07 f0; gm_t1ndeq366i37e f1; gm_t407o7g9g56uv f2; } gm_tdt8gkqcl7b0m;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_taari1s0m51a7 f0; gm_tqs5p4n2tq19v f1; uint8_t p2[4]; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_th2lqbo77pvsc f4; gm_th2lqbo77pvsc f5; gm_th2lqbo77pvsc f6; gm_th2lqbo77pvsc f7; } gm_ti0g3bmheuq9o;
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tmj88sb67iu07) == 12 && _Alignof(gm_tmj88sb67iu07) == 4 && offsetof(gm_tmj88sb67iu07, f0) == 0 && offsetof(gm_tmj88sb67iu07, f1) == 8, "layout of `?Date`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint64_t f0; gm_tk9n3vlila9qg f1; } gm_toa5kh9gm9738;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_b16_8 v1; } f1; } gm_tptmds653bni0;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; gm_th2lqbo77pvsc f2; } gm_tt008mgut8glb;
_Static_assert(sizeof(gm_tu1089hhijadf) == 56 && _Alignof(gm_tu1089hhijadf) == 8 && offsetof(gm_tu1089hhijadf, f0) == 0 && offsetof(gm_tu1089hhijadf, f1) == 8 && offsetof(gm_tu1089hhijadf, f2) == 16 && offsetof(gm_tu1089hhijadf, f3) == 24 && offsetof(gm_tu1089hhijadf, f4) == 40, "layout of `Version`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tu1089hhijadf v1; } f1; } gm_tvtl3n8qta358;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_ti0g3bmheuq9o v1; } f1; } gm_t171adjpb0m86;
_Static_assert(sizeof(gm_t26btp89ipqmq) == 40 && _Alignof(gm_t26btp89ipqmq) == 8 && offsetof(gm_t26btp89ipqmq, f0) == 0 && offsetof(gm_t26btp89ipqmq, f1) == 8, "layout of `TomlError![]Entry`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tin97tt4ud0s1 v1; } f1; } gm_t62efos6ssciq;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_ti0g3bmheuq9o f2; } gm_t6b36gvdk984b;
_Static_assert(sizeof(gm_t6h2b31csotun) == 32 && _Alignof(gm_t6h2b31csotun) == 8 && offsetof(gm_t6h2b31csotun, f0) == 0 && offsetof(gm_t6h2b31csotun, f1) == 8, "layout of `ManifestError!()`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_ti0g3bmheuq9o v1; } f1; } gm_tacj1cskem694;
_Static_assert(sizeof(gm_tccklsmdasd9s) == 32 && _Alignof(gm_tccklsmdasd9s) == 8 && offsetof(gm_tccklsmdasd9s, f0) == 0 && offsetof(gm_tccklsmdasd9s, f1) == 8, "layout of `ManifestError!?string`");
_Static_assert(sizeof(gm_tdt8gkqcl7b0m) == 28 && _Alignof(gm_tdt8gkqcl7b0m) == 4 && offsetof(gm_tdt8gkqcl7b0m, f0) == 0 && offsetof(gm_tdt8gkqcl7b0m, f1) == 12 && offsetof(gm_tdt8gkqcl7b0m, f2) == 24, "layout of `Datetime`");
_Static_assert(sizeof(gm_ti0g3bmheuq9o) == 152 && _Alignof(gm_ti0g3bmheuq9o) == 8 && offsetof(gm_ti0g3bmheuq9o, f0) == 0 && offsetof(gm_ti0g3bmheuq9o, f1) == 2 && offsetof(gm_ti0g3bmheuq9o, f2) == 8 && offsetof(gm_ti0g3bmheuq9o, f3) == 32 && offsetof(gm_ti0g3bmheuq9o, f4) == 56 && offsetof(gm_ti0g3bmheuq9o, f5) == 80 && offsetof(gm_ti0g3bmheuq9o, f6) == 104 && offsetof(gm_ti0g3bmheuq9o, f7) == 128, "layout of `BuildSettings`");
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
typedef struct { gm_th2lqbo77pvsc f0; gm_th2lqbo77pvsc f1; gm_trqfvmjtt4sij f2; gm_ti0g3bmheuq9o f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; } gm_tm43kqe3e8b4a;
_Static_assert(sizeof(gm_toa5kh9gm9738) == 48 && _Alignof(gm_toa5kh9gm9738) == 8 && offsetof(gm_toa5kh9gm9738, f0) == 0 && offsetof(gm_toa5kh9gm9738, f1) == 8, "layout of `(usize, LintRule)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tin97tt4ud0s1 v0; gm_b16_8 v1; gm_b16_8 v2; gm_b16_8 v3; } f1; } gm_toq2f2q4opoa3;
_Static_assert(sizeof(gm_tptmds653bni0) == 32 && _Alignof(gm_tptmds653bni0) == 8 && offsetof(gm_tptmds653bni0, f0) == 0 && offsetof(gm_tptmds653bni0, f1) == 8, "layout of `ManifestError![]const string`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; int64_t v1; double v2; uint8_t v3; gm_tdt8gkqcl7b0m v4; gm_b16_8 v5; gm_b16_8 v6; } f1; } gm_ts70rdvc2i1hf;
_Static_assert(sizeof(gm_tt008mgut8glb) == 64 && _Alignof(gm_tt008mgut8glb) == 8 && offsetof(gm_tt008mgut8glb, f0) == 0 && offsetof(gm_tt008mgut8glb, f1) == 16 && offsetof(gm_tt008mgut8glb, f2) == 40, "layout of `UrlSource`");
_Static_assert(sizeof(gm_tvtl3n8qta358) == 64 && _Alignof(gm_tvtl3n8qta358) == 8 && offsetof(gm_tvtl3n8qta358, f0) == 0 && offsetof(gm_tvtl3n8qta358, f1) == 8, "layout of `string!Version`");
_Static_assert(sizeof(gm_t171adjpb0m86) == 160 && _Alignof(gm_t171adjpb0m86) == 8 && offsetof(gm_t171adjpb0m86, f0) == 0 && offsetof(gm_t171adjpb0m86, f1) == 8, "layout of `string!BuildSettings`");
_Static_assert(sizeof(gm_t62efos6ssciq) == 48 && _Alignof(gm_t62efos6ssciq) == 8 && offsetof(gm_t62efos6ssciq, f0) == 0 && offsetof(gm_t62efos6ssciq, f1) == 8, "layout of `string!VersionReq`");
_Static_assert(sizeof(gm_t6b36gvdk984b) == 176 && _Alignof(gm_t6b36gvdk984b) == 8 && offsetof(gm_t6b36gvdk984b, f0) == 0 && offsetof(gm_t6b36gvdk984b, f1) == 16 && offsetof(gm_t6b36gvdk984b, f2) == 24, "layout of `Profile`");
_Static_assert(sizeof(gm_tacj1cskem694) == 160 && _Alignof(gm_tacj1cskem694) == 8 && offsetof(gm_tacj1cskem694, f0) == 0 && offsetof(gm_tacj1cskem694, f1) == 8, "layout of `ManifestError!BuildSettings`");
typedef struct { gm_b16_8 f0; gm_toq2f2q4opoa3 f1; gm_th2lqbo77pvsc f2; } gm_te5jk64pjl28k;
typedef struct { gm_b16_8 f0; gm_ts70rdvc2i1hf f1; uint64_t f2; } gm_tep2d78qpo8mq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_tm43kqe3e8b4a v1; } f1; } gm_tjgmtdrk88t7m;
_Static_assert(sizeof(gm_tm43kqe3e8b4a) == 320 && _Alignof(gm_tm43kqe3e8b4a) == 8 && offsetof(gm_tm43kqe3e8b4a, f0) == 0 && offsetof(gm_tm43kqe3e8b4a, f1) == 24 && offsetof(gm_tm43kqe3e8b4a, f2) == 48 && offsetof(gm_tm43kqe3e8b4a, f3) == 88 && offsetof(gm_tm43kqe3e8b4a, f4) == 240 && offsetof(gm_tm43kqe3e8b4a, f5) == 280, "layout of `Manifest`");
_Static_assert(sizeof(gm_toq2f2q4opoa3) == 48 && _Alignof(gm_toq2f2q4opoa3) == 8 && offsetof(gm_toq2f2q4opoa3, f0) == 0 && offsetof(gm_toq2f2q4opoa3, f1) == 8, "layout of `GitSpec`");
_Static_assert(sizeof(gm_ts70rdvc2i1hf) == 40 && _Alignof(gm_ts70rdvc2i1hf) == 8 && offsetof(gm_ts70rdvc2i1hf, f0) == 0 && offsetof(gm_ts70rdvc2i1hf, f1) == 8, "layout of `Value`");
typedef struct { gm_tep2d78qpo8mq f0; uint8_t f1; uint8_t pe[7]; } gm_tc5kq8ijf8v7q;
_Static_assert(sizeof(gm_te5jk64pjl28k) == 88 && _Alignof(gm_te5jk64pjl28k) == 8 && offsetof(gm_te5jk64pjl28k, f0) == 0 && offsetof(gm_te5jk64pjl28k, f1) == 16 && offsetof(gm_te5jk64pjl28k, f2) == 64, "layout of `GitSource`");
_Static_assert(sizeof(gm_tep2d78qpo8mq) == 64 && _Alignof(gm_tep2d78qpo8mq) == 8 && offsetof(gm_tep2d78qpo8mq, f0) == 0 && offsetof(gm_tep2d78qpo8mq, f1) == 16 && offsetof(gm_tep2d78qpo8mq, f2) == 56, "layout of `Entry`");
_Static_assert(sizeof(gm_tjgmtdrk88t7m) == 328 && _Alignof(gm_tjgmtdrk88t7m) == 8 && offsetof(gm_tjgmtdrk88t7m, f0) == 0 && offsetof(gm_tjgmtdrk88t7m, f1) == 8, "layout of `ManifestError!Manifest`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_te5jk64pjl28k v1; gm_tt008mgut8glb v2; } f1; } gm_tnlfbo6r4vlhg;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_tnlfbo6r4vlhg f2; } gm_t7tiv6vif86qg;
_Static_assert(sizeof(gm_tc5kq8ijf8v7q) == 72 && _Alignof(gm_tc5kq8ijf8v7q) == 8 && offsetof(gm_tc5kq8ijf8v7q, f0) == 0 && offsetof(gm_tc5kq8ijf8v7q, f1) == 64, "layout of `?Entry`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_tnlfbo6r4vlhg v1; } f1; } gm_tmn9qm2bp7f46;
_Static_assert(sizeof(gm_tnlfbo6r4vlhg) == 96 && _Alignof(gm_tnlfbo6r4vlhg) == 8 && offsetof(gm_tnlfbo6r4vlhg, f0) == 0 && offsetof(gm_tnlfbo6r4vlhg, f1) == 8, "layout of `Source`");
_Static_assert(sizeof(gm_t7tiv6vif86qg) == 120 && _Alignof(gm_t7tiv6vif86qg) == 8 && offsetof(gm_t7tiv6vif86qg, f0) == 0 && offsetof(gm_t7tiv6vif86qg, f1) == 16 && offsetof(gm_t7tiv6vif86qg, f2) == 24, "layout of `Dependency`");
_Static_assert(sizeof(gm_tmn9qm2bp7f46) == 104 && _Alignof(gm_tmn9qm2bp7f46) == 8 && offsetof(gm_tmn9qm2bp7f46, f0) == 0 && offsetof(gm_tmn9qm2bp7f46, f1) == 8, "layout of `ManifestError!Source`");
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
struct gm_fr_build_list_f41mb8u {
    gm_frame h;
    gm_tep2d78qpo8mq l1; /* e */
    gm_tptmds653bni0 ret;
};
struct gm_fr_build_settings_brkieib {
    gm_frame h;
    gm_t6b36gvdk984b l5; /* p */
    gm_trqfvmjtt4sij l6; /* known */
    gm_t6b36gvdk984b l9; /* p */
    gm_t171adjpb0m86 ret;
};
struct gm_fr_byte_text_9ib4q2b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_check_subdir_2uljb06 {
    gm_frame h;
    gm_t6h2b31csotun ret;
};
struct gm_fr_debug_char_p6i205h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_debug_escape_t8t1h0j {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_dep_string_mmgrsgi {
    gm_frame h;
    gm_tep2d78qpo8mq l4; /* e */
    gm_tccklsmdasd9s ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lqrk916 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lrh8b84 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qmhr0p3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_vgf3305 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_1ncs69t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_23qvjoj {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_3aass3a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4af676s {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_4eslq57 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4pbmdvl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_55igra0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5bo63p7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_64tgs30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6cnv7j9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6ld92gp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_79gt991 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7duae7m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7p2ook8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7sbr40s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_850ujed {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_86t06at {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_97etovl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9d8u2dd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_aome4un {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_dd3t0vb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fn68qf0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fqmocq1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_gs0k8gk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h0dnf9n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hvnghft {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i3a6tth {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ivhanlp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_je4jsfp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jh4rfvo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jrdns83 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jv6n7oh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ll295o3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_llhsr0b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mcrh28a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mvlqlcp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_nll5o74 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p73hfi0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p8qi5m3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pah1p62 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qjfu8g6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rlu0tid {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rp4le08 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_uqgrksh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_usjmuj4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_alnum_n81ervr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_alpha_12215ga {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_control_65ubfpo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_digit_2hoggnj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_hex_digit_q8s6utq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_ident_cont_317fpdb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_ident_start_rjefpfm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_identifier_kvlcjjo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_lower_4ebokoh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_space_or_control_3uo6i3o {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_space_uen38t5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_subdir_sjdvkdc {
    gm_frame h;
    uint8_t ret;
    gm_b0_1 w0;
};
struct gm_fr_is_upper_iekrftp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_line_of_c75gu2o {
    gm_frame h;
    gm_tep2d78qpo8mq l1; /* e */
    uint64_t ret;
};
struct gm_fr_lint_rule_o3ccae1 {
    gm_frame h;
    gm_tk9n3vlila9qg l4; /* r */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_list_7393u00 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7mv9vi7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hs66gbq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lower_ascii_uggh3ca {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_make_2ip78bj {
    gm_frame h;
    gm_tb40qn7hk0tl9 l1; /* site */
    gm_b16_8 ret;
};
struct gm_fr_mfail_uqq7o7g {
    gm_frame h;
    gm_tf1bjg81u0glv ret;
};
struct gm_fr_name_problem_6r4mp11 {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_normalize_url_faghdja {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_overlay_pjf5fej {
    gm_frame h;
    gm_ti0g3bmheuq9o l0; /* base */
    gm_ti0g3bmheuq9o l1; /* over */
    gm_ti0g3bmheuq9o ret;
};
struct gm_fr_parse_build_c2teosa {
    gm_frame h;
    gm_ti0g3bmheuq9o l3; /* b */
    gm_tep2d78qpo8mq l6; /* e */
    gm_tacj1cskem694 ret;
};
struct gm_fr_parse_dependency_8qmcjrm {
    gm_frame h;
    gm_ts70rdvc2i1hf l2; /* item */
    gm_tep2d78qpo8mq l7; /* e */
    gm_trqfvmjtt4sij l12; /* sources */
    gm_tfeab279c16rr l13; /* <tmp> */
    gm_t9bmh80edou9c l14; /* <tmp> */
    gm_t0uuhaljsf410 l19; /* <tmp> */
    gm_tdmi4fk9nhqa7 l20; /* <tmp> */
    gm_t0uuhaljsf410 l38; /* <tmp> */
    gm_tdmi4fk9nhqa7 l39; /* <tmp> */
    gm_trqfvmjtt4sij l45; /* present */
    gm_t0uuhaljsf410 l46; /* <tmp> */
    gm_tdmi4fk9nhqa7 l47; /* <tmp> */
    gm_toq2f2q4opoa3 l51; /* spec */
    gm_tin97tt4ud0s1 l54; /* req */
    gm_tmn9qm2bp7f46 ret;
};
struct gm_fr_parse_manifest_b61s3ln {
    gm_frame h;
    gm_tm43kqe3e8b4a l3; /* m */
    gm_tep2d78qpo8mq l4; /* pkg */
    gm_tep2d78qpo8mq l6; /* item */
    gm_tep2d78qpo8mq l9; /* item */
    gm_tep2d78qpo8mq l12; /* deps */
    gm_tep2d78qpo8mq l16; /* e */
    gm_tnlfbo6r4vlhg l19; /* source */
    gm_tep2d78qpo8mq l20; /* b */
    gm_tep2d78qpo8mq l22; /* l */
    gm_tep2d78qpo8mq l26; /* e */
    gm_tep2d78qpo8mq l28; /* ps */
    gm_tep2d78qpo8mq l32; /* e */
    gm_ti0g3bmheuq9o l41; /* settings */
    gm_tjgmtdrk88t7m ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7hnmra3 {
    gm_frame h;
    gm_t6b36gvdk984b l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_dob2kfb {
    gm_frame h;
    gm_tftksr4op114e l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_pdknc9g {
    gm_frame h;
    gm_t7tiv6vif86qg l1; /* x */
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
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_c7q5gk0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_na50r9m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ngq1kvf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_spec_equal_foa1umn {
    gm_frame h;
    gm_toq2f2q4opoa3 l0; /* a */
    gm_toq2f2q4opoa3 l1; /* b */
    gm_tin97tt4ud0s1 l2; /* x */
    gm_tin97tt4ud0s1 l3; /* y */
    uint8_t ret;
};
struct gm_fr_spec_text_9k2gjft {
    gm_frame h;
    gm_toq2f2q4opoa3 l0; /* s */
    gm_tin97tt4ud0s1 l1; /* r */
    gm_b16_8 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_string_array_bn13c0i {
    gm_frame h;
    gm_ts70rdvc2i1hf l0; /* v */
    gm_trqfvmjtt4sij l2; /* out */
    gm_ts70rdvc2i1hf l5; /* it */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_to_lower_0fu6efk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_trim_ascii_c9j36d1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_url_problem_38kdh3a {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_write_kki8q0t {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_as_string_ueek2kh(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_as_table_njgivq6(void *gm_out, const void * a0);
__attribute__((aligned(4))) void gm_f_build_list_f41mb8u(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_build_settings_brkieib(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
__attribute__((aligned(4))) void gm_f_check_subdir_2uljb06(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_char_p6i205h(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_escape_t8t1h0j(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_dep_string_mmgrsgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lqrk916(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lrh8b84(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmhr0p3(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_2uh93hs(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vgf3305(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_0dva8tv(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_15426cv(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ncs69t(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_23qvjoj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4af676s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4eslq57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4pbmdvl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_55igra0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5bo63p7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_64tgs30(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6cnv7j9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ld92gp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79gt991(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7duae7m(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7p2ook8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7sbr40s(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_850ujed(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86t06at(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aome4un(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd3t0vb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fn68qf0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fqmocq1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gs0k8gk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h0dnf9n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hvnghft(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i3a6tth(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivhanlp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_je4jsfp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jh4rfvo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrdns83(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jv6n7oh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ll295o3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_llhsr0b(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcrh28a(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mvlqlcp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nll5o74(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qjfu8g6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rlu0tid(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rp4le08(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uqgrksh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_usjmuj4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_control_65ubfpo(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_hex_digit_q8s6utq(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_start_rjefpfm(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_identifier_kvlcjjo(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_reserved_type_name_tuq4qsj(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_or_control_3uo6i3o(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_line_of_c75gu2o(gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lint_rule_o3ccae1(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_7393u00(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7mv9vi7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hs66gbq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_lower_ascii_uggh3ca(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mfail_uqq7o7g(void *gm_out, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf1bjg81u0glv gm_f_mfail_uqq7o7g_c(uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_url_faghdja(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_overlay_pjf5fej(void *gm_out, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_ti0g3bmheuq9o gm_f_overlay_pjf5fej_c(gm_ti0g3bmheuq9o a0, gm_ti0g3bmheuq9o a1);
__attribute__((aligned(4))) void gm_f_parse_build_c2teosa(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_parse_dependency_8qmcjrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_toml_gjtmf79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_version_9a6ns50(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_version_req_alipvfi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_csc7lc6jlkqkuq gm_f_position_raui1lv(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7hnmra3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dob2kfb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pdknc9g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c7q5gk0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_na50r9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ngq1kvf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) uint8_t gm_f_req_equal_7ia8ip6(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_req_string_fk059jr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn_c(gm_toq2f2q4opoa3 a0, gm_toq2f2q4opoa3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_spec_text_9k2gjft(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_split_obtinjv_s7d377q(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_string_array_bn13c0i(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_to_lower_0fu6efk(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_ascii_c9j36d1(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_url_problem_38kdh3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
extern uint8_t gm_c4uibhng681[1120] __attribute__((aligned(8)));
extern uint8_t gm_cb60tlkkq8o[152] __attribute__((aligned(8)));
extern uint8_t gm_cev3sfhfj2p[48] __attribute__((aligned(8)));
extern uint8_t gm_cfcggcra0bi[128] __attribute__((aligned(8)));
extern uint8_t gm_cka4oohkshv[512] __attribute__((aligned(8)));
extern uint8_t gm_ct5id4947nt[144] __attribute__((aligned(8)));
extern void *const gm_hl5aqi4imlms[];
extern uint8_t gm_k8het1uej3a[40] __attribute__((aligned(8)));
extern uint8_t gm_kk5599ha5ls[40] __attribute__((aligned(8)));
extern const uint8_t gm_s02419ud122hi[8];
extern const uint8_t gm_s0i05enq0tmg0[44];
extern const uint8_t gm_s0iqiubfm7e7e[7];
extern const uint8_t gm_s0jho24omhfui[7];
extern const uint8_t gm_s0k6ioi39f878[4];
extern const uint8_t gm_s0nf1rg04f3m5[4];
extern const uint8_t gm_s0ri8hi6r25m8[37];
extern const uint8_t gm_s22g482qk7a40[3];
extern const uint8_t gm_s230fdcusa4us[33];
extern const uint8_t gm_s2568a81aaotm[70];
extern const uint8_t gm_s2go8ju7rh9bh[38];
extern const uint8_t gm_s2nmq6ak9nl9d[5];
extern const uint8_t gm_s3dj47j0skrv7[60];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s419erk5rpblh[39];
extern const uint8_t gm_s41sp7ht9l505[67];
extern const uint8_t gm_s420tm9ua7ggg[4];
extern const uint8_t gm_s460n81rl2c9c[5];
extern const uint8_t gm_s47llp68ptjgu[8];
extern const uint8_t gm_s4b0873bt7c1q[5];
extern const uint8_t gm_s4cdme6b7eogn[56];
extern const uint8_t gm_s4k7tmsh4glbh[77];
extern const uint8_t gm_s4m15r14tbnat[61];
extern const uint8_t gm_s5ojatldfpfs2[8];
extern const uint8_t gm_s5oredgotak9m[58];
extern const uint8_t gm_s5pgobtluqp1f[29];
extern const uint8_t gm_s5tee1epg2e5a[24];
extern const uint8_t gm_s6f1t1a0knpo4[82];
extern const uint8_t gm_s6gt8b7hsisgu[3];
extern const uint8_t gm_s6iuue4hdrbt9[5];
extern const uint8_t gm_s6m48vdr7h6mr[77];
extern const uint8_t gm_s6v08aos37nfe[8];
extern const uint8_t gm_s7j1ioljmsuka[19];
extern const uint8_t gm_s8f9rv6hrr024[11];
extern const uint8_t gm_s8ok287s0vtoq[38];
extern const uint8_t gm_s8sv6qdepk5ba[4];
extern const uint8_t gm_s920j0georape[5];
extern const uint8_t gm_s9cb6j5ok7bdk[3];
extern const uint8_t gm_s9eqqrnq18n3l[31];
extern const uint8_t gm_s9r72jgd5hb05[5];
extern const uint8_t gm_sa2h9vonan0ma[4];
extern const uint8_t gm_sagc0kltjb8fc[12];
extern const uint8_t gm_saja8vc684oud[41];
extern const uint8_t gm_sb21gep34rmm9[36];
extern const uint8_t gm_sbcjfjm1sdn3u[42];
extern const uint8_t gm_sckqm6be9dvme[13];
extern const uint8_t gm_scs7jonv1denn[64];
extern const uint8_t gm_sd1smnnii4cig[7];
extern const uint8_t gm_sd1tvohjm34vg[37];
extern const uint8_t gm_sdbqk29a3n8jm[13];
extern const uint8_t gm_sdru6cvprml58[29];
extern const uint8_t gm_setdfq42nhg1q[5];
extern const uint8_t gm_sf9ilivr4c86m[4];
extern const uint8_t gm_sfag3nu74qn7r[31];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sflee3fpg0btv[5];
extern const uint8_t gm_sfvspsnv23gbt[7];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg9l06oo908p3[45];
extern const uint8_t gm_sgdafdv2n5c25[5];
extern const uint8_t gm_sh4f06c2ecgj1[5];
extern const uint8_t gm_shc8a6qgqrqaf[42];
extern const uint8_t gm_shl9ceh0q5tpe[6];
extern const uint8_t gm_sitcmrrnvoedc[55];
extern const uint8_t gm_sius9pki5u4e3[5];
extern const uint8_t gm_sj2jft9n0jm50[3];
extern const uint8_t gm_sjqf7m3o9alo0[9];
extern const uint8_t gm_sjrtlfuv3os00[75];
extern const uint8_t gm_skbosgm06mmhc[57];
extern const uint8_t gm_skeo8nnnc4o7f[40];
extern const uint8_t gm_skki6c17jgbtj[30];
extern const uint8_t gm_sknsei1oiabnd[13];
extern const uint8_t gm_skof48dte1s1o[13];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_skp2amifebhq6[41];
extern const uint8_t gm_sl0oflhpdomi7[5];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sla3alt5340mf[8];
extern const uint8_t gm_slb6cj7ndgvdm[6];
extern const uint8_t gm_slc3n2ku5uff5[55];
extern const uint8_t gm_slfpvqm0f02j6[8];
extern const uint8_t gm_slllafvm0pbeb[6];
extern const uint8_t gm_sm294gmh9789j[39];
extern const uint8_t gm_smee1janbl2t9[3];
extern const uint8_t gm_smimi08sfrg0n[5];
extern const uint8_t gm_sn4utba4jl66l[9];
extern const uint8_t gm_sn57nkh1rblgd[62];
extern const uint8_t gm_sn5ntorhqodmg[39];
extern const uint8_t gm_sn674iiiekfov[74];
extern const uint8_t gm_sna94ju8c8em3[48];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_snja7imrvdfb7[11];
extern const uint8_t gm_snqvo5bgc2fch[8];
extern const uint8_t gm_sob5t135sl7q9[34];
extern const uint8_t gm_sogv4el7uffui[58];
extern const uint8_t gm_son0j0k0t10ro[8];
extern const uint8_t gm_soofuqhnovv5o[5];
extern const uint8_t gm_sp6f2rgoi8toe[7];
extern const uint8_t gm_sp7ec3ksfdilk[5];
extern const uint8_t gm_spuk9sqnoo3ai[13];
extern const uint8_t gm_sq3r7vbcbs4ll[26];
extern const uint8_t gm_sq6e9d3107t3s[11];
extern const uint8_t gm_sqmifqg6egoj0[41];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src8rnfmstvlnko[];
extern const char gm_srcf5u59b6eh8ac[];
extern const uint8_t gm_srcf8l485c5uq[10];
extern const char gm_srcg0ns322676oc[];
extern const char gm_srci5ni72s6oj5f[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st3p5nb1e6cc8[5];
extern const uint8_t gm_su0gvqh5vvvlj[37];
extern const uint8_t gm_sukjjfkvr8401[40];
extern const uint8_t gm_sv1gci5lo7scg[5];
extern const uint8_t gm_svkmjs6p8bhtg[9];
extern const gm_tmpl gm_tpl0scna75sco5f;
extern const gm_tmpl gm_tpl1dleoebfmvhp;
extern const gm_tmpl gm_tpl21i1s6vvb3m4;
extern const gm_tmpl gm_tpl2d7ij9b2sa2u;
extern const gm_tmpl gm_tpl2n8jqp2rhn52;
extern const gm_tmpl gm_tpl5qm9nkkj1gjg;
extern const gm_tmpl gm_tpl63iuq3je4sbr;
extern const gm_tmpl gm_tpl726l5jbs5bmh;
extern const gm_tmpl gm_tpl80egqk8smgev;
extern const gm_tmpl gm_tpl8ro9atn5p92f;
extern const gm_tmpl gm_tpl9d1siq0c9pir;
extern const gm_tmpl gm_tpl9fvss98clvrp;
extern const gm_tmpl gm_tpl9qc0voknsp7g;
extern const gm_tmpl gm_tplbk1k026jl879;
extern const gm_tmpl gm_tplcilp3mvhfo4n;
extern const gm_tmpl gm_tplde4760b0jcjn;
extern const gm_tmpl gm_tpldi9jj8a80irn;
extern const gm_tmpl gm_tpled61een8fpfm;
extern const gm_tmpl gm_tplf2ivserdf4ic;
extern const gm_tmpl gm_tplfm1jmgsrn2ua;
extern const gm_tmpl gm_tplfqju53pb0vaj;
extern const gm_tmpl gm_tplhghj93ore8u2;
extern const gm_tmpl gm_tplhrqv5p3pfbh5;
extern const gm_tmpl gm_tpli9uflldtkfq3;
extern const gm_tmpl gm_tplibsdn3f4sfh0;
extern const gm_tmpl gm_tpll60ng9eo3ai8;
extern const gm_tmpl gm_tpllg65m2i6jvjk;
extern const gm_tmpl gm_tplllolcurrktr6;
extern const gm_tmpl gm_tplmo1fik79j6ea;
extern const gm_tmpl gm_tplmsd0sfgf2v66;
extern const gm_tmpl gm_tplnokap11rv9jr;
extern const gm_tmpl gm_tplns4e3al0r331;
extern const gm_tmpl gm_tplo203818ggfa8;
extern const gm_tmpl gm_tplod1bbc3c9s5j;
extern const gm_tmpl gm_tplp3rnngb19vkd;
extern const gm_tmpl gm_tplq85e99v067d0;
extern const gm_tmpl gm_tplq8t63lu2docj;
extern const gm_tmpl gm_tplqnufra7h2p1s;
extern const gm_tmpl gm_tplr9kq0pku58q3;
extern const gm_tmpl gm_tpls4ecclriepmb;
extern const gm_tmpl gm_tpltdoamgi2k9f9;
extern const gm_tmpl gm_tplto3kksb9sot8;
extern const gm_tmpl gm_tplucd2r10hh63v;
extern const gm_tmpl gm_tplv2usruqglqv9;
extern const gm_tmpl gm_tplvi7pmohm1ihu;
extern const gm_tmpl gm_tplvqfop4uu1u5q;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_byte_text_9ib4q2b F;
    uint8_t gm_l0; /* c */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kk5599ha5ls)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t2;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t4, gm_srcg0ns322676oc, 201, 5);
    uint8_t t5 = gm_l0;
    GM_ST(uint8_t, (((uint8_t *)t3) + (uintptr_t)((uint64_t)0ULL) * 1), t5);
    gm_b16_8 t6 = gm_l1;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lqrk916(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lqrk916 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 120)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lrh8b84(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lrh8b84 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 176)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qmhr0p3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qmhr0p3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1ncs69t(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1ncs69t F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sckqm6be9dvme));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl21i1s6vvb3m4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_23qvjoj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_23qvjoj F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0i05enq0tmg0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(43));
    gm_b16_8 t3 = gm_f_format_15426cv((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplhrqv5p3pfbh5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3aass3a(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3aass3a F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9r72jgd5hb05));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl80egqk8smgev), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4af676s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4af676s F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6f1t1a0knpo4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(81));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplod1bbc3c9s5j), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4eslq57(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4eslq57 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skki6c17jgbtj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq85e99v067d0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4pbmdvl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4pbmdvl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sagc0kltjb8fc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll60ng9eo3ai8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_55igra0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_55igra0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s41sp7ht9l505));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(66));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2d7ij9b2sa2u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5bo63p7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5bo63p7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjrtlfuv3os00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(74));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqnufra7h2p1s), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_64tgs30(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_64tgs30 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb21gep34rmm9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(35));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2n8jqp2rhn52), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6cnv7j9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6cnv7j9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skp2amifebhq6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(40));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9fvss98clvrp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6ld92gp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6ld92gp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s9eqqrnq18n3l));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0scna75sco5f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79gt991(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_79gt991 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjqf7m3o9alo0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplto3kksb9sot8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7duae7m(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7duae7m F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s230fdcusa4us));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv2usruqglqv9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7p2ook8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7p2ook8 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shc8a6qgqrqaf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplfm1jmgsrn2ua), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7sbr40s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7sbr40s F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_saja8vc684oud));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls4ecclriepmb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_850ujed(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_850ujed F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3dj47j0skrv7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq8t63lu2docj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86t06at(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_86t06at F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn674iiiekfov));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplp3rnngb19vkd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_97etovl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_97etovl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ok287s0vtoq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplibsdn3f4sfh0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9d8u2dd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9d8u2dd F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4k7tmsh4glbh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(76));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmo1fik79j6ea), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aome4un(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_aome4un F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4cdme6b7eogn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplr9kq0pku58q3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dd3t0vb(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_dd3t0vb F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn5ntorhqodmg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfqju53pb0vaj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fn68qf0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fn68qf0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbcjfjm1sdn3u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(41));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplns4e3al0r331), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fqmocq1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_fqmocq1 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqmifqg6egoj0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplde4760b0jcjn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gs0k8gk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_gs0k8gk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4m15r14tbnat));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl8ro9atn5p92f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h0dnf9n(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h0dnf9n F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn4utba4jl66l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpled61een8fpfm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hvnghft(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hvnghft F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn57nkh1rblgd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvi7pmohm1ihu), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i3a6tth(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_i3a6tth F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sg9l06oo908p3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplllolcurrktr6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ivhanlp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ivhanlp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5pgobtluqp1f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9qc0voknsp7g), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_je4jsfp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_je4jsfp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sukjjfkvr8401));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(39));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmsd0sfgf2v66), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jh4rfvo(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jh4rfvo F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdru6cvprml58));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldi9jj8a80irn), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jrdns83(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jrdns83 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2568a81aaotm));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl63iuq3je4sbr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jv6n7oh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jv6n7oh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_scs7jonv1denn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(63));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplucd2r10hh63v), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ll295o3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ll295o3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skbosgm06mmhc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplo203818ggfa8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_llhsr0b(void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0) {
    struct gm_fr_format_llhsr0b F;
    gm_t9qkh0rsooc8d gm_l0; /* args */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_spuk9sqnoo3ai));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_0dva8tv((void *)NULL, cx, NULL, t2, ((void *)&gm_tplcilp3mvhfo4n), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcrh28a(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mcrh28a F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sogv4el7uffui));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(57));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplbk1k026jl879), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mvlqlcp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mvlqlcp F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sitcmrrnvoedc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(54));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpltdoamgi2k9f9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nll5o74(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_nll5o74 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5oredgotak9m));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(57));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplnokap11rv9jr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p73hfi0(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p73hfi0 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s419erk5rpblh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplf2ivserdf4ic), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p8qi5m3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_p8qi5m3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skeo8nnnc4o7f));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhghj93ore8u2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pah1p62(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pah1p62 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0ri8hi6r25m8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1dleoebfmvhp), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qjfu8g6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_qjfu8g6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sd1tvohjm34vg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpli9uflldtkfq3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rlu0tid(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_rlu0tid F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknsei1oiabnd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(12));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl726l5jbs5bmh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rp4le08(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_rp4le08 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s6m48vdr7h6mr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(76));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl5qm9nkkj1gjg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_uqgrksh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_uqgrksh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm294gmh9789j));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllg65m2i6jvjk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_usjmuj4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_usjmuj4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2go8ju7rh9bh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplvqfop4uu1u5q), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_alnum_n81ervr F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alpha_12215ga(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_digit_2hoggnj(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_alpha_12215ga F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_upper_iekrftp(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_lower_4ebokoh(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_control_65ubfpo(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_control_65ubfpo F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 < ((uint8_t)32ULL));
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)127ULL)));
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_digit_2hoggnj F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)48ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)57ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_ident_cont_317fpdb F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alnum_n81ervr(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)95ULL)));
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_start_rjefpfm(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_ident_start_rjefpfm F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_alpha_12215ga(t2);
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)95ULL)));
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_lower_4ebokoh F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)97ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)122ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_or_control_3uo6i3o(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_space_or_control_3uo6i3o F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint8_t)32ULL)));
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = gm_f_is_control_65ubfpo(t4);
        gm_l1 = t5;
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_space_uen38t5(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_space_uen38t5 F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 25u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t t2 = gm_l0;
    uint8_t t3 = ((t2 == ((uint8_t)32ULL)));
    if (t3) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = ((t4 == ((uint8_t)9ULL)));
        gm_l5 = t5;
    }
    uint8_t t6 = gm_l5;
    if (t6) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t7 = gm_l0;
        uint8_t t8 = ((t7 == ((uint8_t)10ULL)));
        gm_l4 = t8;
    }
    uint8_t t9 = gm_l4;
    if (t9) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint8_t t10 = gm_l0;
        uint8_t t11 = ((t10 == ((uint8_t)13ULL)));
        gm_l3 = t11;
    }
    uint8_t t12 = gm_l3;
    if (t12) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t13 = gm_l0;
        uint8_t t14 = ((t13 == ((uint8_t)11ULL)));
        gm_l2 = t14;
    }
    uint8_t t15 = gm_l2;
    if (t15) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t16 = gm_l0;
        uint8_t t17 = ((t16 == ((uint8_t)12ULL)));
        gm_l1 = t17;
    }
    uint8_t t18 = gm_l1;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_upper_iekrftp F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 9u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint8_t)65ULL));
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 <= ((uint8_t)90ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_line_of_c75gu2o(gm_b16_8 a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_line_of_c75gu2o F;
    gm_b16_8 gm_l0; /* text */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d gm_l2;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)a1) + 56));
    gm_t2lqu8jsj511d t4 = GM_CONV(gm_t2lqu8jsj511d, gm_f_position_raui1lv(t2, t3));
    gm_l2 = t4;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_7393u00(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7393u00 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lqrk916();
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
inline __attribute__((aligned(4))) void gm_f_list_7mv9vi7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7mv9vi7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qmhr0p3();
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
inline __attribute__((aligned(4))) void gm_f_list_hs66gbq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hs66gbq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lrh8b84();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1) {
    struct gm_fr_make_2ip78bj F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_mfail_uqq7o7g(void *gm_out, uint64_t a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mfail_uqq7o7g F;
    uint64_t gm_l0; /* line */
    gm_b16_8 gm_l1; /* msg */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tf1bjg81u0glv *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tf1bjg81u0glv *)gm_out) + 8), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7hnmra3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7hnmra3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lrh8b84();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_na50r9m((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 176), ((uint8_t *)a1), 176);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 176)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dob2kfb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_dob2kfb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qmhr0p3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ngq1kvf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pdknc9g(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pdknc9g F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lqrk916();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_c7q5gk0((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)a1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    uint64_t t21 = r19;
    uint64_t t22 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_c7q5gk0(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_c7q5gk0 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_na50r9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_na50r9m F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)176ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ngq1kvf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ngq1kvf F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_to_lower_0fu6efk(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_lower_0fu6efk F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 10u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_upper_iekrftp(t2);
    if (t3) {
        uint8_t t4 = gm_l0;
        uint8_t r5; bool o6 = __builtin_add_overflow(t4, ((uint8_t)32ULL), &r5);
        if (o6) gm_trap("integer overflow in `+`", gm_srci5ni72s6oj5f, 52, 53);
        uint8_t t7 = r5;
        gm_l1 = t7;
    } else {
        uint8_t t8 = gm_l0;
        gm_l1 = t8;
    }
    uint8_t t9 = gm_l1;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kki8q0t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_kki8q0t F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snja7imrvdfb7));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(10));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl9d1siq0c9pir), t4);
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
inline __attribute__((aligned(4))) void gm_f_build_list_f41mb8u(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_build_list_f41mb8u F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 289u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_tptmds653bni0 gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    {
        gm_ts70rdvc2i1hf t2 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)a1) + 16));
        gm_f_string_array_bn13c0i((void *)&gm_l4, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l3 + 24, 0);
        ((uint8_t *)&gm_l3)[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l3 + 8), t4);
    } else {
        gm_b16_8 t5 = gm_l0;
        uint64_t t6 = gm_f_line_of_c75gu2o(t5, &(*(gm_tep2d78qpo8mq *)((uint8_t *)a1)));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_b16_8 t8 = gm_l2;
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_p73hfi0((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_tf1bjg81u0glv t12;
        gm_f_mfail_uqq7o7g((void *)&t12, t6, t11);
        GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
        ((uint8_t *)&gm_l3)[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&gm_l3 + 8), t12);
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 32);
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
inline __attribute__((aligned(4))) void gm_f_build_settings_brkieib(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_build_settings_brkieib F;
    void * gm_l0; /* m */
    gm_th2lqbo77pvsc gm_l1; /* profile */
    gm_b16_8 gm_l2; /* name */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 917u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l1))[16] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l1));
        gm_l2 = t13;
    } else {
        void * t14 = gm_l0;
        gm_ti0g3bmheuq9o t15 = GM_LD(gm_ti0g3bmheuq9o, (((uint8_t *)t14) + 88));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 0;
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 240));
    gm_l3 = t17;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l4;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t23 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t21) + (uintptr_t)t23 * 176), 176);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t25 = gm_l2;
                        uint8_t t26 = (gm_eq0iqiubfm7e(((uint8_t *)&t24), ((uint8_t *)&t25)));
                        if (t26) {
                            void * t27 = gm_l0;
                            gm_ti0g3bmheuq9o t28;
                            gm_f_overlay_pjf5fej((void *)&t28, &(*(gm_ti0g3bmheuq9o *)(((uint8_t *)t27) + 88)), &(*(gm_ti0g3bmheuq9o *)(((uint8_t *)&F.l5) + 24)));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 0;
                            GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t28);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 395, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l4;
            uint64_t r30; bool o31 = __builtin_add_overflow(t29, ((uint64_t)1ULL), &r30);
            uint64_t t32 = r30;
            gm_l4 = t32;
        }
    }
gm_lb1:;
    void * t33 = gm_l0;
    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t33) + 240) + 8));
    uint8_t t35 = ((t34 == ((uint64_t)0ULL)));
    if (t35) {
        gm_b16_8 t36 = gm_l2;
        gm_tnpifv20irnph t37;
        GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
        gm_b16_8 t38 = gm_f_format_jrdns83((void *)NULL, cx, NULL, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
        memset(&(*(gm_t171adjpb0m86 *)gm_out), 0, sizeof (*(gm_t171adjpb0m86 *)gm_out));
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t40;
        gm_f_list_epvducg((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t40;
    }
    void * t41 = gm_l0;
    gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t41) + 240));
    gm_l7 = t42;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t43 = gm_l8;
            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t45 = (t43 < t44);
            if (!t45) {
                goto gm_lb6;
            }
            {
                void * t46 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t48 = gm_l8;
                {
                    {
                        memmove(((uint8_t *)&F.l9), (((uint8_t *)t46) + (uintptr_t)t48 * 176), 176);
                        void * t49 = (void *)((uint8_t *)&F.l6);
                        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        gm_b0_1 t51 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t49, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 402, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t52 = gm_l8;
            uint64_t r53; bool o54 = __builtin_add_overflow(t52, ((uint64_t)1ULL), &r53);
            uint64_t t55 = r53;
            gm_l8 = t55;
        }
    }
gm_lb6:;
    {
        gm_b16_8 t56 = gm_l2;
        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_b16_8 t59;
        GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sg5gdnrith2i6));
        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(2));
        gm_b16_8 t60 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t61;
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t56);
        GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t60);
        gm_b16_8 t62 = gm_f_format_7p2ook8((void *)NULL, cx, NULL, &t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
        memset(&(*(gm_t171adjpb0m86 *)gm_out), 0, sizeof (*(gm_t171adjpb0m86 *)gm_out));
        ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t171adjpb0m86 *)gm_out) + 8), t63);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_byte_text_9ib4q2b(void *env, gm_node *cx, gm_node *inst, uint8_t a0);
inline __attribute__((aligned(4))) void gm_f_check_subdir_2uljb06(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1, uint64_t a2) {
    struct gm_fr_check_subdir_2uljb06 F;
    gm_b16_8 gm_l0; /* name */
    gm_th2lqbo77pvsc gm_l1; /* subdir */
    uint64_t gm_l2; /* line */
    gm_b16_8 gm_l3; /* s */
    GM_STACK_CHECK(&F, 195u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)a1))[16] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_l3 = t5;
            gm_b16_8 t6 = gm_l3;
            uint8_t t7 = gm_f_is_subdir_sjdvkdc((void *)NULL, cx, NULL, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t8 = (uint8_t)!t7;
            if (t8) {
                uint64_t t9 = gm_l2;
                gm_b16_8 t10 = gm_l0;
                gm_tnpifv20irnph t11;
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t10);
                gm_b16_8 t12 = gm_f_format_86t06at((void *)NULL, cx, NULL, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
                gm_tf1bjg81u0glv t14;
                gm_f_mfail_uqq7o7g((void *)&t14, t9, t13);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out))[0] = 1;
                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8), t14);
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 24, 0);
    ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t6h2b31csotun *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_debug_char_p6i205h(void *env, gm_node *cx, gm_node *inst, uint8_t a0) {
    struct gm_fr_debug_char_p6i205h F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 gm_l2;
    uint8_t gm_l3;
    {
        {
            uint8_t t9 = gm_l0;
            uint8_t t10 = ((t9 == ((uint8_t)10ULL)));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s460n81rl2c9c));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(4));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t12 = gm_l0;
            uint8_t t13 = ((t12 == ((uint8_t)9ULL)));
            if (!t13) {
                goto gm_lb3;
            }
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sh4f06c2ecgj1));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
            gm_l1 = t14;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t15 = gm_l0;
            uint8_t t16 = ((t15 == ((uint8_t)13ULL)));
            if (!t16) {
                goto gm_lb4;
            }
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_setdfq42nhg1q));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(4));
            gm_l1 = t17;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t18 = gm_l0;
            uint8_t t19 = ((t18 == ((uint8_t)39ULL)));
            if (!t19) {
                goto gm_lb5;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_s2nmq6ak9nl9d));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(4));
            gm_l1 = t20;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = gm_l0;
            uint8_t t22 = ((t21 == ((uint8_t)92ULL)));
            if (!t22) {
                goto gm_lb6;
            }
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s4b0873bt7c1q));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(4));
            gm_l1 = t23;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t24 = gm_l0;
            uint8_t t25 = (t24 < ((uint8_t)32ULL));
            if (t25) {
                gm_l3 = ((uint8_t)1);
            } else {
                uint8_t t26 = gm_l0;
                uint8_t t27 = ((t26 == ((uint8_t)127ULL)));
                gm_l3 = t27;
            }
            uint8_t t28 = gm_l3;
            if (t28) {
                uint8_t t29 = gm_l0;
                gm_t9qkh0rsooc8d t30;
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), t29);
                gm_b16_8 t31 = gm_f_format_llhsr0b((void *)NULL, cx, NULL, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                gm_l2 = t32;
            } else {
                uint8_t t33 = gm_l0;
                gm_b16_8 t34 = gm_f_byte_text_9ib4q2b((void *)NULL, cx, NULL, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t35;
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t34);
                gm_b16_8 t36 = gm_f_format_3aass3a((void *)NULL, cx, NULL, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
                gm_l2 = t37;
            }
            gm_b16_8 t38 = gm_l2;
            gm_l1 = t38;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 189, 50);
    }
gm_lb1:;
    gm_b16_8 t39 = gm_l1;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_debug_escape_t8t1h0j(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_debug_escape_t8t1h0j F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_trqfvmjtt4sij t15;
    gm_f_list_uvfu1k1((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t15;
    gm_b16_8 t16 = gm_l0;
    gm_l2 = t16;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l3;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t22 = gm_l3;
                {
                    {
                        uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t20) + (uintptr_t)t22 * 1));
                        gm_l4 = t23;
                        {
                            {
                                uint8_t t24 = gm_l4;
                                uint8_t t25 = ((t24 == ((uint8_t)10ULL)));
                                if (!t25) {
                                    goto gm_lb7;
                                }
                                void * t26 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t27;
                                GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s6gt8b7hsisgu));
                                GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(2));
                                gm_b0_1 t28 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t26, t27);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t29 = gm_l4;
                                uint8_t t30 = ((t29 == ((uint8_t)9ULL)));
                                if (!t30) {
                                    goto gm_lb8;
                                }
                                void * t31 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t32;
                                GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s22g482qk7a40));
                                GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(2));
                                gm_b0_1 t33 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t31, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t34 = gm_l4;
                                uint8_t t35 = ((t34 == ((uint8_t)13ULL)));
                                if (!t35) {
                                    goto gm_lb9;
                                }
                                void * t36 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t37;
                                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s9cb6j5ok7bdk));
                                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(2));
                                gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t39 = gm_l4;
                                uint8_t t40 = ((t39 == ((uint8_t)34ULL)));
                                if (!t40) {
                                    goto gm_lb10;
                                }
                                void * t41 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t42;
                                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_smee1janbl2t9));
                                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(2));
                                gm_b0_1 t43 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t41, t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t44 = gm_l4;
                                uint8_t t45 = ((t44 == ((uint8_t)39ULL)));
                                if (!t45) {
                                    goto gm_lb11;
                                }
                                void * t46 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t47;
                                GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sj2jft9n0jm50));
                                GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(2));
                                gm_b0_1 t48 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t46, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t49 = gm_l4;
                                uint8_t t50 = ((t49 == ((uint8_t)92ULL)));
                                if (!t50) {
                                    goto gm_lb12;
                                }
                                void * t51 = (void *)((uint8_t *)&F.l1);
                                gm_b16_8 t52;
                                GM_ST(void *, (uint8_t *)&t52, (void *)(gm_s3p8gug7bvl1p));
                                GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(2));
                                gm_b0_1 t53 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t51, t52);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t54 = gm_l4;
                                uint8_t t55 = (t54 < ((uint8_t)32ULL));
                                if (t55) {
                                    gm_l5 = ((uint8_t)1);
                                } else {
                                    uint8_t t56 = gm_l4;
                                    uint8_t t57 = ((t56 == ((uint8_t)127ULL)));
                                    gm_l5 = t57;
                                }
                                uint8_t t58 = gm_l5;
                                if (t58) {
                                    void * t59 = (void *)((uint8_t *)&F.l1);
                                    uint8_t t60 = gm_l4;
                                    gm_t9qkh0rsooc8d t61;
                                    GM_ST(uint8_t, ((uint8_t *)&t61 + 0), t60);
                                    gm_b0_1 t62 = gm_f_write_kki8q0t((void *)NULL, cx, NULL, t59, t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t63 = (void *)((uint8_t *)&F.l1);
                                    uint8_t t64 = gm_l4;
                                    gm_b0_1 t65 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t63, t64);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 209, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 208, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t66 = gm_l3;
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            uint64_t t69 = r67;
            gm_l3 = t69;
        }
    }
gm_lb1:;
    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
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
inline __attribute__((aligned(4))) void gm_f_dep_string_mmgrsgi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_dep_string_mmgrsgi F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* t */
    gm_b16_8 gm_l2; /* key */
    gm_b16_8 gm_l3; /* name */
    gm_b16_8 gm_l5; /* s */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tc5kq8ijf8v7q gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    {
        gm_b16_8 t2 = gm_l1;
        gm_b16_8 t3 = gm_l2;
        gm_f_find_2uh93hs((void *)&gm_l6, t2, t3);
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l6))[64] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l6), 64);
    } else {
        gm_th2lqbo77pvsc t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t5);
        goto gm_fdone;
    }
    {
        gm_ts70rdvc2i1hf t6 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l4) + 16));
        gm_f_as_string_ueek2kh((void *)&gm_l7, &t6);
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
    if (t7) {
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
        gm_l5 = t8;
    } else {
        gm_b16_8 t9 = gm_l0;
        uint64_t t10 = gm_f_line_of_c75gu2o(t9, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
        gm_b16_8 t11 = gm_l2;
        gm_b16_8 t12 = gm_l3;
        gm_t6j6smj7qoctu t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 16), t12);
        gm_b16_8 t14 = gm_f_format_fqmocq1((void *)NULL, cx, NULL, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_tf1bjg81u0glv t16;
        gm_f_mfail_uqq7o7g((void *)&t16, t10, t15);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 1;
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t16);
        goto gm_fdone;
    }
    {
        gm_b16_8 t17 = gm_l5;
        gm_th2lqbo77pvsc t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t18), t17);
        ((uint8_t *)&t18)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tccklsmdasd9s *)gm_out) + 8), t18);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_vgf3305(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_vgf3305 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
            if (t6) {
                gm_l2 = ((uint8_t)1);
            } else {
                gm_b16_8 t7 = gm_l1;
                gm_b16_8 t8;
                GM_ST(void *, (uint8_t *)&t8, (void *)(gm_snenkhfev166s));
                GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(2));
                gm_b16_8 t9;
                GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sl3q52ep6aa53));
                GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(1));
                gm_b16_8 t10;
                GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sp7ec3ksfdilk));
                GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(4));
                gm_tfeab279c16rr t11;
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t8);
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t9);
                GM_ST(gm_b16_8, ((uint8_t *)&t11 + 32), t10);
                uint8_t t12 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 0, ((uint8_t *)&t7))) t12 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 16, ((uint8_t *)&t7))) t12 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 32, ((uint8_t *)&t7))) t12 = 1;
                uint8_t t13 = (uint8_t)(t12);
                gm_l2 = t13;
            }
            uint8_t t14 = gm_l2;
            if (t14) {
                uint8_t t15 = 0;
                ((struct gm_fr_is_subdir_sjdvkdc *)((&F.h)->up))->ret = ((uint8_t)0);
                gm_unw.kind = GM_RETURN; gm_unw.frame = ((&F.h)->up); gm_unw.label = 0; gm_unw.is_err = t15;
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 271, 5);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_hex_digit_q8s6utq(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_hex_digit_q8s6utq F;
    uint8_t gm_l0; /* c */
    uint8_t gm_l1; /* <tmp> */
    uint8_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 31u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t t2 = gm_l0;
    gm_l1 = t2;
    uint8_t t3 = gm_l1;
    uint8_t t4 = (((uint8_t)48ULL) <= t3);
    if (t4) {
        uint8_t t5 = gm_l1;
        uint8_t t6 = (t5 <= ((uint8_t)57ULL));
        gm_l6 = t6;
    } else {
        gm_l6 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l6;
    if (t7) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t8 = gm_l0;
        gm_l2 = t8;
        uint8_t t9 = gm_l2;
        uint8_t t10 = (((uint8_t)97ULL) <= t9);
        if (t10) {
            uint8_t t11 = gm_l2;
            uint8_t t12 = (t11 <= ((uint8_t)102ULL));
            gm_l7 = t12;
        } else {
            gm_l7 = ((uint8_t)0);
        }
        uint8_t t13 = gm_l7;
        gm_l5 = t13;
    }
    uint8_t t14 = gm_l5;
    if (t14) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t15 = gm_l0;
        gm_l3 = t15;
        uint8_t t16 = gm_l3;
        uint8_t t17 = (((uint8_t)65ULL) <= t16);
        if (t17) {
            uint8_t t18 = gm_l3;
            uint8_t t19 = (t18 <= ((uint8_t)70ULL));
            gm_l8 = t19;
        } else {
            gm_l8 = ((uint8_t)0);
        }
        uint8_t t20 = gm_l8;
        gm_l4 = t20;
    }
    uint8_t t21 = gm_l4;
    F.ret = t21;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_identifier_kvlcjjo(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_identifier_kvlcjjo F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* d */
    GM_STACK_CHECK(&F, 148u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t9 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t10, gm_srcg0ns322676oc, 154, 34);
    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint8_t t12 = gm_f_is_ident_start_rjefpfm(t11);
    uint8_t t13 = (uint8_t)!t12;
    if (t13) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t14 = gm_l0;
    gm_l1 = t14;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l2;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t20 = gm_l2;
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        gm_l3 = t21;
                        uint8_t t22 = gm_l3;
                        uint8_t t23 = gm_f_is_ident_cont_317fpdb(t22);
                        uint8_t t24 = (uint8_t)!t23;
                        if (t24) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 155, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l2;
            uint64_t r26; bool o27 = __builtin_add_overflow(t25, ((uint64_t)1ULL), &r26);
            uint64_t t28 = r26;
            gm_l2 = t28;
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
extern __attribute__((aligned(4))) uint8_t gm_f_is_space_or_control_3uo6i3o(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_subdir_sjdvkdc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_subdir_sjdvkdc F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    GM_STACK_CHECK(&F, 126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        gm_l2 = ((uint8_t)1);
    } else {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6;
        GM_ST(void *, (uint8_t *)&t6, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
        uint8_t t7 = gm_f_starts_with_6vvt01e(t5, t6);
        gm_l2 = t7;
    }
    uint8_t t8 = gm_l2;
    if (t8) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t9 = gm_l0;
    gm_l1 = t9;
    {
        gm_node wn10 = {.eff = 993381376, .kind = GM_LIT, .clauses = gm_hl5aqi4imlms, .env = (void *)&F.h, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
        gm_b16_8 t13 = gm_l1;
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_st3ja0nqi37bv));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(1));
        gm_b0_1 t15 = gm_f_split_obtinjv_s7d377q((void *)NULL, (&wn10), NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_ll12;
        }
    }
    goto gm_ls16;
gm_ll12:;
    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) { gm_unw.kind = GM_NONE; goto we11; }
    goto gm_lad;
gm_ls16:;
gm_lb1:;
we11:;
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lint_rule_o3ccae1(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lint_rule_o3ccae1 F;
    gm_b16_8 gm_l0; /* name */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 346u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toa5kh9gm9738 gm_l5;
    void * t7 = (void *)((uint8_t *)gm_c4uibhng681);
    uint64_t t8 = ((uintptr_t)((uint64_t)28ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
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
                {
                    uint64_t t13 = gm_l2;
                    void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t16 = gm_l2;
                    gm_tk9n3vlila9qg t17 = GM_LD(gm_tk9n3vlila9qg, (((uint8_t *)t14) + (uintptr_t)t16 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l5 + 0), t13);
                    GM_ST(gm_tk9n3vlila9qg, ((uint8_t *)&gm_l5 + 8), t17);
                }
                {
                    {
                        uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                        gm_l3 = t18;
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l5) + 8), 40);
                        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t20 = gm_l0;
                        uint8_t t21 = (gm_eq0iqiubfm7e(((uint8_t *)&t19), ((uint8_t *)&t20)));
                        if (t21) {
                            uint64_t t22 = gm_l3;
                            gm_tf5srh4mp4b3i t23;
                            GM_ST(uint8_t, (uint8_t *)&t23 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t23 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t23 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t23), t22);
                            ((uint8_t *)&t23)[8] = 1;
                            F.ret = t23;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 385, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l2;
            uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
            uint64_t t27 = r25;
            gm_l2 = t27;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t28;
    memset(&t28, 0, sizeof t28);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lower_ascii_uggh3ca(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lower_ascii_uggh3ca F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK(&F, 302u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t8 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t7, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8het1uej3a)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t8;
    gm_b16_8 t9 = gm_l0;
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l3;
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t16 = gm_l3;
                uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                gm_tf5srh4mp4b3i t18;
                GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t18 + 0), t13);
                GM_ST(uint8_t, ((uint8_t *)&t18 + 8), t17);
                gm_l6 = t18;
                {
                    {
                        uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t19;
                        uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t20;
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l4;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcg0ns322676oc, 260, 32);
                        uint8_t t24 = gm_l5;
                        uint8_t t25 = gm_f_to_lower_0fu6efk(t24);
                        GM_ST(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1), t25);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 260, 5);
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
    gm_b16_8 t30 = gm_l1;
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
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
extern __attribute__((aligned(4))) void gm_f_mfail_uqq7o7g(void *gm_out, uint64_t a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf1bjg81u0glv gm_f_mfail_uqq7o7g_c(uint64_t a0, gm_b16_8 a1) { gm_tf1bjg81u0glv gm_r; gm_f_mfail_uqq7o7g(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_name_problem_6r4mp11(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_name_problem_6r4mp11 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* what */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* k */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* k */
    GM_STACK_CHECK(&F, 1198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    gm_b16_8 t12 = gm_l0;
    uint8_t t13 = gm_f_is_identifier_kvlcjjo(t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_b16_8 t15 = gm_l1;
        gm_b16_8 t16 = gm_l0;
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_rp4le08((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t19);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    gm_b16_8 t20 = gm_l0;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sfdbfrv46lihd));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
    uint8_t t22 = (gm_eq0iqiubfm7e(((uint8_t *)&t20), ((uint8_t *)&t21)));
    if (t22) {
        gm_b16_8 t23 = gm_l1;
        gm_tnpifv20irnph t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_i3a6tth((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t26);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    void * t27 = (void *)((uint8_t *)gm_cka4oohkshv);
    uint64_t t28 = ((uintptr_t)((uint64_t)32ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t27 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
    gm_l2 = t29;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l3;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t35 = gm_l3;
                {
                    {
                        gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t33) + (uintptr_t)t35 * 16));
                        gm_l4 = t36;
                        gm_b16_8 t37 = gm_l4;
                        gm_b16_8 t38 = gm_l0;
                        uint8_t t39 = (gm_eq0iqiubfm7e(((uint8_t *)&t37), ((uint8_t *)&t38)));
                        if (t39) {
                            gm_b16_8 t40 = gm_l1;
                            gm_b16_8 t41 = gm_l0;
                            gm_t6j6smj7qoctu t42;
                            GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t40);
                            GM_ST(gm_b16_8, ((uint8_t *)&t42 + 16), t41);
                            gm_b16_8 t43 = gm_f_format_usjmuj4((void *)NULL, cx, NULL, &t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t44);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 172, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t45 = gm_l3;
            uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)1ULL), &r46);
            uint64_t t48 = r46;
            gm_l3 = t48;
        }
    }
gm_lb1:;
    void * t49 = (void *)((uint8_t *)gm_cev3sfhfj2p);
    uint64_t t50 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t51;
    GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t49 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
    gm_l5 = t51;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t52 = gm_l6;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t54 = (t52 < t53);
            if (!t54) {
                goto gm_lb6;
            }
            {
                void * t55 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t57 = gm_l6;
                {
                    {
                        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t55) + (uintptr_t)t57 * 16));
                        gm_l7 = t58;
                        gm_b16_8 t59 = gm_l7;
                        gm_b16_8 t60 = gm_l0;
                        uint8_t t61 = (gm_eq0iqiubfm7e(((uint8_t *)&t59), ((uint8_t *)&t60)));
                        if (t61) {
                            gm_b16_8 t62 = gm_l1;
                            gm_b16_8 t63 = gm_l0;
                            gm_t6j6smj7qoctu t64;
                            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t62);
                            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 16), t63);
                            gm_b16_8 t65 = gm_f_format_usjmuj4((void *)NULL, cx, NULL, &t64);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t66);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 175, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t67 = gm_l6;
            uint64_t r68; bool o69 = __builtin_add_overflow(t67, ((uint64_t)1ULL), &r68);
            uint64_t t70 = r68;
            gm_l6 = t70;
        }
    }
gm_lb6:;
    gm_b16_8 t71 = gm_l0;
    uint8_t t72 = gm_f_is_reserved_type_name_tuq4qsj(t71);
    if (t72) {
        gm_l8 = ((uint8_t)1);
    } else {
        gm_b16_8 t73 = gm_l0;
        gm_b16_8 t74;
        GM_ST(void *, (uint8_t *)&t74, (void *)(gm_s0iqiubfm7e7e));
        GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(6));
        gm_b16_8 t75;
        GM_ST(void *, (uint8_t *)&t75, (void *)(gm_s47llp68ptjgu));
        GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(7));
        gm_b16_8 t76;
        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sflee3fpg0btv));
        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(4));
        gm_tfeab279c16rr t77;
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 0), t74);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 16), t75);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 32), t76);
        uint8_t t78 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t77) + 0, ((uint8_t *)&t73))) t78 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t77) + 16, ((uint8_t *)&t73))) t78 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t77) + 32, ((uint8_t *)&t73))) t78 = 1;
        uint8_t t79 = (uint8_t)(t78);
        gm_l8 = t79;
    }
    uint8_t t80 = gm_l8;
    if (t80) {
        gm_b16_8 t81 = gm_l1;
        gm_b16_8 t82 = gm_l0;
        gm_t6j6smj7qoctu t83;
        GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t81);
        GM_ST(gm_b16_8, ((uint8_t *)&t83 + 16), t82);
        gm_b16_8 t84 = gm_f_format_mvlqlcp((void *)NULL, cx, NULL, &t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t85);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        gm_b16_8 t86 = gm_l0;
        gm_b16_8 t87;
        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_s8sv6qdepk5ba));
        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(3));
        gm_b16_8 t88;
        GM_ST(void *, (uint8_t *)&t88, (void *)(gm_st3p5nb1e6cc8));
        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t89;
        GM_ST(gm_b16_8, ((uint8_t *)&t89 + 0), t87);
        GM_ST(gm_b16_8, ((uint8_t *)&t89 + 16), t88);
        uint8_t t90 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t89) + 0, ((uint8_t *)&t86))) t90 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t89) + 16, ((uint8_t *)&t86))) t90 = 1;
        uint8_t t91 = (uint8_t)(t90);
        if (t91) {
            gm_b16_8 t92 = gm_l1;
            gm_b16_8 t93 = gm_l0;
            gm_t6j6smj7qoctu t94;
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t92);
            GM_ST(gm_b16_8, ((uint8_t *)&t94 + 16), t93);
            gm_b16_8 t95 = gm_f_format_gs0k8gk((void *)NULL, cx, NULL, &t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&t95));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t96);
            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
            goto gm_fdone;
        }
    }
    {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_normalize_url_faghdja(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_normalize_url_faghdja F;
    gm_b16_8 gm_l0; /* url */
    gm_b16_8 gm_l1; /* u */
    GM_STACK_CHECK_SHALLOW(&F, 427u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t8 = gm_l0;
    gm_b16_8 t9 = gm_f_trim_ascii_c9j36d1(t8);
    gm_l1 = t9;
    {
        for (;;) {
            gm_b16_8 t10 = gm_l1;
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_st3ja0nqi37bv));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(1));
            uint8_t t12 = gm_f_ends_with_biriu5l(t10, t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t r16; bool o17 = __builtin_sub_overflow(t15, ((uint64_t)1ULL), &r16);
                if (o17) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 240, 39);
                uint64_t t18 = r16;
                uint64_t t19 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t20 = (uintptr_t)t18;
                if (t19 > t20 || t20 > (uintptr_t)t14) gm_trap_slice(t19, t20, t14, gm_srcg0ns322676oc, 240, 34);
                uint64_t t21 = ((uintptr_t)t18) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t22;
                GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t13 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
                gm_l1 = t22;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t23 = gm_l1;
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sp7ec3ksfdilk));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(4));
    uint8_t t25 = gm_f_ends_with_biriu5l(t23, t24);
    if (t25) {
        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r29; bool o30 = __builtin_sub_overflow(t28, ((uint64_t)4ULL), &r29);
        if (o30) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 242, 18);
        uint64_t t31 = r29;
        uint64_t t32 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t33 = (uintptr_t)t31;
        if (t32 > t33 || t33 > (uintptr_t)t27) gm_trap_slice(t32, t33, t27, gm_srcg0ns322676oc, 242, 13);
        uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t26 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
        gm_l1 = t35;
        {
            for (;;) {
                gm_b16_8 t36 = gm_l1;
                gm_b16_8 t37;
                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_st3ja0nqi37bv));
                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
                uint8_t t38 = gm_f_ends_with_biriu5l(t36, t37);
                if (!t38) {
                    goto gm_lb4;
                }
                {
                    void * t39 = GM_LD(void *, ((uint8_t *)&gm_l1));
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t r42; bool o43 = __builtin_sub_overflow(t41, ((uint64_t)1ULL), &r42);
                    if (o43) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 243, 43);
                    uint64_t t44 = r42;
                    uint64_t t45 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t46 = (uintptr_t)t44;
                    if (t45 > t46 || t46 > (uintptr_t)t40) gm_trap_slice(t45, t46, t40, gm_srcg0ns322676oc, 243, 38);
                    uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t48;
                    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t39 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                    gm_l1 = t48;
                }
gm_lb6:;
            }
        }
gm_lb4:;
    }
    gm_b16_8 t49 = gm_l1;
    F.ret = t49;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_overlay_pjf5fej(void *gm_out, const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_overlay_pjf5fej F;
    GM_STACK_CHECK_SHALLOW(&F, 312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_taari1s0m51a7 gm_l2;
    gm_tqs5p4n2tq19v gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    gm_th2lqbo77pvsc gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    gm_th2lqbo77pvsc gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    uint8_t t2 = (uint8_t)((((uint8_t *)a1))[1] != 0);
    if (t2) {
        gm_taari1s0m51a7 t3 = GM_LD(gm_taari1s0m51a7, ((uint8_t *)a1));
        gm_l2 = t3;
    } else {
        gm_taari1s0m51a7 t4 = GM_LD(gm_taari1s0m51a7, ((uint8_t *)a0));
        gm_l2 = t4;
    }
    {
        gm_taari1s0m51a7 t5 = gm_l2;
        uint8_t t6 = (uint8_t)(((((uint8_t *)a1) + 2))[1] != 0);
        if (t6) {
            gm_tqs5p4n2tq19v t7 = GM_LD(gm_tqs5p4n2tq19v, (((uint8_t *)a1) + 2));
            gm_l3 = t7;
        } else {
            gm_tqs5p4n2tq19v t8 = GM_LD(gm_tqs5p4n2tq19v, (((uint8_t *)a0) + 2));
            gm_l3 = t8;
        }
        gm_tqs5p4n2tq19v t9 = gm_l3;
        uint8_t t10 = (uint8_t)(((((uint8_t *)a1) + 8))[16] != 0);
        if (t10) {
            memmove(((uint8_t *)&gm_l4), (((uint8_t *)a1) + 8), 24);
        } else {
            memmove(((uint8_t *)&gm_l4), (((uint8_t *)a0) + 8), 24);
        }
        uint8_t t11 = (uint8_t)(((((uint8_t *)a1) + 32))[16] != 0);
        gm_th2lqbo77pvsc t12 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l4));
        if (t11) {
            memmove(((uint8_t *)&gm_l5), (((uint8_t *)a1) + 32), 24);
        } else {
            memmove(((uint8_t *)&gm_l5), (((uint8_t *)a0) + 32), 24);
        }
        uint8_t t13 = (uint8_t)(((((uint8_t *)a1) + 56))[16] != 0);
        gm_th2lqbo77pvsc t14 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l5));
        if (t13) {
            memmove(((uint8_t *)&gm_l6), (((uint8_t *)a1) + 56), 24);
        } else {
            memmove(((uint8_t *)&gm_l6), (((uint8_t *)a0) + 56), 24);
        }
        uint8_t t15 = (uint8_t)(((((uint8_t *)a1) + 80))[16] != 0);
        gm_th2lqbo77pvsc t16 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l6));
        if (t15) {
            memmove(((uint8_t *)&gm_l7), (((uint8_t *)a1) + 80), 24);
        } else {
            memmove(((uint8_t *)&gm_l7), (((uint8_t *)a0) + 80), 24);
        }
        uint8_t t17 = (uint8_t)(((((uint8_t *)a1) + 104))[16] != 0);
        gm_th2lqbo77pvsc t18 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l7));
        if (t17) {
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)a1) + 104), 24);
        } else {
            memmove(((uint8_t *)&gm_l8), (((uint8_t *)a0) + 104), 24);
        }
        uint8_t t19 = (uint8_t)(((((uint8_t *)a1) + 128))[16] != 0);
        gm_th2lqbo77pvsc t20 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l8));
        if (t19) {
            memmove(((uint8_t *)&gm_l9), (((uint8_t *)a1) + 128), 24);
        } else {
            memmove(((uint8_t *)&gm_l9), (((uint8_t *)a0) + 128), 24);
        }
        gm_th2lqbo77pvsc t21 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l9));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 4, 0);
        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 0), t5);
        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 2), t9);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 8), t12);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 32), t14);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 56), t16);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 80), t18);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 104), t20);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_ti0g3bmheuq9o *)gm_out) + 128), t21);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_ti0g3bmheuq9o gm_f_overlay_pjf5fej_c(gm_ti0g3bmheuq9o a0, gm_ti0g3bmheuq9o a1) { gm_ti0g3bmheuq9o gm_r; gm_f_overlay_pjf5fej(&gm_r, &a0, &a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_parse_build_c2teosa(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_parse_build_c2teosa F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* t */
    gm_b16_8 gm_l2; /* what */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l7; /* line */
    gm_b16_8 gm_l8; /* k */
    uint8_t gm_l9; /* known */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* x */
    gm_b16_8 gm_l13; /* s */
    uint8_t gm_l14; /* v */
    gm_b16_8 gm_l15; /* l */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_b16_8 gm_l18; /* p */
    gm_b16_8 gm_l19; /* l */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l22; /* n */
    uint8_t gm_l23; /* bad */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint8_t gm_l26; /* c */
    GM_STACK_CHECK(&F, 3357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l27;
    gm_taari1s0m51a7 gm_l28;
    gm_tptmds653bni0 gm_l29;
    gm_tptmds653bni0 gm_l30;
    gm_tptmds653bni0 gm_l31;
    gm_tptmds653bni0 gm_l32;
    uint8_t gm_l33;
    uint8_t gm_l34;
    {
        gm_taari1s0m51a7 t50;
        memset(&t50, 0, sizeof t50);
        gm_tqs5p4n2tq19v t51;
        memset(&t51, 0, sizeof t51);
        gm_th2lqbo77pvsc t52;
        memset(&t52, 0, sizeof t52);
        gm_th2lqbo77pvsc t53;
        memset(&t53, 0, sizeof t53);
        gm_th2lqbo77pvsc t54;
        memset(&t54, 0, sizeof t54);
        gm_th2lqbo77pvsc t55;
        memset(&t55, 0, sizeof t55);
        gm_th2lqbo77pvsc t56;
        memset(&t56, 0, sizeof t56);
        gm_th2lqbo77pvsc t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint32_t, (uint8_t *)&F.l3 + 4, 0);
        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&F.l3 + 0), t50);
        GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&F.l3 + 2), t51);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 8), t52);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 32), t53);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 56), t54);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 80), t55);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 104), t56);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3 + 128), t57);
        gm_b16_8 t58 = gm_l1;
        gm_l4 = t58;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t59 = gm_l5;
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t61 = (t59 < t60);
                    if (!t61) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t64 = gm_l5;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t62) + (uintptr_t)t64 * 64), 64);
                                            gm_b16_8 t65 = gm_l0;
                                            uint64_t t66 = gm_f_line_of_c75gu2o(t65, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                                            gm_l7 = t66;
                                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                            gm_l8 = t67;
                                            gm_l9 = ((uint8_t)0);
                                            void * t68 = (void *)((uint8_t *)gm_cfcggcra0bi);
                                            uint64_t t69 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t70;
                                            GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t68 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                            GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
                                            gm_l10 = t70;
                                            gm_l11 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t71 = gm_l11;
                                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                    uint8_t t73 = (t71 < t72);
                                                    if (!t73) {
                                                        goto gm_lb6;
                                                    }
                                                    {
                                                        void * t74 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                                        uint64_t t76 = gm_l11;
                                                        {
                                                            {
                                                                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)t74) + (uintptr_t)t76 * 16));
                                                                gm_l12 = t77;
                                                                gm_b16_8 t78 = gm_l12;
                                                                gm_b16_8 t79 = gm_l8;
                                                                uint8_t t80 = (gm_eq0iqiubfm7e(((uint8_t *)&t78), ((uint8_t *)&t79)));
                                                                if (t80) {
                                                                    gm_l9 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb9;
                                                            }
gm_lb10:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 425, 9);
                                                        }
gm_lb9:;
                                                    }
gm_lb8:;
                                                    uint64_t t81 = gm_l11;
                                                    uint64_t r82; bool o83 = __builtin_add_overflow(t81, ((uint64_t)1ULL), &r82);
                                                    uint64_t t84 = r82;
                                                    gm_l11 = t84;
                                                }
                                            }
gm_lb6:;
                                            uint8_t t85 = gm_l9;
                                            uint8_t t86 = (uint8_t)!t85;
                                            if (t86) {
                                                uint64_t t87 = gm_l7;
                                                gm_b16_8 t88 = gm_l2;
                                                gm_b16_8 t89 = gm_l8;
                                                void * t90 = (void *)((uint8_t *)gm_cfcggcra0bi);
                                                uint64_t t91 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                gm_b16_8 t92;
                                                GM_ST(void *, (uint8_t *)&t92, (void *)(((uint8_t *)t90 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                                GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(t91));
                                                gm_b16_8 t93;
                                                GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(2));
                                                gm_b16_8 t94 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t92, t93);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tfeab279c16rr t95;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t95 + 0), t88);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t95 + 16), t89);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t95 + 32), t94);
                                                gm_b16_8 t96 = gm_f_format_23qvjoj((void *)NULL, cx, NULL, &t95);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
                                                gm_tf1bjg81u0glv t98;
                                                gm_f_mfail_uqq7o7g((void *)&t98, t87, t97);
                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t98);
                                                goto gm_fdone;
                                            }
                                            {
                                                {
                                                    {
                                                        gm_b16_8 t99 = gm_l8;
                                                        gm_b16_8 t100;
                                                        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sgdafdv2n5c25));
                                                        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(4));
                                                        uint8_t t101 = (gm_eq0iqiubfm7e(((uint8_t *)&t99), ((uint8_t *)&t100)));
                                                        if (!t101) {
                                                            goto gm_lb12;
                                                        }
                                                        {
                                                            gm_ts70rdvc2i1hf t102 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l6) + 16));
                                                            gm_f_as_string_ueek2kh((void *)&gm_l27, &t102);
                                                        }
                                                        uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l27))[16] != 0);
                                                        if (t103) {
                                                            gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                            gm_l13 = t104;
                                                        } else {
                                                            uint64_t t105 = gm_l7;
                                                            gm_b16_8 t106 = gm_l2;
                                                            gm_tnpifv20irnph t107;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t107 + 0), t106);
                                                            gm_b16_8 t108 = gm_f_format_4eslq57((void *)NULL, cx, NULL, t107);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
                                                            gm_tf1bjg81u0glv t110;
                                                            gm_f_mfail_uqq7o7g((void *)&t110, t105, t109);
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t110);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            {
                                                                gm_b16_8 t111 = gm_l13;
                                                                gm_b16_8 t112;
                                                                GM_ST(void *, (uint8_t *)&t112, (void *)(gm_shl9ceh0q5tpe));
                                                                GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(5));
                                                                uint8_t t113 = (gm_eq0iqiubfm7e(((uint8_t *)&t111), ((uint8_t *)&t112)));
                                                                if (!t113) {
                                                                    goto gm_lb14;
                                                                }
                                                                gm_t9qkh0rsooc8d t114;
                                                                GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)0ULL));
                                                                gm_taari1s0m51a7 t115;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t115), t114);
                                                                ((uint8_t *)&t115)[1] = 1;
                                                                gm_l28 = t115;
                                                                goto gm_lb13;
                                                            }
gm_lb14:;
                                                            {
                                                                gm_b16_8 t116 = gm_l13;
                                                                gm_b16_8 t117;
                                                                GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s02419ud122hi));
                                                                GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(7));
                                                                uint8_t t118 = (gm_eq0iqiubfm7e(((uint8_t *)&t116), ((uint8_t *)&t117)));
                                                                if (!t118) {
                                                                    goto gm_lb15;
                                                                }
                                                                gm_t9qkh0rsooc8d t119;
                                                                GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)1ULL));
                                                                gm_taari1s0m51a7 t120;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t120), t119);
                                                                ((uint8_t *)&t120)[1] = 1;
                                                                gm_l28 = t120;
                                                                goto gm_lb13;
                                                            }
gm_lb15:;
                                                            {
                                                                gm_b16_8 t121 = gm_l13;
                                                                gm_b16_8 t122;
                                                                GM_ST(void *, (uint8_t *)&t122, (void *)(gm_s6iuue4hdrbt9));
                                                                GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(4));
                                                                uint8_t t123 = (gm_eq0iqiubfm7e(((uint8_t *)&t121), ((uint8_t *)&t122)));
                                                                if (!t123) {
                                                                    goto gm_lb16;
                                                                }
                                                                gm_t9qkh0rsooc8d t124;
                                                                GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)2ULL));
                                                                gm_taari1s0m51a7 t125;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t125), t124);
                                                                ((uint8_t *)&t125)[1] = 1;
                                                                gm_l28 = t125;
                                                                goto gm_lb13;
                                                            }
gm_lb16:;
                                                            {
                                                                gm_b16_8 t126 = gm_l13;
                                                                gm_b16_8 t127;
                                                                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_sl0oflhpdomi7));
                                                                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(4));
                                                                uint8_t t128 = (gm_eq0iqiubfm7e(((uint8_t *)&t126), ((uint8_t *)&t127)));
                                                                if (!t128) {
                                                                    goto gm_lb17;
                                                                }
                                                                gm_t9qkh0rsooc8d t129;
                                                                GM_ST(uint8_t, ((uint8_t *)&t129 + 0), ((uint8_t)3ULL));
                                                                gm_taari1s0m51a7 t130;
                                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t130), t129);
                                                                ((uint8_t *)&t130)[1] = 1;
                                                                gm_l28 = t130;
                                                                goto gm_lb13;
                                                            }
gm_lb17:;
                                                            {
                                                                uint64_t t131 = gm_l7;
                                                                gm_b16_8 t132 = gm_l13;
                                                                gm_b16_8 t133 = gm_l2;
                                                                gm_t6j6smj7qoctu t134;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t132);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
                                                                gm_b16_8 t135 = gm_f_format_mcrh28a((void *)NULL, cx, NULL, &t134);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
                                                                gm_tf1bjg81u0glv t137;
                                                                gm_f_mfail_uqq7o7g((void *)&t137, t131, t136);
                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t137);
                                                                goto gm_fdone;
                                                            }
gm_lb18:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 434, 26);
                                                        }
gm_lb13:;
                                                        gm_taari1s0m51a7 t138 = gm_l28;
                                                        GM_ST(gm_taari1s0m51a7, ((uint8_t *)&F.l3), t138);
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                }
                                                {
                                                    {
                                                        gm_b16_8 t139 = gm_l8;
                                                        gm_b16_8 t140;
                                                        GM_ST(void *, (uint8_t *)&t140, (void *)(gm_sq6e9d3107t3s));
                                                        GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(10));
                                                        uint8_t t141 = (gm_eq0iqiubfm7e(((uint8_t *)&t139), ((uint8_t *)&t140)));
                                                        if (!t141) {
                                                            goto gm_lb19;
                                                        }
                                                        {
                                                            {
                                                                uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 0));
                                                                uint8_t t143 = (uint8_t)(t142 == ((uint8_t)3ULL));
                                                                if (!t143) {
                                                                    goto gm_lb21;
                                                                }
                                                                uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 16) + 8));
                                                                gm_l14 = t144;
                                                                uint8_t t145 = gm_l14;
                                                                gm_tqs5p4n2tq19v t146;
                                                                GM_ST(uint8_t, ((uint8_t *)&t146), t145);
                                                                ((uint8_t *)&t146)[1] = 1;
                                                                GM_ST(gm_tqs5p4n2tq19v, (((uint8_t *)&F.l3) + 2), t146);
                                                                goto gm_lb20;
                                                            }
gm_lb21:;
                                                            {
                                                                uint64_t t147 = gm_l7;
                                                                gm_b16_8 t148 = gm_l2;
                                                                gm_tnpifv20irnph t149;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t149 + 0), t148);
                                                                gm_b16_8 t150 = gm_f_format_6cnv7j9((void *)NULL, cx, NULL, t149);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&t150));
                                                                gm_tf1bjg81u0glv t152;
                                                                gm_f_mfail_uqq7o7g((void *)&t152, t147, t151);
                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t152);
                                                                goto gm_fdone;
                                                            }
                                                        }
gm_lb20:;
                                                        goto gm_lb11;
                                                    }
gm_lb19:;
                                                    {
                                                        gm_b16_8 t153 = gm_l8;
                                                        gm_b16_8 t154;
                                                        GM_ST(void *, (uint8_t *)&t154, (void *)(gm_sp6f2rgoi8toe));
                                                        GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(6));
                                                        uint8_t t155 = (gm_eq0iqiubfm7e(((uint8_t *)&t153), ((uint8_t *)&t154)));
                                                        if (!t155) {
                                                            goto gm_lb22;
                                                        }
                                                        {
                                                            gm_b16_8 t156 = gm_l0;
                                                            gm_b16_8 t157 = gm_l2;
                                                            gm_tep2d78qpo8mq t158 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l29, (void *)NULL, cx, NULL, t156, &t158, t157);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t159 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                                        if (t159) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t160 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l29) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t160);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            gm_b16_8 t161 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                                                            gm_th2lqbo77pvsc t162;
                                                            GM_ST(uint8_t, (uint8_t *)&t162 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t162 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t162 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t162), t161);
                                                            ((uint8_t *)&t162)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 8), t162);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb22:;
                                                    {
                                                        gm_b16_8 t163 = gm_l8;
                                                        gm_b16_8 t164;
                                                        GM_ST(void *, (uint8_t *)&t164, (void *)(gm_slfpvqm0f02j6));
                                                        GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(7));
                                                        uint8_t t165 = (gm_eq0iqiubfm7e(((uint8_t *)&t163), ((uint8_t *)&t164)));
                                                        if (!t165) {
                                                            goto gm_lb23;
                                                        }
                                                        {
                                                            gm_b16_8 t166 = gm_l0;
                                                            gm_b16_8 t167 = gm_l2;
                                                            gm_tep2d78qpo8mq t168 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l30, (void *)NULL, cx, NULL, t166, &t168, t167);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t169 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                                        if (t169) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t170 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l30) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t170);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            gm_b16_8 t171 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l30) + 8));
                                                            gm_th2lqbo77pvsc t172;
                                                            GM_ST(uint8_t, (uint8_t *)&t172 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t172 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t172 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t172), t171);
                                                            ((uint8_t *)&t172)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 32), t172);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb23:;
                                                    {
                                                        {
                                                            {
                                                                gm_b16_8 t173 = gm_l8;
                                                                gm_b16_8 t174;
                                                                GM_ST(void *, (uint8_t *)&t174, (void *)(gm_srcf8l485c5uq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(9));
                                                                uint8_t t175 = (gm_eq0iqiubfm7e(((uint8_t *)&t173), ((uint8_t *)&t174)));
                                                                if (!t175) {
                                                                    goto gm_lb26;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb26:;
                                                            {
                                                                gm_b16_8 t176 = gm_l8;
                                                                gm_b16_8 t177;
                                                                GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sdbqk29a3n8jm));
                                                                GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(12));
                                                                uint8_t t178 = (gm_eq0iqiubfm7e(((uint8_t *)&t176), ((uint8_t *)&t177)));
                                                                if (!t178) {
                                                                    goto gm_lb27;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb27:;
                                                            {
                                                                gm_b16_8 t179 = gm_l8;
                                                                gm_b16_8 t180;
                                                                GM_ST(void *, (uint8_t *)&t180, (void *)(gm_svkmjs6p8bhtg));
                                                                GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(8));
                                                                uint8_t t181 = (gm_eq0iqiubfm7e(((uint8_t *)&t179), ((uint8_t *)&t180)));
                                                                if (!t181) {
                                                                    goto gm_lb28;
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb28:;
                                                            goto gm_lb24;
                                                        }
gm_lb25:;
                                                        {
                                                            gm_b16_8 t182 = gm_l0;
                                                            gm_b16_8 t183 = gm_l2;
                                                            gm_tep2d78qpo8mq t184 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l31, (void *)NULL, cx, NULL, t182, &t184, t183);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t185 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
                                                        if (t185) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t186 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l31) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t186);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t187 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l31) + 8));
                                                        gm_l15 = t187;
                                                        gm_b16_8 t188 = gm_l15;
                                                        gm_l16 = t188;
                                                        gm_l17 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t189 = gm_l17;
                                                                uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                uint8_t t191 = (t189 < t190);
                                                                if (!t191) {
                                                                    goto gm_lb29;
                                                                }
                                                                {
                                                                    void * t192 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                                    uint64_t t193 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                                    uint64_t t194 = gm_l17;
                                                                    {
                                                                        {
                                                                            gm_b16_8 t195 = GM_LD(gm_b16_8, (((uint8_t *)t192) + (uintptr_t)t194 * 16));
                                                                            gm_l18 = t195;
                                                                            uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                                            uint8_t t197 = ((t196 == ((uint64_t)0ULL)));
                                                                            if (t197) {
                                                                                uint64_t t198 = gm_l7;
                                                                                gm_b16_8 t199 = gm_l8;
                                                                                gm_b16_8 t200 = gm_l2;
                                                                                gm_t6j6smj7qoctu t201;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 0), t199);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t201 + 16), t200);
                                                                                gm_b16_8 t202 = gm_f_format_6ld92gp((void *)NULL, cx, NULL, &t201);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&t202));
                                                                                gm_tf1bjg81u0glv t204;
                                                                                gm_f_mfail_uqq7o7g((void *)&t204, t198, t203);
                                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t204);
                                                                                goto gm_fdone;
                                                                            }
                                                                            goto gm_lb32;
                                                                        }
gm_lb33:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 450, 17);
                                                                    }
gm_lb32:;
                                                                }
gm_lb31:;
                                                                uint64_t t205 = gm_l17;
                                                                uint64_t r206; bool o207 = __builtin_add_overflow(t205, ((uint64_t)1ULL), &r206);
                                                                uint64_t t208 = r206;
                                                                gm_l17 = t208;
                                                            }
                                                        }
gm_lb29:;
                                                        {
                                                            {
                                                                gm_b16_8 t209 = gm_l8;
                                                                gm_b16_8 t210;
                                                                GM_ST(void *, (uint8_t *)&t210, (void *)(gm_srcf8l485c5uq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(9));
                                                                uint8_t t211 = (gm_eq0iqiubfm7e(((uint8_t *)&t209), ((uint8_t *)&t210)));
                                                                if (!t211) {
                                                                    goto gm_lb35;
                                                                }
                                                                gm_b16_8 t212 = gm_l15;
                                                                gm_th2lqbo77pvsc t213;
                                                                GM_ST(uint8_t, (uint8_t *)&t213 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t213 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t213 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t213), t212);
                                                                ((uint8_t *)&t213)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 56), t213);
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            {
                                                                gm_b16_8 t214 = gm_l8;
                                                                gm_b16_8 t215;
                                                                GM_ST(void *, (uint8_t *)&t215, (void *)(gm_sdbqk29a3n8jm));
                                                                GM_ST(uintptr_t, (uint8_t *)&t215 + 8, (uintptr_t)(12));
                                                                uint8_t t216 = (gm_eq0iqiubfm7e(((uint8_t *)&t214), ((uint8_t *)&t215)));
                                                                if (!t216) {
                                                                    goto gm_lb36;
                                                                }
                                                                gm_b16_8 t217 = gm_l15;
                                                                gm_th2lqbo77pvsc t218;
                                                                GM_ST(uint8_t, (uint8_t *)&t218 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t218 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t218 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t218), t217);
                                                                ((uint8_t *)&t218)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 80), t218);
                                                                goto gm_lb34;
                                                            }
gm_lb36:;
                                                            {
                                                                gm_b16_8 t219 = gm_l15;
                                                                gm_th2lqbo77pvsc t220;
                                                                GM_ST(uint8_t, (uint8_t *)&t220 + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t220 + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t220 + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t220), t219);
                                                                ((uint8_t *)&t220)[16] = 1;
                                                                GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 128), t220);
                                                                goto gm_lb34;
                                                            }
gm_lb37:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 453, 17);
                                                        }
gm_lb34:;
                                                        goto gm_lb11;
                                                    }
gm_lb24:;
                                                }
                                                {
                                                    {
                                                        {
                                                            gm_b16_8 t221 = gm_l0;
                                                            gm_b16_8 t222 = gm_l2;
                                                            gm_tep2d78qpo8mq t223 = GM_LD(gm_tep2d78qpo8mq, ((uint8_t *)&F.l6));
                                                            gm_f_build_list_f41mb8u((void *)&gm_l32, (void *)NULL, cx, NULL, t221, &t223, t222);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t224 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                                                        if (t224) {
                                                        } else {
                                                            gm_tf1bjg81u0glv t225 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l32) + 8));
                                                            memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                            ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t225);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t226 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l32) + 8));
                                                        gm_l19 = t226;
                                                        gm_b16_8 t227 = gm_l19;
                                                        gm_l20 = t227;
                                                        gm_l21 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t228 = gm_l21;
                                                                uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                uint8_t t230 = (t228 < t229);
                                                                if (!t230) {
                                                                    goto gm_lb39;
                                                                }
                                                                {
                                                                    void * t231 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                    uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                    uint64_t t233 = gm_l21;
                                                                    {
                                                                        {
                                                                            gm_b16_8 t234 = GM_LD(gm_b16_8, (((uint8_t *)t231) + (uintptr_t)t233 * 16));
                                                                            gm_l22 = t234;
                                                                            uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                                                            uint8_t t236 = ((t235 == ((uint64_t)0ULL)));
                                                                            if (t236) {
                                                                                gm_l33 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t237 = gm_l22;
                                                                                gm_b16_8 t238;
                                                                                GM_ST(void *, (uint8_t *)&t238, (void *)(gm_skolmnfc0ccbd));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t238 + 8, (uintptr_t)(1));
                                                                                uint8_t t239 = gm_f_starts_with_6vvt01e(t237, t238);
                                                                                gm_l33 = t239;
                                                                            }
                                                                            uint8_t t240 = gm_l33;
                                                                            gm_l23 = t240;
                                                                            gm_b16_8 t241 = gm_l22;
                                                                            gm_l24 = t241;
                                                                            gm_l25 = ((uint64_t)0ULL);
                                                                            {
                                                                                for (;;) {
                                                                                    uint64_t t242 = gm_l25;
                                                                                    uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                    uint8_t t244 = (t242 < t243);
                                                                                    if (!t244) {
                                                                                        goto gm_lb44;
                                                                                    }
                                                                                    {
                                                                                        void * t245 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                                                                        uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                                                                        uint64_t t247 = gm_l25;
                                                                                        {
                                                                                            {
                                                                                                uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)t245) + (uintptr_t)t247 * 1));
                                                                                                gm_l26 = t248;
                                                                                                uint8_t t249 = gm_l26;
                                                                                                uint8_t t250 = gm_f_is_space_uen38t5(t249);
                                                                                                if (t250) {
                                                                                                    gm_l34 = ((uint8_t)1);
                                                                                                } else {
                                                                                                    uint8_t t251 = gm_l26;
                                                                                                    uint8_t t252 = ((t251 == ((uint8_t)47ULL)));
                                                                                                    gm_l34 = t252;
                                                                                                }
                                                                                                uint8_t t253 = gm_l34;
                                                                                                if (t253) {
                                                                                                    gm_l23 = ((uint8_t)1);
                                                                                                }
                                                                                                goto gm_lb47;
                                                                                            }
gm_lb48:;
                                                                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 463, 21);
                                                                                        }
gm_lb47:;
                                                                                    }
gm_lb46:;
                                                                                    uint64_t t254 = gm_l25;
                                                                                    uint64_t r255; bool o256 = __builtin_add_overflow(t254, ((uint64_t)1ULL), &r255);
                                                                                    uint64_t t257 = r255;
                                                                                    gm_l25 = t257;
                                                                                }
                                                                            }
gm_lb44:;
                                                                            uint8_t t258 = gm_l23;
                                                                            if (t258) {
                                                                                uint64_t t259 = gm_l7;
                                                                                gm_b16_8 t260 = gm_l22;
                                                                                gm_b16_8 t261 = gm_l2;
                                                                                gm_t6j6smj7qoctu t262;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t262 + 0), t260);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t262 + 16), t261);
                                                                                gm_b16_8 t263 = gm_f_format_jv6n7oh((void *)NULL, cx, NULL, &t262);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t264 = GM_LD(gm_b16_8, ((uint8_t *)&t263));
                                                                                gm_tf1bjg81u0glv t265;
                                                                                gm_f_mfail_uqq7o7g((void *)&t265, t259, t264);
                                                                                memset(&(*(gm_tacj1cskem694 *)gm_out), 0, sizeof (*(gm_tacj1cskem694 *)gm_out));
                                                                                ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 1;
                                                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t265);
                                                                                goto gm_fdone;
                                                                            }
                                                                            goto gm_lb42;
                                                                        }
gm_lb43:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 461, 17);
                                                                    }
gm_lb42:;
                                                                }
gm_lb41:;
                                                                uint64_t t266 = gm_l21;
                                                                uint64_t r267; bool o268 = __builtin_add_overflow(t266, ((uint64_t)1ULL), &r267);
                                                                uint64_t t269 = r267;
                                                                gm_l21 = t269;
                                                            }
                                                        }
gm_lb39:;
                                                        {
                                                            gm_b16_8 t270 = gm_l19;
                                                            gm_th2lqbo77pvsc t271;
                                                            GM_ST(uint8_t, (uint8_t *)&t271 + 17, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t271 + 18, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t271 + 20, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t271), t270);
                                                            ((uint8_t *)&t271)[16] = 1;
                                                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 104), t271);
                                                        }
                                                        goto gm_lb11;
                                                    }
gm_lb38:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 431, 9);
                                                }
                                            }
gm_lb11:;
                                        }
                                        {
                                            goto gm_lb4;
                                        }
                                    }
gm_lb5:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 421, 5);
                                }
                            }
gm_lb4:;
                        }
                    }
gm_lb3:;
                }
                {
                    uint64_t t272 = gm_l5;
                    uint64_t r273; bool o274 = __builtin_add_overflow(t272, ((uint64_t)1ULL), &r273);
                    uint64_t t275 = r273;
                    gm_l5 = t275;
                }
            }
        }
gm_lb1:;
    }
    {
        gm_ti0g3bmheuq9o t276 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out))[0] = 0;
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&(*(gm_tacj1cskem694 *)gm_out) + 8), t276);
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
__attribute__((aligned(4))) void gm_f_parse_dependency_8qmcjrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2, uint64_t a3) {
    struct gm_fr_parse_dependency_8qmcjrm F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l3; /* line */
    gm_b16_8 gm_l4; /* t */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l8; /* known */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* k */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l17; /* k */
    gm_b16_8 gm_l18; /* url0 */
    gm_b16_8 gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    gm_b16_8 gm_l23; /* k */
    gm_b16_8 gm_l24; /* url */
    gm_b16_8 gm_l25; /* p */
    gm_th2lqbo77pvsc gm_l26; /* sha */
    gm_b16_8 gm_l27; /* h0 */
    gm_b16_8 gm_l28; /* h1 */
    gm_b16_8 gm_l29; /* h */
    uint8_t gm_l30; /* ok */
    gm_b16_8 gm_l31; /* <tmp> */
    uint64_t gm_l32; /* <tmp> */
    uint8_t gm_l33; /* c */
    gm_th2lqbo77pvsc gm_l34; /* subdir */
    gm_th2lqbo77pvsc gm_l35; /* path */
    gm_th2lqbo77pvsc gm_l36; /* git_url */
    gm_b16_8 gm_l37; /* p */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l42; /* k */
    gm_b16_8 gm_l43; /* url */
    gm_b16_8 gm_l44; /* p */
    gm_b16_8 gm_l48; /* <tmp> */
    uint64_t gm_l49; /* <tmp> */
    gm_b16_8 gm_l50; /* k */
    gm_b16_8 gm_l52; /* v */
    gm_b16_8 gm_l53; /* e */
    gm_b16_8 gm_l55; /* v */
    gm_b16_8 gm_l56; /* v */
    gm_b16_8 gm_l57; /* v */
    uint8_t gm_l58; /* ok */
    gm_b16_8 gm_l59; /* <tmp> */
    uint64_t gm_l60; /* <tmp> */
    uint8_t gm_l61; /* c */
    gm_th2lqbo77pvsc gm_l62; /* subdir */
    GM_STACK_CHECK(&F, 8556u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_th2lqbo77pvsc gm_l63;
    uint8_t gm_l64;
    gm_tc5kq8ijf8v7q gm_l65;
    gm_tccklsmdasd9s gm_l66;
    gm_th2lqbo77pvsc gm_l67;
    uint8_t gm_l68;
    gm_tc5kq8ijf8v7q gm_l69;
    gm_b16_8 gm_l70;
    gm_th2lqbo77pvsc gm_l71;
    gm_tccklsmdasd9s gm_l72;
    gm_th2lqbo77pvsc gm_l73;
    gm_b16_8 gm_l74;
    gm_th2lqbo77pvsc gm_l75;
    gm_tc5kq8ijf8v7q gm_l76;
    gm_tccklsmdasd9s gm_l77;
    gm_t6h2b31csotun gm_l78;
    uint8_t gm_l79;
    gm_tc5kq8ijf8v7q gm_l80;
    gm_tccklsmdasd9s gm_l81;
    gm_tccklsmdasd9s gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint8_t gm_l85;
    gm_tc5kq8ijf8v7q gm_l86;
    gm_tccklsmdasd9s gm_l87;
    gm_b16_8 gm_l88;
    gm_th2lqbo77pvsc gm_l89;
    uint8_t gm_l90;
    gm_tc5kq8ijf8v7q gm_l91;
    gm_tccklsmdasd9s gm_l92;
    gm_th2lqbo77pvsc gm_l93;
    gm_t62efos6ssciq gm_l94;
    gm_tc5kq8ijf8v7q gm_l95;
    gm_tccklsmdasd9s gm_l96;
    gm_th2lqbo77pvsc gm_l97;
    gm_tccklsmdasd9s gm_l98;
    gm_th2lqbo77pvsc gm_l99;
    gm_tccklsmdasd9s gm_l100;
    gm_th2lqbo77pvsc gm_l101;
    gm_tccklsmdasd9s gm_l102;
    gm_t6h2b31csotun gm_l103;
    {
        gm_ts70rdvc2i1hf t83 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)a2));
        gm_f_as_table_njgivq6((void *)&gm_l63, &t83);
        uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
        if (t84) {
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
            gm_l4 = t85;
        } else {
            uint64_t t86 = gm_l3;
            gm_b16_8 t87 = gm_l1;
            gm_tnpifv20irnph t88;
            GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t87);
            gm_b16_8 t89 = gm_f_format_9d8u2dd((void *)NULL, cx, NULL, t88);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
            gm_tf1bjg81u0glv t91;
            gm_f_mfail_uqq7o7g((void *)&t91, t86, t90);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t91);
            goto gm_fdone;
        }
        gm_b16_8 t92 = gm_l4;
        gm_l5 = t92;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t93 = gm_l6;
                uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t95 = (t93 < t94);
                if (!t95) {
                    goto gm_lb1;
                }
                {
                    void * t96 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t98 = gm_l6;
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t96) + (uintptr_t)t98 * 64), 64);
                            gm_l8 = ((uint8_t)0);
                            void * t99 = (void *)((uint8_t *)gm_ct5id4947nt);
                            uint64_t t100 = ((uintptr_t)((uint64_t)9ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t101;
                            GM_ST(void *, (uint8_t *)&t101, (void *)(((uint8_t *)t99 + (uintptr_t)((uint64_t)0ULL) * 16)));
                            GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(t100));
                            gm_l9 = t101;
                            gm_l10 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t102 = gm_l10;
                                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint8_t t104 = (t102 < t103);
                                    if (!t104) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint64_t t107 = gm_l10;
                                        {
                                            {
                                                gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)t105) + (uintptr_t)t107 * 16));
                                                gm_l11 = t108;
                                                gm_b16_8 t109 = gm_l11;
                                                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                                uint8_t t111 = (gm_eq0iqiubfm7e(((uint8_t *)&t109), ((uint8_t *)&t110)));
                                                if (t111) {
                                                    gm_l8 = ((uint8_t)1);
                                                }
                                                goto gm_lb9;
                                            }
gm_lb10:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 496, 9);
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                    uint64_t t112 = gm_l10;
                                    uint64_t r113; bool o114 = __builtin_add_overflow(t112, ((uint64_t)1ULL), &r113);
                                    uint64_t t115 = r113;
                                    gm_l10 = t115;
                                }
                            }
gm_lb6:;
                            uint8_t t116 = gm_l8;
                            uint8_t t117 = (uint8_t)!t116;
                            if (t117) {
                                gm_b16_8 t118 = gm_l0;
                                uint64_t t119 = gm_f_line_of_c75gu2o(t118, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l7)));
                                gm_b16_8 t120 = gm_l1;
                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_t6j6smj7qoctu t122;
                                GM_ST(gm_b16_8, ((uint8_t *)&t122 + 0), t120);
                                GM_ST(gm_b16_8, ((uint8_t *)&t122 + 16), t121);
                                gm_b16_8 t123 = gm_f_format_je4jsfp((void *)NULL, cx, NULL, &t122);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                                gm_tf1bjg81u0glv t125;
                                gm_f_mfail_uqq7o7g((void *)&t125, t119, t124);
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t125);
                                goto gm_fdone;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 494, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t126 = gm_l6;
                uint64_t r127; bool o128 = __builtin_add_overflow(t126, ((uint64_t)1ULL), &r127);
                uint64_t t129 = r127;
                gm_l6 = t129;
            }
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t130;
        gm_f_list_epvducg((void *)&t130, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t130;
        gm_b16_8 t131;
        GM_ST(void *, (uint8_t *)&t131, (void *)(gm_smimi08sfrg0n));
        GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(4));
        gm_b16_8 t132;
        GM_ST(void *, (uint8_t *)&t132, (void *)(gm_s0k6ioi39f878));
        GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(3));
        gm_b16_8 t133;
        GM_ST(void *, (uint8_t *)&t133, (void *)(gm_sa2h9vonan0ma));
        GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(3));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 0), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 16), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l13 + 32), t133);
        gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_b16_8 t135 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 16));
        gm_b16_8 t136 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 32));
        gm_t9bmh80edou9c t137;
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t134);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 16), t135);
        GM_ST(gm_b16_8, ((uint8_t *)&t137 + 32), t136);
        F.l14 = t137;
        void * t138 = (void *)((uint8_t *)&F.l14);
        uint64_t t139 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t140;
        GM_ST(void *, (uint8_t *)&t140, (void *)(((uint8_t *)t138 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(t139));
        gm_l15 = t140;
        gm_l16 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t141 = gm_l16;
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t143 = (t141 < t142);
                if (!t143) {
                    goto gm_lb11;
                }
                {
                    void * t144 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    uint64_t t146 = gm_l16;
                    {
                        {
                            gm_b16_8 t147 = GM_LD(gm_b16_8, (((uint8_t *)t144) + (uintptr_t)t146 * 16));
                            gm_l17 = t147;
                            gm_b16_8 t148 = gm_l4;
                            gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                            gm_b16_8 t150 = gm_l17;
                            gm_f_find_2uh93hs((void *)&gm_l65, t149, t150);
                            {
                                {
                                    uint8_t t151 = (uint8_t)((((uint8_t *)&gm_l65))[64] != 0);
                                    if (t151) {
                                        goto gm_lb17;
                                    }
                                    gm_l64 = ((uint8_t)0);
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    gm_l64 = ((uint8_t)1);
                                    goto gm_lb16;
                                }
gm_lb18:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 503, 12);
                            }
gm_lb16:;
                            uint8_t t152 = gm_l64;
                            if (t152) {
                                void * t153 = (void *)((uint8_t *)&F.l12);
                                gm_b16_8 t154 = gm_l17;
                                gm_b0_1 t155 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t153, t154);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 502, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t156 = gm_l16;
                uint64_t r157; bool o158 = __builtin_add_overflow(t156, ((uint64_t)1ULL), &r157);
                uint64_t t159 = r157;
                gm_l16 = t159;
            }
        }
gm_lb11:;
        uint64_t t160 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
        uint8_t t161 = (t160 > ((uint64_t)1ULL));
        if (t161) {
            uint64_t t162 = gm_l3;
            gm_b16_8 t163 = gm_l1;
            void * t164 = GM_LD(void *, ((uint8_t *)&F.l12));
            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t165, gm_srcg0ns322676oc, 506, 105);
            gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)t164) + (uintptr_t)((uint64_t)0ULL) * 16));
            void * t167 = GM_LD(void *, ((uint8_t *)&F.l12));
            uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&F.l12) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t168)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t168, gm_srcg0ns322676oc, 506, 117);
            gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)t167) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_tfeab279c16rr t170;
            GM_ST(gm_b16_8, ((uint8_t *)&t170 + 0), t163);
            GM_ST(gm_b16_8, ((uint8_t *)&t170 + 16), t166);
            GM_ST(gm_b16_8, ((uint8_t *)&t170 + 32), t169);
            gm_b16_8 t171 = gm_f_format_aome4un((void *)NULL, cx, NULL, &t170);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
            gm_tf1bjg81u0glv t173;
            gm_f_mfail_uqq7o7g((void *)&t173, t162, t172);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t173);
            goto gm_fdone;
        }
    }
    {
        {
            {
                {
                    gm_b16_8 t174 = gm_l0;
                    gm_b16_8 t175 = gm_l4;
                    gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                    gm_b16_8 t177;
                    GM_ST(void *, (uint8_t *)&t177, (void *)(gm_sa2h9vonan0ma));
                    GM_ST(uintptr_t, (uint8_t *)&t177 + 8, (uintptr_t)(3));
                    gm_b16_8 t178 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l66, (void *)NULL, cx, NULL, t174, t176, t177, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t179 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                if (t179) {
                } else {
                    gm_tf1bjg81u0glv t180 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l66) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t180);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l67), (((uint8_t *)&gm_l66) + 8), 24);
                }
                uint8_t t181 = (uint8_t)((((uint8_t *)&gm_l67))[16] != 0);
                if (!t181) {
                    goto gm_lb20;
                }
                gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l67));
                gm_l18 = t182;
                {
                    gm_b16_8 t183;
                    GM_ST(void *, (uint8_t *)&t183, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(7));
                    gm_b16_8 t184;
                    GM_ST(void *, (uint8_t *)&t184, (void *)(gm_s420tm9ua7ggg));
                    GM_ST(uintptr_t, (uint8_t *)&t184 + 8, (uintptr_t)(3));
                    gm_b16_8 t185;
                    GM_ST(void *, (uint8_t *)&t185, (void *)(gm_s0jho24omhfui));
                    GM_ST(uintptr_t, (uint8_t *)&t185 + 8, (uintptr_t)(6));
                    gm_b16_8 t186;
                    GM_ST(void *, (uint8_t *)&t186, (void *)(gm_sf9ilivr4c86m));
                    GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(3));
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 0), t183);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 16), t184);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 32), t185);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l19 + 48), t186);
                }
                {
                    gm_b16_8 t187 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                    gm_b16_8 t188 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 16));
                    gm_b16_8 t189 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 32));
                    gm_b16_8 t190 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 48));
                    gm_tdmi4fk9nhqa7 t191;
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 0), t187);
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 16), t188);
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 32), t189);
                    GM_ST(gm_b16_8, ((uint8_t *)&t191 + 48), t190);
                    F.l20 = t191;
                }
                void * t192 = (void *)((uint8_t *)&F.l20);
                uint64_t t193 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t194;
                GM_ST(void *, (uint8_t *)&t194, (void *)(((uint8_t *)t192 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(t193));
                gm_l21 = t194;
                gm_l22 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t195 = gm_l22;
                        uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        uint8_t t197 = (t195 < t196);
                        if (!t197) {
                            goto gm_lb21;
                        }
                        {
                            void * t198 = GM_LD(void *, ((uint8_t *)&gm_l21));
                            uint64_t t199 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                            uint64_t t200 = gm_l22;
                            {
                                {
                                    gm_b16_8 t201 = GM_LD(gm_b16_8, (((uint8_t *)t198) + (uintptr_t)t200 * 16));
                                    gm_l23 = t201;
                                    gm_b16_8 t202 = gm_l4;
                                    gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&t202));
                                    gm_b16_8 t204 = gm_l23;
                                    gm_f_find_2uh93hs((void *)&gm_l69, t203, t204);
                                    {
                                        {
                                            uint8_t t205 = (uint8_t)((((uint8_t *)&gm_l69))[64] != 0);
                                            if (t205) {
                                                goto gm_lb27;
                                            }
                                            gm_l68 = ((uint8_t)0);
                                            goto gm_lb26;
                                        }
gm_lb27:;
                                        {
                                            gm_l68 = ((uint8_t)1);
                                            goto gm_lb26;
                                        }
gm_lb28:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 510, 16);
                                    }
gm_lb26:;
                                    uint8_t t206 = gm_l68;
                                    if (t206) {
                                        uint64_t t207 = gm_l3;
                                        gm_b16_8 t208 = gm_l23;
                                        gm_b16_8 t209 = gm_l1;
                                        gm_t6j6smj7qoctu t210;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t208);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 16), t209);
                                        gm_b16_8 t211 = gm_f_format_64tgs30((void *)NULL, cx, NULL, &t210);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
                                        gm_tf1bjg81u0glv t213;
                                        gm_f_mfail_uqq7o7g((void *)&t213, t207, t212);
                                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t213);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb24;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 509, 9);
                            }
gm_lb24:;
                        }
gm_lb23:;
                        uint64_t t214 = gm_l22;
                        uint64_t r215; bool o216 = __builtin_add_overflow(t214, ((uint64_t)1ULL), &r215);
                        uint64_t t217 = r215;
                        gm_l22 = t217;
                    }
                }
gm_lb21:;
                gm_b16_8 t218 = gm_l18;
                gm_b16_8 t219 = gm_f_trim_ascii_c9j36d1(t218);
                gm_l70 = t219;
                uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                uint8_t t221 = ((t220 == ((uint64_t)0ULL)));
                if (t221) {
                    uint64_t t222 = gm_l3;
                    gm_b16_8 t223 = gm_l1;
                    gm_tnpifv20irnph t224;
                    GM_ST(gm_b16_8, ((uint8_t *)&t224 + 0), t223);
                    gm_b16_8 t225 = gm_f_format_97etovl((void *)NULL, cx, NULL, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t226 = GM_LD(gm_b16_8, ((uint8_t *)&t225));
                    gm_tf1bjg81u0glv t227;
                    gm_f_mfail_uqq7o7g((void *)&t227, t222, t226);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t227);
                    goto gm_fdone;
                }
                gm_b16_8 t228 = gm_l18;
                gm_b16_8 t229 = gm_f_trim_ascii_c9j36d1(t228);
                gm_l24 = t229;
                {
                    {
                        {
                            gm_b16_8 t230 = gm_l24;
                            gm_f_url_problem_38kdh3a((void *)&gm_l71, (void *)NULL, cx, NULL, t230);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t231 = (uint8_t)((((uint8_t *)&gm_l71))[16] != 0);
                        if (!t231) {
                            goto gm_lb30;
                        }
                        gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l71));
                        gm_l25 = t232;
                        {
                            uint64_t t233 = gm_l3;
                            gm_b16_8 t234 = gm_l1;
                            gm_b16_8 t235 = gm_l25;
                            gm_t6j6smj7qoctu t236;
                            GM_ST(gm_b16_8, ((uint8_t *)&t236 + 0), t234);
                            GM_ST(gm_b16_8, ((uint8_t *)&t236 + 16), t235);
                            gm_b16_8 t237 = gm_f_format_qjfu8g6((void *)NULL, cx, NULL, &t236);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                            gm_tf1bjg81u0glv t239;
                            gm_f_mfail_uqq7o7g((void *)&t239, t233, t238);
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t239);
                            goto gm_fdone;
                        }
                    }
gm_lb30:;
                }
gm_lb29:;
                {
                    memset(&gm_l26, 0, sizeof gm_l26);
                }
                {
                    {
                        {
                            gm_b16_8 t240 = gm_l0;
                            gm_b16_8 t241 = gm_l4;
                            gm_b16_8 t242 = GM_LD(gm_b16_8, ((uint8_t *)&t241));
                            gm_b16_8 t243;
                            GM_ST(void *, (uint8_t *)&t243, (void *)(gm_sd1smnnii4cig));
                            GM_ST(uintptr_t, (uint8_t *)&t243 + 8, (uintptr_t)(6));
                            gm_b16_8 t244 = gm_l1;
                            gm_f_dep_string_mmgrsgi((void *)&gm_l72, (void *)NULL, cx, NULL, t240, t242, t243, t244);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t245 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                        if (t245) {
                        } else {
                            gm_tf1bjg81u0glv t246 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l72) + 8));
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t246);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l73), (((uint8_t *)&gm_l72) + 8), 24);
                        }
                        uint8_t t247 = (uint8_t)((((uint8_t *)&gm_l73))[16] != 0);
                        if (!t247) {
                            goto gm_lb32;
                        }
                        gm_b16_8 t248 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l73));
                        gm_l27 = t248;
                        gm_b16_8 t249 = gm_l27;
                        gm_b16_8 t250 = gm_f_trim_ascii_c9j36d1(t249);
                        gm_l28 = t250;
                        {
                            gm_b16_8 t251 = gm_l28;
                            gm_b16_8 t252;
                            GM_ST(void *, (uint8_t *)&t252, (void *)(gm_son0j0k0t10ro));
                            GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(7));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l75, t251, t252);
                        }
                        uint8_t t253 = (uint8_t)((((uint8_t *)&gm_l75))[16] != 0);
                        if (t253) {
                            gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l75));
                            gm_l74 = t254;
                        } else {
                            gm_b16_8 t255 = gm_l28;
                            gm_l74 = t255;
                        }
                        gm_b16_8 t256 = gm_l74;
                        gm_l28 = t256;
                        gm_b16_8 t257 = gm_l28;
                        gm_b16_8 t258 = gm_f_lower_ascii_uggh3ca((void *)NULL, cx, NULL, t257);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t258;
                        uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        uint8_t t260 = ((t259 == ((uint64_t)64ULL)));
                        gm_l30 = t260;
                        gm_b16_8 t261 = gm_l29;
                        gm_l31 = t261;
                        gm_l32 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t262 = gm_l32;
                                uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                uint8_t t264 = (t262 < t263);
                                if (!t264) {
                                    goto gm_lb33;
                                }
                                {
                                    void * t265 = GM_LD(void *, ((uint8_t *)&gm_l31));
                                    uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                    uint64_t t267 = gm_l32;
                                    {
                                        {
                                            uint8_t t268 = GM_LD(uint8_t, (((uint8_t *)t265) + (uintptr_t)t267 * 1));
                                            gm_l33 = t268;
                                            uint8_t t269 = gm_l33;
                                            uint8_t t270 = gm_f_is_hex_digit_q8s6utq(t269);
                                            uint8_t t271 = (uint8_t)!t270;
                                            if (t271) {
                                                gm_l30 = ((uint8_t)0);
                                            }
                                            goto gm_lb36;
                                        }
gm_lb37:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 523, 13);
                                    }
gm_lb36:;
                                }
gm_lb35:;
                                uint64_t t272 = gm_l32;
                                uint64_t r273; bool o274 = __builtin_add_overflow(t272, ((uint64_t)1ULL), &r273);
                                uint64_t t275 = r273;
                                gm_l32 = t275;
                            }
                        }
gm_lb33:;
                        uint8_t t276 = gm_l30;
                        uint8_t t277 = (uint8_t)!t276;
                        if (t277) {
                            gm_b16_8 t278 = gm_l0;
                            gm_b16_8 t279 = gm_l4;
                            gm_b16_8 t280 = GM_LD(gm_b16_8, ((uint8_t *)&t279));
                            gm_b16_8 t281;
                            GM_ST(void *, (uint8_t *)&t281, (void *)(gm_sd1smnnii4cig));
                            GM_ST(uintptr_t, (uint8_t *)&t281 + 8, (uintptr_t)(6));
                            gm_f_find_2uh93hs((void *)&gm_l76, t280, t281);
                            uint8_t t282 = (uint8_t)((((uint8_t *)&gm_l76))[64] != 0);
                            if (!t282) gm_trap("unwrap of null", gm_srcg0ns322676oc, 527, 45);
                            uint64_t t283 = gm_f_line_of_c75gu2o(t278, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&gm_l76)));
                            gm_b16_8 t284 = gm_l1;
                            gm_tnpifv20irnph t285;
                            GM_ST(gm_b16_8, ((uint8_t *)&t285 + 0), t284);
                            gm_b16_8 t286 = gm_f_format_nll5o74((void *)NULL, cx, NULL, t285);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&t286));
                            gm_tf1bjg81u0glv t288;
                            gm_f_mfail_uqq7o7g((void *)&t288, t283, t287);
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t288);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t289 = gm_l29;
                            GM_ST(uint8_t, (uint8_t *)&gm_l26 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l26 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l26 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l26), t289);
                            ((uint8_t *)&gm_l26)[16] = 1;
                        }
                        goto gm_lb31;
                    }
gm_lb32:;
                }
gm_lb31:;
                {
                    gm_b16_8 t290 = gm_l0;
                    gm_b16_8 t291 = gm_l4;
                    gm_b16_8 t292 = GM_LD(gm_b16_8, ((uint8_t *)&t291));
                    gm_b16_8 t293;
                    GM_ST(void *, (uint8_t *)&t293, (void *)(gm_sfvspsnv23gbt));
                    GM_ST(uintptr_t, (uint8_t *)&t293 + 8, (uintptr_t)(6));
                    gm_b16_8 t294 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l77, (void *)NULL, cx, NULL, t290, t292, t293, t294);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t295 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
                if (t295) {
                } else {
                    gm_tf1bjg81u0glv t296 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l77) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t296);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l34), (((uint8_t *)&gm_l77) + 8), 24);
                }
                {
                    gm_b16_8 t297 = gm_l1;
                    uint64_t t298 = gm_l3;
                    gm_th2lqbo77pvsc t299 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                    gm_f_check_subdir_2uljb06((void *)&gm_l78, (void *)NULL, cx, NULL, t297, &t299, t298);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t300 = (uint8_t)!((((uint8_t *)&gm_l78))[0] != 0);
                if (t300) {
                } else {
                    gm_tf1bjg81u0glv t301 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l78) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t301);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t302 = gm_l24;
                    gm_th2lqbo77pvsc t303 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l26));
                    gm_th2lqbo77pvsc t304 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                    gm_tt008mgut8glb t305;
                    GM_ST(gm_b16_8, ((uint8_t *)&t305 + 0), t302);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t305 + 16), t303);
                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t305 + 40), t304);
                    gm_tnlfbo6r4vlhg t306;
                    GM_ST(uint8_t, (uint8_t *)&t306 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t306 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t306 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t306 + 72, 0);
                    GM_ST(uint64_t, (uint8_t *)&t306 + 80, 0);
                    GM_ST(uint64_t, (uint8_t *)&t306 + 88, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_tt008mgut8glb, ((uint8_t *)&t306 + 8), t305);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
                    GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t306);
                    goto gm_fdone;
                }
            }
gm_lb20:;
        }
gm_lb19:;
    }
    {
        gm_b16_8 t307 = gm_l4;
        gm_b16_8 t308 = GM_LD(gm_b16_8, ((uint8_t *)&t307));
        gm_b16_8 t309;
        GM_ST(void *, (uint8_t *)&t309, (void *)(gm_sd1smnnii4cig));
        GM_ST(uintptr_t, (uint8_t *)&t309 + 8, (uintptr_t)(6));
        gm_f_find_2uh93hs((void *)&gm_l80, t308, t309);
        {
            {
                uint8_t t310 = (uint8_t)((((uint8_t *)&gm_l80))[64] != 0);
                if (t310) {
                    goto gm_lb39;
                }
                gm_l79 = ((uint8_t)0);
                goto gm_lb38;
            }
gm_lb39:;
            {
                gm_l79 = ((uint8_t)1);
                goto gm_lb38;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 535, 8);
        }
gm_lb38:;
        uint8_t t311 = gm_l79;
        if (t311) {
            uint64_t t312 = gm_l3;
            gm_b16_8 t313 = gm_l1;
            gm_tnpifv20irnph t314;
            GM_ST(gm_b16_8, ((uint8_t *)&t314 + 0), t313);
            gm_b16_8 t315 = gm_f_format_p8qi5m3((void *)NULL, cx, NULL, t314);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&t315));
            gm_tf1bjg81u0glv t317;
            gm_f_mfail_uqq7o7g((void *)&t317, t312, t316);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t317);
            goto gm_fdone;
        }
        gm_b16_8 t318 = gm_l0;
        gm_b16_8 t319 = gm_l4;
        gm_b16_8 t320 = GM_LD(gm_b16_8, ((uint8_t *)&t319));
        gm_b16_8 t321;
        GM_ST(void *, (uint8_t *)&t321, (void *)(gm_smimi08sfrg0n));
        GM_ST(uintptr_t, (uint8_t *)&t321 + 8, (uintptr_t)(4));
        gm_b16_8 t322 = gm_l1;
        gm_f_dep_string_mmgrsgi((void *)&gm_l81, (void *)NULL, cx, NULL, t318, t320, t321, t322);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t323 = (uint8_t)!((((uint8_t *)&gm_l81))[0] != 0);
        if (t323) {
        } else {
            gm_tf1bjg81u0glv t324 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l81) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t324);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l35), (((uint8_t *)&gm_l81) + 8), 24);
        gm_b16_8 t325 = gm_l0;
        gm_b16_8 t326 = gm_l4;
        gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&t326));
        gm_b16_8 t328;
        GM_ST(void *, (uint8_t *)&t328, (void *)(gm_s0k6ioi39f878));
        GM_ST(uintptr_t, (uint8_t *)&t328 + 8, (uintptr_t)(3));
        gm_b16_8 t329 = gm_l1;
        gm_f_dep_string_mmgrsgi((void *)&gm_l82, (void *)NULL, cx, NULL, t325, t327, t328, t329);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t330 = (uint8_t)!((((uint8_t *)&gm_l82))[0] != 0);
        if (t330) {
        } else {
            gm_tf1bjg81u0glv t331 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l82) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t331);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l36), (((uint8_t *)&gm_l82) + 8), 24);
        {
            {
                {
                    {
                        uint8_t t332 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
                        if (t332) {
                            goto gm_lb44;
                        }
                        gm_l83 = ((uint8_t)1);
                        goto gm_lb43;
                    }
gm_lb44:;
                    {
                        gm_l83 = ((uint8_t)0);
                        goto gm_lb43;
                    }
gm_lb45:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 538, 8);
                }
gm_lb43:;
                uint8_t t333 = gm_l83;
                if (!t333) {
                    goto gm_lb42;
                }
                {
                    {
                        uint8_t t334 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                        if (t334) {
                            goto gm_lb47;
                        }
                        gm_l84 = ((uint8_t)1);
                        goto gm_lb46;
                    }
gm_lb47:;
                    {
                        gm_l84 = ((uint8_t)0);
                        goto gm_lb46;
                    }
gm_lb48:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 538, 25);
                }
gm_lb46:;
                uint8_t t335 = gm_l84;
                if (!t335) {
                    goto gm_lb42;
                }
                {
                    uint64_t t336 = gm_l3;
                    gm_b16_8 t337 = gm_l1;
                    gm_tnpifv20irnph t338;
                    GM_ST(gm_b16_8, ((uint8_t *)&t338 + 0), t337);
                    gm_b16_8 t339 = gm_f_format_5bo63p7((void *)NULL, cx, NULL, t338);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t340 = GM_LD(gm_b16_8, ((uint8_t *)&t339));
                    gm_tf1bjg81u0glv t341;
                    gm_f_mfail_uqq7o7g((void *)&t341, t336, t340);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t341);
                    goto gm_fdone;
                }
            }
gm_lb42:;
        }
gm_lb41:;
    }
    {
        {
            {
                uint8_t t342 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
                if (!t342) {
                    goto gm_lb50;
                }
                gm_b16_8 t343 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l35));
                gm_l37 = t343;
                {
                    gm_b16_8 t344;
                    GM_ST(void *, (uint8_t *)&t344, (void *)(gm_s420tm9ua7ggg));
                    GM_ST(uintptr_t, (uint8_t *)&t344 + 8, (uintptr_t)(3));
                    gm_b16_8 t345;
                    GM_ST(void *, (uint8_t *)&t345, (void *)(gm_s0jho24omhfui));
                    GM_ST(uintptr_t, (uint8_t *)&t345 + 8, (uintptr_t)(6));
                    gm_b16_8 t346;
                    GM_ST(void *, (uint8_t *)&t346, (void *)(gm_sf9ilivr4c86m));
                    GM_ST(uintptr_t, (uint8_t *)&t346 + 8, (uintptr_t)(3));
                    gm_b16_8 t347;
                    GM_ST(void *, (uint8_t *)&t347, (void *)(gm_sfvspsnv23gbt));
                    GM_ST(uintptr_t, (uint8_t *)&t347 + 8, (uintptr_t)(6));
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 0), t344);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 16), t345);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 32), t346);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l38 + 48), t347);
                }
                {
                    gm_b16_8 t348 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                    gm_b16_8 t349 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 16));
                    gm_b16_8 t350 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 32));
                    gm_b16_8 t351 = GM_LD(gm_b16_8, (((uint8_t *)&F.l38) + 48));
                    gm_tdmi4fk9nhqa7 t352;
                    GM_ST(gm_b16_8, ((uint8_t *)&t352 + 0), t348);
                    GM_ST(gm_b16_8, ((uint8_t *)&t352 + 16), t349);
                    GM_ST(gm_b16_8, ((uint8_t *)&t352 + 32), t350);
                    GM_ST(gm_b16_8, ((uint8_t *)&t352 + 48), t351);
                    F.l39 = t352;
                }
                void * t353 = (void *)((uint8_t *)&F.l39);
                uint64_t t354 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t355;
                GM_ST(void *, (uint8_t *)&t355, (void *)(((uint8_t *)t353 + (uintptr_t)((uint64_t)0ULL) * 16)));
                GM_ST(uintptr_t, (uint8_t *)&t355 + 8, (uintptr_t)(t354));
                gm_l40 = t355;
                gm_l41 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t356 = gm_l41;
                        uint64_t t357 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        uint8_t t358 = (t356 < t357);
                        if (!t358) {
                            goto gm_lb51;
                        }
                        {
                            void * t359 = GM_LD(void *, ((uint8_t *)&gm_l40));
                            uint64_t t360 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                            uint64_t t361 = gm_l41;
                            {
                                {
                                    gm_b16_8 t362 = GM_LD(gm_b16_8, (((uint8_t *)t359) + (uintptr_t)t361 * 16));
                                    gm_l42 = t362;
                                    gm_b16_8 t363 = gm_l4;
                                    gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&t363));
                                    gm_b16_8 t365 = gm_l42;
                                    gm_f_find_2uh93hs((void *)&gm_l86, t364, t365);
                                    {
                                        {
                                            uint8_t t366 = (uint8_t)((((uint8_t *)&gm_l86))[64] != 0);
                                            if (t366) {
                                                goto gm_lb57;
                                            }
                                            gm_l85 = ((uint8_t)0);
                                            goto gm_lb56;
                                        }
gm_lb57:;
                                        {
                                            gm_l85 = ((uint8_t)1);
                                            goto gm_lb56;
                                        }
gm_lb58:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 543, 16);
                                    }
gm_lb56:;
                                    uint8_t t367 = gm_l85;
                                    if (t367) {
                                        uint64_t t368 = gm_l3;
                                        gm_b16_8 t369 = gm_l42;
                                        gm_b16_8 t370 = gm_l1;
                                        gm_t6j6smj7qoctu t371;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t371 + 0), t369);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t371 + 16), t370);
                                        gm_b16_8 t372 = gm_f_format_64tgs30((void *)NULL, cx, NULL, &t371);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)&t372));
                                        gm_tf1bjg81u0glv t374;
                                        gm_f_mfail_uqq7o7g((void *)&t374, t368, t373);
                                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t374);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb54;
                                }
gm_lb55:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 542, 9);
                            }
gm_lb54:;
                        }
gm_lb53:;
                        uint64_t t375 = gm_l41;
                        uint64_t r376; bool o377 = __builtin_add_overflow(t375, ((uint64_t)1ULL), &r376);
                        uint64_t t378 = r376;
                        gm_l41 = t378;
                    }
                }
gm_lb51:;
                {
                    gm_b16_8 t379 = gm_l0;
                    gm_b16_8 t380 = gm_l4;
                    gm_b16_8 t381 = GM_LD(gm_b16_8, ((uint8_t *)&t380));
                    gm_b16_8 t382;
                    GM_ST(void *, (uint8_t *)&t382, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t382 + 8, (uintptr_t)(7));
                    gm_b16_8 t383 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l87, (void *)NULL, cx, NULL, t379, t381, t382, t383);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t384 = (uint8_t)!((((uint8_t *)&gm_l87))[0] != 0);
                if (t384) {
                } else {
                    gm_tf1bjg81u0glv t385 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l87) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t385);
                    goto gm_fdone;
                }
                {
                }
                uint64_t t386 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                uint8_t t387 = ((t386 == ((uint64_t)0ULL)));
                if (t387) {
                    uint64_t t388 = gm_l3;
                    gm_b16_8 t389 = gm_l1;
                    gm_tnpifv20irnph t390;
                    GM_ST(gm_b16_8, ((uint8_t *)&t390 + 0), t389);
                    gm_b16_8 t391 = gm_f_format_dd3t0vb((void *)NULL, cx, NULL, t390);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t392 = GM_LD(gm_b16_8, ((uint8_t *)&t391));
                    gm_tf1bjg81u0glv t393;
                    gm_f_mfail_uqq7o7g((void *)&t393, t388, t392);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t393);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t394 = gm_l37;
                    gm_tnlfbo6r4vlhg t395;
                    memset(&t395, 0, sizeof t395);
                    GM_ST(uint8_t, ((uint8_t *)&t395 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t395 + 8), t394);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
                    GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t395);
                    goto gm_fdone;
                }
            }
gm_lb50:;
        }
gm_lb49:;
    }
    {
        uint8_t t396 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
        if (!t396) gm_trap("unwrap of null", gm_srcg0ns322676oc, 550, 12);
        gm_b16_8 t397 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
        gm_l43 = t397;
        gm_b16_8 t398 = gm_l43;
        gm_b16_8 t399 = gm_f_normalize_url_faghdja(t398);
        gm_l88 = t399;
        uint64_t t400 = GM_LD(uint64_t, (((uint8_t *)&gm_l88) + 8));
        uint8_t t401 = ((t400 == ((uint64_t)0ULL)));
        if (t401) {
            uint64_t t402 = gm_l3;
            gm_b16_8 t403 = gm_l1;
            gm_tnpifv20irnph t404;
            GM_ST(gm_b16_8, ((uint8_t *)&t404 + 0), t403);
            gm_b16_8 t405 = gm_f_format_fn68qf0((void *)NULL, cx, NULL, t404);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t406 = GM_LD(gm_b16_8, ((uint8_t *)&t405));
            gm_tf1bjg81u0glv t407;
            gm_f_mfail_uqq7o7g((void *)&t407, t402, t406);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t407);
            goto gm_fdone;
        }
        {
            {
                {
                    gm_b16_8 t408 = gm_l43;
                    gm_b16_8 t409 = gm_f_trim_ascii_c9j36d1(t408);
                    gm_f_url_problem_38kdh3a((void *)&gm_l89, (void *)NULL, cx, NULL, t409);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t410 = (uint8_t)((((uint8_t *)&gm_l89))[16] != 0);
                if (!t410) {
                    goto gm_lb60;
                }
                gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l89));
                gm_l44 = t411;
                {
                    uint64_t t412 = gm_l3;
                    gm_b16_8 t413 = gm_l1;
                    gm_b16_8 t414 = gm_l44;
                    gm_t6j6smj7qoctu t415;
                    GM_ST(gm_b16_8, ((uint8_t *)&t415 + 0), t413);
                    GM_ST(gm_b16_8, ((uint8_t *)&t415 + 16), t414);
                    gm_b16_8 t416 = gm_f_format_7sbr40s((void *)NULL, cx, NULL, &t415);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t417 = GM_LD(gm_b16_8, ((uint8_t *)&t416));
                    gm_tf1bjg81u0glv t418;
                    gm_f_mfail_uqq7o7g((void *)&t418, t412, t417);
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t418);
                    goto gm_fdone;
                }
            }
gm_lb60:;
        }
gm_lb59:;
        gm_trqfvmjtt4sij t419;
        gm_f_list_epvducg((void *)&t419, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l45 = t419;
        gm_b16_8 t420;
        GM_ST(void *, (uint8_t *)&t420, (void *)(gm_sla3alt5340mf));
        GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(7));
        gm_b16_8 t421;
        GM_ST(void *, (uint8_t *)&t421, (void *)(gm_s420tm9ua7ggg));
        GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(3));
        gm_b16_8 t422;
        GM_ST(void *, (uint8_t *)&t422, (void *)(gm_s0jho24omhfui));
        GM_ST(uintptr_t, (uint8_t *)&t422 + 8, (uintptr_t)(6));
        gm_b16_8 t423;
        GM_ST(void *, (uint8_t *)&t423, (void *)(gm_sf9ilivr4c86m));
        GM_ST(uintptr_t, (uint8_t *)&t423 + 8, (uintptr_t)(3));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 0), t420);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 16), t421);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 32), t422);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l46 + 48), t423);
        gm_b16_8 t424 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
        gm_b16_8 t425 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 16));
        gm_b16_8 t426 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 32));
        gm_b16_8 t427 = GM_LD(gm_b16_8, (((uint8_t *)&F.l46) + 48));
        gm_tdmi4fk9nhqa7 t428;
        GM_ST(gm_b16_8, ((uint8_t *)&t428 + 0), t424);
        GM_ST(gm_b16_8, ((uint8_t *)&t428 + 16), t425);
        GM_ST(gm_b16_8, ((uint8_t *)&t428 + 32), t426);
        GM_ST(gm_b16_8, ((uint8_t *)&t428 + 48), t427);
        F.l47 = t428;
        void * t429 = (void *)((uint8_t *)&F.l47);
        uint64_t t430 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t431;
        GM_ST(void *, (uint8_t *)&t431, (void *)(((uint8_t *)t429 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t431 + 8, (uintptr_t)(t430));
        gm_l48 = t431;
        gm_l49 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t432 = gm_l49;
                uint64_t t433 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                uint8_t t434 = (t432 < t433);
                if (!t434) {
                    goto gm_lb61;
                }
                {
                    void * t435 = GM_LD(void *, ((uint8_t *)&gm_l48));
                    uint64_t t436 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                    uint64_t t437 = gm_l49;
                    {
                        {
                            gm_b16_8 t438 = GM_LD(gm_b16_8, (((uint8_t *)t435) + (uintptr_t)t437 * 16));
                            gm_l50 = t438;
                            gm_b16_8 t439 = gm_l4;
                            gm_b16_8 t440 = GM_LD(gm_b16_8, ((uint8_t *)&t439));
                            gm_b16_8 t441 = gm_l50;
                            gm_f_find_2uh93hs((void *)&gm_l91, t440, t441);
                            {
                                {
                                    uint8_t t442 = (uint8_t)((((uint8_t *)&gm_l91))[64] != 0);
                                    if (t442) {
                                        goto gm_lb67;
                                    }
                                    gm_l90 = ((uint8_t)0);
                                    goto gm_lb66;
                                }
gm_lb67:;
                                {
                                    gm_l90 = ((uint8_t)1);
                                    goto gm_lb66;
                                }
gm_lb68:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 557, 12);
                            }
gm_lb66:;
                            uint8_t t443 = gm_l90;
                            if (t443) {
                                void * t444 = (void *)((uint8_t *)&F.l45);
                                gm_b16_8 t445 = gm_l50;
                                gm_b0_1 t446 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t444, t445);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 556, 5);
                    }
gm_lb64:;
                }
gm_lb63:;
                uint64_t t447 = gm_l49;
                uint64_t r448; bool o449 = __builtin_add_overflow(t447, ((uint64_t)1ULL), &r448);
                uint64_t t450 = r448;
                gm_l49 = t450;
            }
        }
gm_lb61:;
    }
    {
        uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
        uint8_t t452 = (t451 > ((uint64_t)1ULL));
        if (t452) {
            uint64_t t453 = gm_l3;
            gm_b16_8 t454 = gm_l1;
            void * t455 = GM_LD(void *, ((uint8_t *)&F.l45));
            uint64_t t456 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t456)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t456, gm_srcg0ns322676oc, 563, 13);
            gm_b16_8 t457 = GM_LD(gm_b16_8, (((uint8_t *)t455) + (uintptr_t)((uint64_t)0ULL) * 16));
            void * t458 = GM_LD(void *, ((uint8_t *)&F.l45));
            uint64_t t459 = GM_LD(uint64_t, (((uint8_t *)&F.l45) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t459)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t459, gm_srcg0ns322676oc, 564, 13);
            gm_b16_8 t460 = GM_LD(gm_b16_8, (((uint8_t *)t458) + (uintptr_t)((uint64_t)1ULL) * 16));
            gm_tfeab279c16rr t461;
            GM_ST(gm_b16_8, ((uint8_t *)&t461 + 0), t454);
            GM_ST(gm_b16_8, ((uint8_t *)&t461 + 16), t457);
            GM_ST(gm_b16_8, ((uint8_t *)&t461 + 32), t460);
            gm_b16_8 t462 = gm_f_format_4af676s((void *)NULL, cx, NULL, &t461);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t463 = GM_LD(gm_b16_8, ((uint8_t *)&t462));
            gm_tf1bjg81u0glv t464;
            gm_f_mfail_uqq7o7g((void *)&t464, t453, t463);
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t464);
            goto gm_fdone;
        }
        memset(&F.l51, 0, sizeof F.l51);
        GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)0ULL));
        {
            {
                {
                    gm_b16_8 t465 = gm_l0;
                    gm_b16_8 t466 = gm_l4;
                    gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&t466));
                    gm_b16_8 t468;
                    GM_ST(void *, (uint8_t *)&t468, (void *)(gm_sla3alt5340mf));
                    GM_ST(uintptr_t, (uint8_t *)&t468 + 8, (uintptr_t)(7));
                    gm_b16_8 t469 = gm_l1;
                    gm_f_dep_string_mmgrsgi((void *)&gm_l92, (void *)NULL, cx, NULL, t465, t467, t468, t469);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t470 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                if (t470) {
                } else {
                    gm_tf1bjg81u0glv t471 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l92) + 8));
                    memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                    ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t471);
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l93), (((uint8_t *)&gm_l92) + 8), 24);
                }
                uint8_t t472 = (uint8_t)((((uint8_t *)&gm_l93))[16] != 0);
                if (!t472) {
                    goto gm_lb70;
                }
                gm_b16_8 t473 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l93));
                gm_l52 = t473;
                {
                    gm_b16_8 t474 = gm_l52;
                    gm_b16_8 t475 = gm_f_trim_ascii_c9j36d1(t474);
                    gm_f_parse_version_req_alipvfi((void *)&gm_l94, (void *)NULL, cx, NULL, t475);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t476 = (uint8_t)!((((uint8_t *)&gm_l94))[0] != 0);
                if (t476) {
                    memmove(((uint8_t *)&F.l54), (((uint8_t *)&gm_l94) + 8), 40);
                } else {
                    gm_b16_8 t477 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l94) + 8));
                    gm_l53 = t477;
                    {
                        gm_b16_8 t478 = gm_l0;
                        gm_b16_8 t479 = gm_l4;
                        gm_b16_8 t480 = GM_LD(gm_b16_8, ((uint8_t *)&t479));
                        gm_b16_8 t481;
                        GM_ST(void *, (uint8_t *)&t481, (void *)(gm_sla3alt5340mf));
                        GM_ST(uintptr_t, (uint8_t *)&t481 + 8, (uintptr_t)(7));
                        gm_f_find_2uh93hs((void *)&gm_l95, t480, t481);
                        uint8_t t482 = (uint8_t)((((uint8_t *)&gm_l95))[64] != 0);
                        if (!t482) gm_trap("unwrap of null", gm_srcg0ns322676oc, 570, 41);
                        uint64_t t483 = gm_f_line_of_c75gu2o(t478, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&gm_l95)));
                        gm_b16_8 t484 = gm_l52;
                        gm_b16_8 t485 = gm_l53;
                        gm_t6j6smj7qoctu t486;
                        GM_ST(gm_b16_8, ((uint8_t *)&t486 + 0), t484);
                        GM_ST(gm_b16_8, ((uint8_t *)&t486 + 16), t485);
                        gm_b16_8 t487 = gm_f_format_pah1p62((void *)NULL, cx, NULL, &t486);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t488 = GM_LD(gm_b16_8, ((uint8_t *)&t487));
                        gm_tf1bjg81u0glv t489;
                        gm_f_mfail_uqq7o7g((void *)&t489, t483, t488);
                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t489);
                        goto gm_fdone;
                    }
                }
                {
                    gm_tin97tt4ud0s1 t490 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l54));
                    GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&F.l51 + 8), t490);
                }
                goto gm_lb69;
            }
gm_lb70:;
            {
                {
                    {
                        gm_b16_8 t491 = gm_l0;
                        gm_b16_8 t492 = gm_l4;
                        gm_b16_8 t493 = GM_LD(gm_b16_8, ((uint8_t *)&t492));
                        gm_b16_8 t494;
                        GM_ST(void *, (uint8_t *)&t494, (void *)(gm_s420tm9ua7ggg));
                        GM_ST(uintptr_t, (uint8_t *)&t494 + 8, (uintptr_t)(3));
                        gm_b16_8 t495 = gm_l1;
                        gm_f_dep_string_mmgrsgi((void *)&gm_l96, (void *)NULL, cx, NULL, t491, t493, t494, t495);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t496 = (uint8_t)!((((uint8_t *)&gm_l96))[0] != 0);
                    if (t496) {
                    } else {
                        gm_tf1bjg81u0glv t497 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l96) + 8));
                        memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t497);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l97), (((uint8_t *)&gm_l96) + 8), 24);
                    }
                    uint8_t t498 = (uint8_t)((((uint8_t *)&gm_l97))[16] != 0);
                    if (!t498) {
                        goto gm_lb72;
                    }
                    gm_b16_8 t499 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l97));
                    gm_l55 = t499;
                    {
                        gm_b16_8 t500 = gm_l55;
                        GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t500);
                    }
                    goto gm_lb71;
                }
gm_lb72:;
                {
                    {
                        {
                            gm_b16_8 t501 = gm_l0;
                            gm_b16_8 t502 = gm_l4;
                            gm_b16_8 t503 = GM_LD(gm_b16_8, ((uint8_t *)&t502));
                            gm_b16_8 t504;
                            GM_ST(void *, (uint8_t *)&t504, (void *)(gm_s0jho24omhfui));
                            GM_ST(uintptr_t, (uint8_t *)&t504 + 8, (uintptr_t)(6));
                            gm_b16_8 t505 = gm_l1;
                            gm_f_dep_string_mmgrsgi((void *)&gm_l98, (void *)NULL, cx, NULL, t501, t503, t504, t505);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t506 = (uint8_t)!((((uint8_t *)&gm_l98))[0] != 0);
                        if (t506) {
                        } else {
                            gm_tf1bjg81u0glv t507 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l98) + 8));
                            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t507);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l99), (((uint8_t *)&gm_l98) + 8), 24);
                        }
                        uint8_t t508 = (uint8_t)((((uint8_t *)&gm_l99))[16] != 0);
                        if (!t508) {
                            goto gm_lb74;
                        }
                        gm_b16_8 t509 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l99));
                        gm_l56 = t509;
                        {
                            gm_b16_8 t510 = gm_l56;
                            GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t510);
                        }
                        goto gm_lb73;
                    }
gm_lb74:;
                    {
                        {
                            {
                                gm_b16_8 t511 = gm_l0;
                                gm_b16_8 t512 = gm_l4;
                                gm_b16_8 t513 = GM_LD(gm_b16_8, ((uint8_t *)&t512));
                                gm_b16_8 t514;
                                GM_ST(void *, (uint8_t *)&t514, (void *)(gm_sf9ilivr4c86m));
                                GM_ST(uintptr_t, (uint8_t *)&t514 + 8, (uintptr_t)(3));
                                gm_b16_8 t515 = gm_l1;
                                gm_f_dep_string_mmgrsgi((void *)&gm_l100, (void *)NULL, cx, NULL, t511, t513, t514, t515);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t516 = (uint8_t)!((((uint8_t *)&gm_l100))[0] != 0);
                            if (t516) {
                            } else {
                                gm_tf1bjg81u0glv t517 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l100) + 8));
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t517);
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l101), (((uint8_t *)&gm_l100) + 8), 24);
                            }
                            uint8_t t518 = (uint8_t)((((uint8_t *)&gm_l101))[16] != 0);
                            if (!t518) {
                                goto gm_lb76;
                            }
                            gm_b16_8 t519 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l101));
                            gm_l57 = t519;
                            uint64_t t520 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                            uint8_t t521 = (t520 > ((uint64_t)0ULL));
                            gm_l58 = t521;
                            gm_b16_8 t522 = gm_l57;
                            gm_l59 = t522;
                            gm_l60 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t523 = gm_l60;
                                    uint64_t t524 = GM_LD(uint64_t, (((uint8_t *)&gm_l59) + 8));
                                    uint8_t t525 = (t523 < t524);
                                    if (!t525) {
                                        goto gm_lb77;
                                    }
                                    {
                                        void * t526 = GM_LD(void *, ((uint8_t *)&gm_l59));
                                        uint64_t t527 = GM_LD(uint64_t, (((uint8_t *)&gm_l59) + 8));
                                        uint64_t t528 = gm_l60;
                                        {
                                            {
                                                uint8_t t529 = GM_LD(uint8_t, (((uint8_t *)t526) + (uintptr_t)t528 * 1));
                                                gm_l61 = t529;
                                                uint8_t t530 = gm_l61;
                                                uint8_t t531 = gm_f_is_hex_digit_q8s6utq(t530);
                                                uint8_t t532 = (uint8_t)!t531;
                                                if (t532) {
                                                    gm_l58 = ((uint8_t)0);
                                                }
                                                goto gm_lb80;
                                            }
gm_lb81:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 579, 9);
                                        }
gm_lb80:;
                                    }
gm_lb79:;
                                    uint64_t t533 = gm_l60;
                                    uint64_t r534; bool o535 = __builtin_add_overflow(t533, ((uint64_t)1ULL), &r534);
                                    uint64_t t536 = r534;
                                    gm_l60 = t536;
                                }
                            }
gm_lb77:;
                            uint8_t t537 = gm_l58;
                            uint8_t t538 = (uint8_t)!t537;
                            if (t538) {
                                uint64_t t539 = gm_l3;
                                gm_b16_8 t540 = gm_l1;
                                gm_tnpifv20irnph t541;
                                GM_ST(gm_b16_8, ((uint8_t *)&t541 + 0), t540);
                                gm_b16_8 t542 = gm_f_format_ll295o3((void *)NULL, cx, NULL, t541);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t543 = GM_LD(gm_b16_8, ((uint8_t *)&t542));
                                gm_tf1bjg81u0glv t544;
                                gm_f_mfail_uqq7o7g((void *)&t544, t539, t543);
                                memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
                                ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t544);
                                goto gm_fdone;
                            }
                            {
                                gm_b16_8 t545 = gm_l57;
                                gm_b16_8 t546 = gm_f_lower_ascii_uggh3ca((void *)NULL, cx, NULL, t545);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l51 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l51 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l51 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 24, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l51 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l51 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&F.l51 + 8), t546);
                            }
                            goto gm_lb75;
                        }
gm_lb76:;
                    }
gm_lb75:;
                }
gm_lb73:;
            }
gm_lb71:;
        }
gm_lb69:;
    }
    {
        gm_b16_8 t547 = gm_l0;
        gm_b16_8 t548 = gm_l4;
        gm_b16_8 t549 = GM_LD(gm_b16_8, ((uint8_t *)&t548));
        gm_b16_8 t550;
        GM_ST(void *, (uint8_t *)&t550, (void *)(gm_sfvspsnv23gbt));
        GM_ST(uintptr_t, (uint8_t *)&t550 + 8, (uintptr_t)(6));
        gm_b16_8 t551 = gm_l1;
        gm_f_dep_string_mmgrsgi((void *)&gm_l102, (void *)NULL, cx, NULL, t547, t549, t550, t551);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t552 = (uint8_t)!((((uint8_t *)&gm_l102))[0] != 0);
        if (t552) {
        } else {
            gm_tf1bjg81u0glv t553 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l102) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t553);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&gm_l62), (((uint8_t *)&gm_l102) + 8), 24);
        gm_b16_8 t554 = gm_l1;
        uint64_t t555 = gm_l3;
        gm_th2lqbo77pvsc t556 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l62));
        gm_f_check_subdir_2uljb06((void *)&gm_l103, (void *)NULL, cx, NULL, t554, &t556, t555);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t557 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
        if (t557) {
        } else {
            gm_tf1bjg81u0glv t558 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l103) + 8));
            memset(&(*(gm_tmn9qm2bp7f46 *)gm_out), 0, sizeof (*(gm_tmn9qm2bp7f46 *)gm_out));
            ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 1;
            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t558);
            goto gm_fdone;
        }
        gm_b16_8 t559 = gm_l43;
        gm_toq2f2q4opoa3 t560 = GM_LD(gm_toq2f2q4opoa3, ((uint8_t *)&F.l51));
        gm_th2lqbo77pvsc t561 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l62));
        gm_te5jk64pjl28k t562;
        GM_ST(gm_b16_8, ((uint8_t *)&t562 + 0), t559);
        GM_ST(gm_toq2f2q4opoa3, ((uint8_t *)&t562 + 16), t560);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t562 + 64), t561);
        gm_tnlfbo6r4vlhg t563;
        GM_ST(uint8_t, (uint8_t *)&t563 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t563 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t563 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t563 + 0), ((uint8_t)1ULL));
        GM_ST(gm_te5jk64pjl28k, ((uint8_t *)&t563 + 8), t562);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out))[0] = 0;
        GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&(*(gm_tmn9qm2bp7f46 *)gm_out) + 8), t563);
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
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_parse_manifest_b61s3ln F;
    gm_b16_8 gm_l0; /* text */
    gm_tbccvikg6b96e gm_l1; /* e */
    gm_b16_8 gm_l2; /* doc */
    gm_b16_8 gm_l5; /* t */
    gm_b16_8 gm_l7; /* n */
    gm_b16_8 gm_l8; /* problem */
    gm_b16_8 gm_l10; /* v */
    gm_b16_8 gm_l11; /* e */
    gm_b16_8 gm_l13; /* t */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l17; /* line */
    gm_b16_8 gm_l18; /* problem */
    gm_b16_8 gm_l21; /* t */
    gm_b16_8 gm_l23; /* t */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_b16_8 gm_l27; /* level */
    gm_b16_8 gm_l29; /* t */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint8_t gm_l33; /* ok */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint8_t gm_l36; /* c */
    uint8_t gm_l37; /* <tmp> */
    uint8_t gm_l38; /* <tmp> */
    uint8_t gm_l39; /* <tmp> */
    gm_b16_8 gm_l40; /* pt */
    GM_STACK_CHECK(&F, 6611u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t26btp89ipqmq gm_l42;
    gm_tc5kq8ijf8v7q gm_l43;
    gm_th2lqbo77pvsc gm_l44;
    gm_tc5kq8ijf8v7q gm_l45;
    gm_th2lqbo77pvsc gm_l46;
    gm_th2lqbo77pvsc gm_l47;
    gm_tc5kq8ijf8v7q gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tu1089hhijadf gm_l50;
    gm_tvtl3n8qta358 gm_l51;
    gm_tc5kq8ijf8v7q gm_l52;
    gm_th2lqbo77pvsc gm_l53;
    gm_th2lqbo77pvsc gm_l54;
    gm_tmn9qm2bp7f46 gm_l55;
    gm_tc5kq8ijf8v7q gm_l56;
    gm_th2lqbo77pvsc gm_l57;
    gm_tacj1cskem694 gm_l58;
    gm_tc5kq8ijf8v7q gm_l59;
    gm_th2lqbo77pvsc gm_l60;
    uint8_t gm_l61;
    gm_tf5srh4mp4b3i gm_l62;
    gm_th2lqbo77pvsc gm_l63;
    gm_tc5kq8ijf8v7q gm_l64;
    gm_th2lqbo77pvsc gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    uint8_t gm_l68;
    uint8_t gm_l69;
    uint8_t gm_l70;
    uint8_t gm_l71;
    gm_th2lqbo77pvsc gm_l72;
    gm_tacj1cskem694 gm_l73;
    {
        gm_b16_8 t45 = gm_l0;
        gm_f_parse_toml_gjtmf79((void *)&gm_l42, (void *)NULL, cx, NULL, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
        if (t46) {
            gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
            gm_l2 = t47;
        } else {
            {
                memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l42) + 8), 32);
            }
            {
                uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
                gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l1) + 16));
                gm_tf1bjg81u0glv t50;
                gm_f_mfail_uqq7o7g((void *)&t50, t48, t49);
                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t50);
                goto gm_fdone;
            }
        }
        gm_th2lqbo77pvsc t51;
        memset(&t51, 0, sizeof t51);
        gm_th2lqbo77pvsc t52;
        memset(&t52, 0, sizeof t52);
        gm_trqfvmjtt4sij t53;
        gm_f_list_7393u00((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ti0g3bmheuq9o t54 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)gm_cb60tlkkq8o));
        gm_trqfvmjtt4sij t55;
        gm_f_list_hs66gbq((void *)&t55, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t56;
        gm_f_list_7mv9vi7((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tm43kqe3e8b4a t57;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t57 + 0), t51);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t57 + 24), t52);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 48), t53);
        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&t57 + 88), t54);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 240), t55);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t57 + 280), t56);
        F.l3 = t57;
        {
            {
                {
                    gm_b16_8 t58 = gm_l2;
                    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                    gm_b16_8 t60;
                    GM_ST(void *, (uint8_t *)&t60, (void *)(gm_snqvo5bgc2fch));
                    GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(7));
                    gm_f_find_2uh93hs((void *)&gm_l43, t59, t60);
                }
                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l43))[64] != 0);
                if (!t61) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l43), 64);
                }
                {
                    gm_ts70rdvc2i1hf t62 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l4) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l44, &t62);
                }
                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l44))[16] != 0);
                if (t63) {
                    gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l44));
                    gm_l5 = t64;
                } else {
                    gm_b16_8 t65 = gm_l0;
                    uint64_t t66 = gm_f_line_of_c75gu2o(t65, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l4)));
                    gm_b16_8 t67;
                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sq3r7vbcbs4ll));
                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(25));
                    gm_tf1bjg81u0glv t68;
                    gm_f_mfail_uqq7o7g((void *)&t68, t66, t67);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t68);
                    goto gm_fdone;
                }
                {
                    {
                        {
                            gm_b16_8 t69 = gm_l5;
                            gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&t69));
                            gm_b16_8 t71;
                            GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sius9pki5u4e3));
                            GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(4));
                            gm_f_find_2uh93hs((void *)&gm_l45, t70, t71);
                        }
                        uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l45))[64] != 0);
                        if (!t72) {
                            goto gm_lb4;
                        }
                        {
                            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l45), 64);
                        }
                        {
                            gm_ts70rdvc2i1hf t73 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l6) + 16));
                            gm_f_as_string_ueek2kh((void *)&gm_l46, &t73);
                        }
                        uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l46))[16] != 0);
                        if (t74) {
                            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l46));
                            gm_l7 = t75;
                        } else {
                            gm_b16_8 t76 = gm_l0;
                            uint64_t t77 = gm_f_line_of_c75gu2o(t76, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                            gm_b16_8 t78;
                            GM_ST(void *, (uint8_t *)&t78, (void *)(gm_sob5t135sl7q9));
                            GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(33));
                            gm_tf1bjg81u0glv t79;
                            gm_f_mfail_uqq7o7g((void *)&t79, t77, t78);
                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t79);
                            goto gm_fdone;
                        }
                        {
                            {
                                {
                                    gm_b16_8 t80 = gm_l7;
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_snqvo5bgc2fch));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(7));
                                    gm_f_name_problem_6r4mp11((void *)&gm_l47, (void *)NULL, cx, NULL, t80, t81);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l47))[16] != 0);
                                if (!t82) {
                                    goto gm_lb6;
                                }
                                gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l47));
                                gm_l8 = t83;
                                {
                                    gm_b16_8 t84 = gm_l0;
                                    uint64_t t85 = gm_f_line_of_c75gu2o(t84, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l6)));
                                    gm_b16_8 t86 = gm_l8;
                                    gm_tf1bjg81u0glv t87;
                                    gm_f_mfail_uqq7o7g((void *)&t87, t85, t86);
                                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t87);
                                    goto gm_fdone;
                                }
                            }
gm_lb6:;
                        }
gm_lb5:;
                        {
                            gm_b16_8 t88 = gm_l7;
                            gm_th2lqbo77pvsc t89;
                            GM_ST(uint8_t, (uint8_t *)&t89 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t89 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t89 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t89), t88);
                            ((uint8_t *)&t89)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l3), t89);
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                }
gm_lb3:;
                {
                    {
                        {
                            gm_b16_8 t90 = gm_l5;
                            gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sla3alt5340mf));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(7));
                            gm_f_find_2uh93hs((void *)&gm_l48, t91, t92);
                        }
                        uint8_t t93 = (uint8_t)((((uint8_t *)&gm_l48))[64] != 0);
                        if (!t93) {
                            goto gm_lb8;
                        }
                        {
                            memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l48), 64);
                        }
                        {
                            gm_ts70rdvc2i1hf t94 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l9) + 16));
                            gm_f_as_string_ueek2kh((void *)&gm_l49, &t94);
                        }
                        uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l49))[16] != 0);
                        if (t95) {
                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l49));
                            gm_l10 = t96;
                        } else {
                            gm_b16_8 t97 = gm_l0;
                            uint64_t t98 = gm_f_line_of_c75gu2o(t97, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l9)));
                            gm_b16_8 t99;
                            GM_ST(void *, (uint8_t *)&t99, (void *)(gm_su0gvqh5vvvlj));
                            GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(36));
                            gm_tf1bjg81u0glv t100;
                            gm_f_mfail_uqq7o7g((void *)&t100, t98, t99);
                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t100);
                            goto gm_fdone;
                        }
                        {
                            gm_b16_8 t101 = gm_l10;
                            gm_f_parse_version_9a6ns50((void *)&gm_l51, (void *)NULL, cx, NULL, t101);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t102 = (uint8_t)!((((uint8_t *)&gm_l51))[0] != 0);
                        if (t102) {
                            memmove(((uint8_t *)&gm_l50), (((uint8_t *)&gm_l51) + 8), 56);
                        } else {
                            gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 8));
                            gm_l11 = t103;
                            {
                                gm_b16_8 t104 = gm_l0;
                                uint64_t t105 = gm_f_line_of_c75gu2o(t104, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l9)));
                                gm_b16_8 t106 = gm_l10;
                                gm_b16_8 t107 = gm_l11;
                                gm_t6j6smj7qoctu t108;
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t106);
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 16), t107);
                                gm_b16_8 t109 = gm_f_format_7duae7m((void *)NULL, cx, NULL, &t108);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                                gm_tf1bjg81u0glv t111;
                                gm_f_mfail_uqq7o7g((void *)&t111, t105, t110);
                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t111);
                                goto gm_fdone;
                            }
                        }
                        {
                        }
                        {
                            gm_b16_8 t112 = gm_l10;
                            gm_th2lqbo77pvsc t113;
                            GM_ST(uint8_t, (uint8_t *)&t113 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t113 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t113 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t113), t112);
                            ((uint8_t *)&t113)[16] = 1;
                            GM_ST(gm_th2lqbo77pvsc, (((uint8_t *)&F.l3) + 24), t113);
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    gm_b16_8 t114 = gm_l2;
                    gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&t114));
                    gm_b16_8 t116;
                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_skof48dte1s1o));
                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(12));
                    gm_f_find_2uh93hs((void *)&gm_l52, t115, t116);
                }
                uint8_t t117 = (uint8_t)((((uint8_t *)&gm_l52))[64] != 0);
                if (!t117) {
                    goto gm_lb10;
                }
                {
                    memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l52), 64);
                }
                {
                    gm_ts70rdvc2i1hf t118 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l12) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l53, &t118);
                }
                uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l53))[16] != 0);
                if (t119) {
                    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l53));
                    gm_l13 = t120;
                } else {
                    gm_b16_8 t121 = gm_l0;
                    uint64_t t122 = gm_f_line_of_c75gu2o(t121, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l12)));
                    gm_b16_8 t123;
                    GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sfag3nu74qn7r));
                    GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(30));
                    gm_tf1bjg81u0glv t124;
                    gm_f_mfail_uqq7o7g((void *)&t124, t122, t123);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t124);
                    goto gm_fdone;
                }
                gm_b16_8 t125 = gm_l13;
                gm_l14 = t125;
                gm_l15 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t126 = gm_l15;
                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint8_t t128 = (t126 < t127);
                        if (!t128) {
                            goto gm_lb11;
                        }
                        {
                            void * t129 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t131 = gm_l15;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l16), (((uint8_t *)t129) + (uintptr_t)t131 * 64), 64);
                                    }
                                    {
                                        gm_b16_8 t132 = gm_l0;
                                        uint64_t t133 = gm_f_line_of_c75gu2o(t132, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l16)));
                                        gm_l17 = t133;
                                    }
                                    {
                                        {
                                            {
                                                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                                gm_b16_8 t135;
                                                GM_ST(void *, (uint8_t *)&t135, (void *)(gm_s8f9rv6hrr024));
                                                GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(10));
                                                gm_f_name_problem_6r4mp11((void *)&gm_l54, (void *)NULL, cx, NULL, t134, t135);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t136 = (uint8_t)((((uint8_t *)&gm_l54))[16] != 0);
                                            if (!t136) {
                                                goto gm_lb17;
                                            }
                                            gm_b16_8 t137 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l54));
                                            gm_l18 = t137;
                                            {
                                                uint64_t t138 = gm_l17;
                                                gm_b16_8 t139 = gm_l18;
                                                gm_tf1bjg81u0glv t140;
                                                gm_f_mfail_uqq7o7g((void *)&t140, t138, t139);
                                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t140);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    {
                                        gm_b16_8 t141 = gm_l0;
                                        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        uint64_t t143 = gm_l17;
                                        gm_ts70rdvc2i1hf t144 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l16) + 16));
                                        gm_f_parse_dependency_8qmcjrm((void *)&gm_l55, (void *)NULL, cx, NULL, t141, t142, &t144, t143);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t145 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                    if (t145) {
                                    } else {
                                        gm_tf1bjg81u0glv t146 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l55) + 8));
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t146);
                                        goto gm_fdone;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&gm_l55) + 8), 96);
                                    }
                                    {
                                        void * t147 = (void *)(((uint8_t *)&F.l3) + 48);
                                        gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
                                        uint64_t t149 = gm_l17;
                                        gm_tnlfbo6r4vlhg t150 = GM_LD(gm_tnlfbo6r4vlhg, ((uint8_t *)&F.l19));
                                        gm_t7tiv6vif86qg t151;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t151 + 0), t148);
                                        GM_ST(uint64_t, ((uint8_t *)&t151 + 16), t149);
                                        GM_ST(gm_tnlfbo6r4vlhg, ((uint8_t *)&t151 + 24), t150);
                                        gm_b0_1 t152 = gm_f_push_pdknc9g((void *)NULL, cx, NULL, t147, &t151);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb14;
                                }
gm_lb15:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 298, 9);
                            }
gm_lb14:;
                        }
gm_lb13:;
                        uint64_t t153 = gm_l15;
                        uint64_t r154; bool o155 = __builtin_add_overflow(t153, ((uint64_t)1ULL), &r154);
                        uint64_t t156 = r154;
                        gm_l15 = t156;
                    }
                }
gm_lb11:;
                goto gm_lb9;
            }
gm_lb10:;
        }
gm_lb9:;
    }
    {
        {
            {
                {
                    gm_b16_8 t157 = gm_l2;
                    gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&t157));
                    gm_b16_8 t159;
                    GM_ST(void *, (uint8_t *)&t159, (void *)(gm_slllafvm0pbeb));
                    GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(5));
                    gm_f_find_2uh93hs((void *)&gm_l56, t158, t159);
                }
                uint8_t t160 = (uint8_t)((((uint8_t *)&gm_l56))[64] != 0);
                if (!t160) {
                    goto gm_lb19;
                }
                {
                    memmove(((uint8_t *)&F.l20), ((uint8_t *)&gm_l56), 64);
                }
                {
                    gm_ts70rdvc2i1hf t161 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l20) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l57, &t161);
                }
                uint8_t t162 = (uint8_t)((((uint8_t *)&gm_l57))[16] != 0);
                if (t162) {
                    gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l57));
                    gm_l21 = t163;
                } else {
                    gm_b16_8 t164 = gm_l0;
                    uint64_t t165 = gm_f_line_of_c75gu2o(t164, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l20)));
                    gm_b16_8 t166;
                    GM_ST(void *, (uint8_t *)&t166, (void *)(gm_s5tee1epg2e5a));
                    GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(23));
                    gm_tf1bjg81u0glv t167;
                    gm_f_mfail_uqq7o7g((void *)&t167, t165, t166);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t167);
                    goto gm_fdone;
                }
                {
                    gm_b16_8 t168 = gm_l0;
                    gm_b16_8 t169 = gm_l21;
                    gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                    gm_b16_8 t171;
                    GM_ST(void *, (uint8_t *)&t171, (void *)(gm_s5ojatldfpfs2));
                    GM_ST(uintptr_t, (uint8_t *)&t171 + 8, (uintptr_t)(7));
                    gm_f_parse_build_c2teosa((void *)&gm_l58, (void *)NULL, cx, NULL, t168, t170, t171);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t172 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                if (t172) {
                } else {
                    gm_tf1bjg81u0glv t173 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l58) + 8));
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t173);
                    goto gm_fdone;
                }
                {
                    memmove((((uint8_t *)&F.l3) + 88), (((uint8_t *)&gm_l58) + 8), 152);
                }
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
        {
            {
                {
                    gm_b16_8 t174 = gm_l2;
                    gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&t174));
                    gm_b16_8 t176;
                    GM_ST(void *, (uint8_t *)&t176, (void *)(gm_sv1gci5lo7scg));
                    GM_ST(uintptr_t, (uint8_t *)&t176 + 8, (uintptr_t)(4));
                    gm_f_find_2uh93hs((void *)&gm_l59, t175, t176);
                }
                uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l59))[64] != 0);
                if (!t177) {
                    goto gm_lb21;
                }
                {
                    memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l59), 64);
                }
                {
                    gm_ts70rdvc2i1hf t178 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l22) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l60, &t178);
                }
                uint8_t t179 = (uint8_t)((((uint8_t *)&gm_l60))[16] != 0);
                if (t179) {
                    gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l60));
                    gm_l23 = t180;
                } else {
                    gm_b16_8 t181 = gm_l0;
                    uint64_t t182 = gm_f_line_of_c75gu2o(t181, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l22)));
                    gm_b16_8 t183;
                    GM_ST(void *, (uint8_t *)&t183, (void *)(gm_sna94ju8c8em3));
                    GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(47));
                    gm_tf1bjg81u0glv t184;
                    gm_f_mfail_uqq7o7g((void *)&t184, t182, t183);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t184);
                    goto gm_fdone;
                }
                gm_b16_8 t185 = gm_l23;
                gm_l24 = t185;
                gm_l25 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t186 = gm_l25;
                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        uint8_t t188 = (t186 < t187);
                        if (!t188) {
                            goto gm_lb22;
                        }
                        {
                            void * t189 = GM_LD(void *, ((uint8_t *)&gm_l24));
                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint64_t t191 = gm_l25;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l26), (((uint8_t *)t189) + (uintptr_t)t191 * 64), 64);
                                    }
                                    {
                                        {
                                            gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_b16_8 t193;
                                            GM_ST(void *, (uint8_t *)&t193, (void *)(gm_s0nf1rg04f3m5));
                                            GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(3));
                                            uint8_t t194 = (!gm_eq0iqiubfm7e(((uint8_t *)&t192), ((uint8_t *)&t193)));
                                            if (!t194) {
                                                goto gm_lb28;
                                            }
                                            gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_tf5srh4mp4b3i t196 = gm_f_lint_rule_o3ccae1(t195);
                                            gm_l62 = t196;
                                            {
                                                {
                                                    uint8_t t197 = (uint8_t)((((uint8_t *)&gm_l62))[8] != 0);
                                                    if (t197) {
                                                        goto gm_lb30;
                                                    }
                                                    gm_l61 = ((uint8_t)1);
                                                    goto gm_lb29;
                                                }
gm_lb30:;
                                                {
                                                    gm_l61 = ((uint8_t)0);
                                                    goto gm_lb29;
                                                }
gm_lb31:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 312, 39);
                                            }
gm_lb29:;
                                            uint8_t t198 = gm_l61;
                                            if (!t198) {
                                                goto gm_lb28;
                                            }
                                            {
                                                gm_b16_8 t199 = gm_l0;
                                                uint64_t t200 = gm_f_line_of_c75gu2o(t199, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                gm_tnpifv20irnph t202;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t202 + 0), t201);
                                                gm_b16_8 t203 = gm_f_format_55igra0((void *)NULL, cx, NULL, t202);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                                                gm_tf1bjg81u0glv t205;
                                                gm_f_mfail_uqq7o7g((void *)&t205, t200, t204);
                                                memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                                ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                                GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t205);
                                                goto gm_fdone;
                                            }
                                        }
gm_lb28:;
                                    }
gm_lb27:;
                                    {
                                        gm_ts70rdvc2i1hf t206 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l26) + 16));
                                        gm_f_as_string_ueek2kh((void *)&gm_l63, &t206);
                                    }
                                    uint8_t t207 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
                                    if (t207) {
                                        gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
                                        gm_l27 = t208;
                                    } else {
                                        gm_b16_8 t209;
                                        GM_ST(void *, (uint8_t *)&t209, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t209 + 8, (uintptr_t)(0));
                                        gm_l27 = t209;
                                    }
                                    {
                                        gm_b16_8 t210 = gm_l27;
                                        gm_b16_8 t211;
                                        GM_ST(void *, (uint8_t *)&t211, (void *)(gm_slb6cj7ndgvdm));
                                        GM_ST(uintptr_t, (uint8_t *)&t211 + 8, (uintptr_t)(5));
                                        gm_b16_8 t212;
                                        GM_ST(void *, (uint8_t *)&t212, (void *)(gm_soofuqhnovv5o));
                                        GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(4));
                                        gm_b16_8 t213;
                                        GM_ST(void *, (uint8_t *)&t213, (void *)(gm_s920j0georape));
                                        GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(4));
                                        gm_tfeab279c16rr t214;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t214 + 0), t211);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t214 + 16), t212);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t214 + 32), t213);
                                        uint8_t t215 = 0;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t214) + 0, ((uint8_t *)&t210))) t215 = 1;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t214) + 16, ((uint8_t *)&t210))) t215 = 1;
                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t214) + 32, ((uint8_t *)&t210))) t215 = 1;
                                        uint8_t t216 = (uint8_t)(!t215);
                                        if (t216) {
                                            gm_b16_8 t217 = gm_l0;
                                            uint64_t t218 = gm_f_line_of_c75gu2o(t217, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                            gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                            gm_tnpifv20irnph t220;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t220 + 0), t219);
                                            gm_b16_8 t221 = gm_f_format_hvnghft((void *)NULL, cx, NULL, t220);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
                                            gm_tf1bjg81u0glv t223;
                                            gm_f_mfail_uqq7o7g((void *)&t223, t218, t222);
                                            memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                            ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                            GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t223);
                                            goto gm_fdone;
                                        }
                                    }
                                    {
                                        void * t224 = (void *)(((uint8_t *)&F.l3) + 280);
                                        gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                        gm_b16_8 t226 = gm_l27;
                                        gm_b16_8 t227 = gm_l0;
                                        uint64_t t228 = gm_f_line_of_c75gu2o(t227, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l26)));
                                        gm_tftksr4op114e t229;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t229 + 0), t225);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t229 + 16), t226);
                                        GM_ST(uint64_t, ((uint8_t *)&t229 + 32), t228);
                                        gm_b0_1 t230 = gm_f_push_dob2kfb((void *)NULL, cx, NULL, t224, &t229);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 311, 9);
                            }
gm_lb25:;
                        }
gm_lb24:;
                        uint64_t t231 = gm_l25;
                        uint64_t r232; bool o233 = __builtin_add_overflow(t231, ((uint64_t)1ULL), &r232);
                        uint64_t t234 = r232;
                        gm_l25 = t234;
                    }
                }
gm_lb22:;
                goto gm_lb20;
            }
gm_lb21:;
        }
gm_lb20:;
    }
    {
        {
            {
                {
                    gm_b16_8 t235 = gm_l2;
                    gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                    gm_b16_8 t237;
                    GM_ST(void *, (uint8_t *)&t237, (void *)(gm_s6v08aos37nfe));
                    GM_ST(uintptr_t, (uint8_t *)&t237 + 8, (uintptr_t)(7));
                    gm_f_find_2uh93hs((void *)&gm_l64, t236, t237);
                }
                uint8_t t238 = (uint8_t)((((uint8_t *)&gm_l64))[64] != 0);
                if (!t238) {
                    goto gm_lb33;
                }
                {
                    memmove(((uint8_t *)&F.l28), ((uint8_t *)&gm_l64), 64);
                }
                {
                    gm_ts70rdvc2i1hf t239 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l28) + 16));
                    gm_f_as_table_njgivq6((void *)&gm_l65, &t239);
                }
                uint8_t t240 = (uint8_t)((((uint8_t *)&gm_l65))[16] != 0);
                if (t240) {
                    gm_b16_8 t241 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l65));
                    gm_l29 = t241;
                } else {
                    gm_b16_8 t242 = gm_l0;
                    uint64_t t243 = gm_f_line_of_c75gu2o(t242, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l28)));
                    gm_b16_8 t244;
                    GM_ST(void *, (uint8_t *)&t244, (void *)(gm_slc3n2ku5uff5));
                    GM_ST(uintptr_t, (uint8_t *)&t244 + 8, (uintptr_t)(54));
                    gm_tf1bjg81u0glv t245;
                    gm_f_mfail_uqq7o7g((void *)&t245, t243, t244);
                    memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                    ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                    GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t245);
                    goto gm_fdone;
                }
                gm_b16_8 t246 = gm_l29;
                gm_l30 = t246;
                gm_l31 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t247 = gm_l31;
                        uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                        uint8_t t249 = (t247 < t248);
                        if (!t249) {
                            goto gm_lb34;
                        }
                        {
                            void * t250 = GM_LD(void *, ((uint8_t *)&gm_l30));
                            uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint64_t t252 = gm_l31;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l32), (((uint8_t *)t250) + (uintptr_t)t252 * 64), 64);
                                    }
                                    uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                    uint8_t t254 = (t253 > ((uint64_t)0ULL));
                                    gm_l33 = t254;
                                    gm_b16_8 t255 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                    gm_l34 = t255;
                                    gm_l35 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t256 = gm_l35;
                                            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                            uint8_t t258 = (t256 < t257);
                                            if (!t258) {
                                                goto gm_lb39;
                                            }
                                            {
                                                void * t259 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                                uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                                uint64_t t261 = gm_l35;
                                                {
                                                    {
                                                        uint8_t t262 = GM_LD(uint8_t, (((uint8_t *)t259) + (uintptr_t)t261 * 1));
                                                        gm_l36 = t262;
                                                        uint8_t t263 = gm_l36;
                                                        gm_l37 = t263;
                                                        uint8_t t264 = gm_l37;
                                                        uint8_t t265 = (((uint8_t)97ULL) <= t264);
                                                        if (t265) {
                                                            uint8_t t266 = gm_l37;
                                                            uint8_t t267 = (t266 <= ((uint8_t)122ULL));
                                                            gm_l69 = t267;
                                                        } else {
                                                            gm_l69 = ((uint8_t)0);
                                                        }
                                                        uint8_t t268 = gm_l69;
                                                        if (t268) {
                                                            gm_l68 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t269 = gm_l36;
                                                            gm_l38 = t269;
                                                            uint8_t t270 = gm_l38;
                                                            uint8_t t271 = (((uint8_t)65ULL) <= t270);
                                                            if (t271) {
                                                                uint8_t t272 = gm_l38;
                                                                uint8_t t273 = (t272 <= ((uint8_t)90ULL));
                                                                gm_l70 = t273;
                                                            } else {
                                                                gm_l70 = ((uint8_t)0);
                                                            }
                                                            uint8_t t274 = gm_l70;
                                                            gm_l68 = t274;
                                                        }
                                                        uint8_t t275 = gm_l68;
                                                        if (t275) {
                                                            gm_l67 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t276 = gm_l36;
                                                            gm_l39 = t276;
                                                            uint8_t t277 = gm_l39;
                                                            uint8_t t278 = (((uint8_t)48ULL) <= t277);
                                                            if (t278) {
                                                                uint8_t t279 = gm_l39;
                                                                uint8_t t280 = (t279 <= ((uint8_t)57ULL));
                                                                gm_l71 = t280;
                                                            } else {
                                                                gm_l71 = ((uint8_t)0);
                                                            }
                                                            uint8_t t281 = gm_l71;
                                                            gm_l67 = t281;
                                                        }
                                                        uint8_t t282 = gm_l67;
                                                        if (t282) {
                                                            gm_l66 = ((uint8_t)1);
                                                        } else {
                                                            uint8_t t283 = gm_l36;
                                                            gm_tqs5p4n2tq19v t284;
                                                            GM_ST(uint8_t, ((uint8_t *)&t284 + 0), ((uint8_t)95ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t284 + 1), ((uint8_t)45ULL));
                                                            uint8_t t285 = 0;
                                                            if (gm_eqjmccqdb90f(((uint8_t *)&t284) + 0, ((uint8_t *)&t283))) t285 = 1;
                                                            if (gm_eqjmccqdb90f(((uint8_t *)&t284) + 1, ((uint8_t *)&t283))) t285 = 1;
                                                            uint8_t t286 = (uint8_t)(t285);
                                                            gm_l66 = t286;
                                                        }
                                                        uint8_t t287 = gm_l66;
                                                        uint8_t t288 = (uint8_t)!t287;
                                                        if (t288) {
                                                            gm_l33 = ((uint8_t)0);
                                                        }
                                                        goto gm_lb42;
                                                    }
gm_lb43:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 326, 13);
                                                }
gm_lb42:;
                                            }
gm_lb41:;
                                            uint64_t t289 = gm_l35;
                                            uint64_t r290; bool o291 = __builtin_add_overflow(t289, ((uint64_t)1ULL), &r290);
                                            uint64_t t292 = r290;
                                            gm_l35 = t292;
                                        }
                                    }
gm_lb39:;
                                    uint8_t t293 = gm_l33;
                                    uint8_t t294 = (uint8_t)!t293;
                                    if (t294) {
                                        gm_b16_8 t295 = gm_l0;
                                        uint64_t t296 = gm_f_line_of_c75gu2o(t295, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t298;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t298 + 0), t297);
                                        gm_b16_8 t299 = gm_f_format_850ujed((void *)NULL, cx, NULL, t298);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t300 = GM_LD(gm_b16_8, ((uint8_t *)&t299));
                                        gm_tf1bjg81u0glv t301;
                                        gm_f_mfail_uqq7o7g((void *)&t301, t296, t300);
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t301);
                                        goto gm_fdone;
                                    }
                                    {
                                        gm_ts70rdvc2i1hf t302 = GM_LD(gm_ts70rdvc2i1hf, (((uint8_t *)&F.l32) + 16));
                                        gm_f_as_table_njgivq6((void *)&gm_l72, &t302);
                                    }
                                    uint8_t t303 = (uint8_t)((((uint8_t *)&gm_l72))[16] != 0);
                                    if (t303) {
                                        gm_b16_8 t304 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l72));
                                        gm_l40 = t304;
                                    } else {
                                        gm_b16_8 t305 = gm_l0;
                                        uint64_t t306 = gm_f_line_of_c75gu2o(t305, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t308;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t308 + 0), t307);
                                        gm_b16_8 t309 = gm_f_format_jh4rfvo((void *)NULL, cx, NULL, t308);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
                                        gm_tf1bjg81u0glv t311;
                                        gm_f_mfail_uqq7o7g((void *)&t311, t306, t310);
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t311);
                                        goto gm_fdone;
                                    }
                                    {
                                        gm_b16_8 t312 = gm_l0;
                                        gm_b16_8 t313 = gm_l40;
                                        gm_b16_8 t314 = GM_LD(gm_b16_8, ((uint8_t *)&t313));
                                        gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_tnpifv20irnph t316;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t316 + 0), t315);
                                        gm_b16_8 t317 = gm_f_format_1ncs69t((void *)NULL, cx, NULL, t316);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t318 = GM_LD(gm_b16_8, ((uint8_t *)&t317));
                                        gm_f_parse_build_c2teosa((void *)&gm_l73, (void *)NULL, cx, NULL, t312, t314, t318);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t319 = (uint8_t)!((((uint8_t *)&gm_l73))[0] != 0);
                                    if (t319) {
                                    } else {
                                        gm_tf1bjg81u0glv t320 = GM_LD(gm_tf1bjg81u0glv, (((uint8_t *)&gm_l73) + 8));
                                        memset(&(*(gm_tjgmtdrk88t7m *)gm_out), 0, sizeof (*(gm_tjgmtdrk88t7m *)gm_out));
                                        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 1;
                                        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t320);
                                        goto gm_fdone;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l41), (((uint8_t *)&gm_l73) + 8), 152);
                                    }
                                    {
                                        void * t321 = (void *)(((uint8_t *)&F.l3) + 240);
                                        gm_b16_8 t322 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                        gm_b16_8 t323 = gm_l0;
                                        uint64_t t324 = gm_f_line_of_c75gu2o(t323, &(*(gm_tep2d78qpo8mq *)((uint8_t *)&F.l32)));
                                        gm_ti0g3bmheuq9o t325 = GM_LD(gm_ti0g3bmheuq9o, ((uint8_t *)&F.l41));
                                        gm_t6b36gvdk984b t326;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t326 + 0), t322);
                                        GM_ST(uint64_t, ((uint8_t *)&t326 + 16), t324);
                                        GM_ST(gm_ti0g3bmheuq9o, ((uint8_t *)&t326 + 24), t325);
                                        gm_b0_1 t327 = gm_f_push_7hnmra3((void *)NULL, cx, NULL, t321, &t326);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb37;
                                }
gm_lb38:;
                                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 324, 9);
                            }
gm_lb37:;
                        }
gm_lb36:;
                        uint64_t t328 = gm_l31;
                        uint64_t r329; bool o330 = __builtin_add_overflow(t328, ((uint64_t)1ULL), &r329);
                        uint64_t t331 = r329;
                        gm_l31 = t331;
                    }
                }
gm_lb34:;
                goto gm_lb32;
            }
gm_lb33:;
        }
gm_lb32:;
    }
    {
        gm_tm43kqe3e8b4a t332 = GM_LD(gm_tm43kqe3e8b4a, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out))[0] = 0;
        GM_ST(gm_tm43kqe3e8b4a, ((uint8_t *)&(*(gm_tjgmtdrk88t7m *)gm_out) + 8), t332);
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
inline __attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_spec_equal_foa1umn F;
    gm_b16_8 gm_l4; /* x */
    gm_b16_8 gm_l5; /* y */
    gm_b16_8 gm_l6; /* x */
    gm_b16_8 gm_l7; /* y */
    gm_b16_8 gm_l8; /* x */
    gm_b16_8 gm_l9; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 436u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
            if (!t21) {
                goto gm_lb2;
            }
            {
                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                uint8_t t23 = (uint8_t)((t22 == ((uint8_t)0ULL)));
                gm_toq2f2q4opoa3 t24 = GM_LD(gm_toq2f2q4opoa3, ((uint8_t *)a1));
                gm_toq2f2q4opoa3 t25;
                memset(&t25, 0, sizeof t25);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)0ULL));
                gm_l10 = t23;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)1ULL));
            if (!t27) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l2), (((uint8_t *)a0) + 8), 40);
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
                    if (!t29) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)a1) + 8), 40);
                    void * t30 = (void *)((uint8_t *)&F.l2);
                    void * t31 = (void *)((uint8_t *)&F.l3);
                    uint8_t t32 = gm_f_req_equal_7ia8ip6(t30, t31);
                    gm_l11 = t32;
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_l11 = ((uint8_t)0);
                    goto gm_lb4;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 45, 24);
            }
gm_lb4:;
            uint8_t t33 = gm_l11;
            gm_l10 = t33;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb7;
            }
            gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l4 = t36;
            {
                {
                    uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t38 = (uint8_t)(t37 == ((uint8_t)2ULL));
                    if (!t38) {
                        goto gm_lb9;
                    }
                    gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                    gm_l5 = t39;
                    gm_b16_8 t40 = gm_l4;
                    gm_b16_8 t41 = gm_l5;
                    uint8_t t42 = (gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
                    gm_l12 = t42;
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    gm_l12 = ((uint8_t)0);
                    goto gm_lb8;
                }
gm_lb10:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 49, 20);
            }
gm_lb8:;
            uint8_t t43 = gm_l12;
            gm_l10 = t43;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t45 = (uint8_t)(t44 == ((uint8_t)3ULL));
            if (!t45) {
                goto gm_lb11;
            }
            gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l6 = t46;
            {
                {
                    uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)3ULL));
                    if (!t48) {
                        goto gm_lb13;
                    }
                    gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                    gm_l7 = t49;
                    gm_b16_8 t50 = gm_l6;
                    gm_b16_8 t51 = gm_l7;
                    uint8_t t52 = (gm_eq0iqiubfm7e(((uint8_t *)&t50), ((uint8_t *)&t51)));
                    gm_l13 = t52;
                    goto gm_lb12;
                }
gm_lb13:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb12;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 53, 23);
            }
gm_lb12:;
            uint8_t t53 = gm_l13;
            gm_l10 = t53;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)4ULL));
            if (!t55) {
                goto gm_lb15;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l8 = t56;
            {
                {
                    uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)4ULL));
                    if (!t58) {
                        goto gm_lb17;
                    }
                    gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
                    gm_l9 = t59;
                    gm_b16_8 t60 = gm_l8;
                    gm_b16_8 t61 = gm_l9;
                    uint8_t t62 = (gm_eq0iqiubfm7e(((uint8_t *)&t60), ((uint8_t *)&t61)));
                    gm_l14 = t62;
                    goto gm_lb16;
                }
gm_lb17:;
                {
                    gm_l14 = ((uint8_t)0);
                    goto gm_lb16;
                }
gm_lb18:;
                gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 57, 20);
            }
gm_lb16:;
            uint8_t t63 = gm_l14;
            gm_l10 = t63;
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 43, 12);
    }
gm_lb1:;
    uint8_t t64 = gm_l10;
    F.ret = t64;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn_c(gm_toq2f2q4opoa3 a0, gm_toq2f2q4opoa3 a1) { return gm_f_spec_equal_foa1umn(&a0, &a1); }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_spec_text_9k2gjft(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_spec_text_9k2gjft F;
    gm_b16_8 gm_l2; /* t */
    gm_b16_8 gm_l3; /* b */
    gm_b16_8 gm_l4; /* r */
    GM_STACK_CHECK(&F, 450u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 gm_l5;
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10;
            GM_ST(void *, (uint8_t *)&t10, (void *)(gm_s7j1ioljmsuka));
            GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(18));
            gm_l5 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)1ULL));
            if (!t12) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l1), (((uint8_t *)a0) + 8), 40);
            void * t13 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t14 = gm_f_req_string_fk059jr((void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t14);
            gm_b16_8 t16 = gm_f_format_rlu0tid((void *)NULL, cx, NULL, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_l5 = t17;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
            if (!t19) {
                goto gm_lb4;
            }
            gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l2 = t20;
            gm_b16_8 t21 = gm_l2;
            gm_tnpifv20irnph t22;
            GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
            gm_b16_8 t23 = gm_f_format_79gt991((void *)NULL, cx, NULL, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
            gm_l5 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)3ULL));
            if (!t26) {
                goto gm_lb5;
            }
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l3 = t27;
            gm_b16_8 t28 = gm_l3;
            gm_tnpifv20irnph t29;
            GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t28);
            gm_b16_8 t30 = gm_f_format_4pbmdvl((void *)NULL, cx, NULL, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
            gm_l5 = t31;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t33 = (uint8_t)(t32 == ((uint8_t)4ULL));
            if (!t33) {
                goto gm_lb6;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l4 = t34;
            gm_b16_8 t35 = gm_l4;
            gm_tnpifv20irnph t36;
            GM_ST(gm_b16_8, ((uint8_t *)&t36 + 0), t35);
            gm_b16_8 t37 = gm_f_format_h0dnf9n((void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
            gm_l5 = t38;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 33, 58);
    }
gm_lb1:;
    gm_b16_8 t39 = gm_l5;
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
inline __attribute__((aligned(4))) void gm_f_string_array_bn13c0i(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_string_array_bn13c0i F;
    gm_b16_8 gm_l1; /* items */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* s */
    GM_STACK_CHECK(&F, 348u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)5ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
            gm_l1 = t11;
            {
                gm_trqfvmjtt4sij t12;
                gm_f_list_epvducg((void *)&t12, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t12;
            }
            gm_b16_8 t13 = gm_l1;
            gm_l3 = t13;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t14 = gm_l4;
                    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t16 = (t14 < t15);
                    if (!t16) {
                        goto gm_lb3;
                    }
                    {
                        void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t19 = gm_l4;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l5), (((uint8_t *)t17) + (uintptr_t)t19 * 40), 40);
                                }
                                {
                                    gm_ts70rdvc2i1hf t20 = GM_LD(gm_ts70rdvc2i1hf, ((uint8_t *)&F.l5));
                                    gm_f_as_string_ueek2kh((void *)&gm_l8, &t20);
                                }
                                uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
                                if (t21) {
                                    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                                    gm_l6 = t22;
                                } else {
                                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                    goto gm_fdone;
                                }
                                void * t23 = (void *)((uint8_t *)&F.l2);
                                gm_b16_8 t24 = gm_l6;
                                gm_b0_1 t25 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t23, t24);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 412, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t26 = gm_l4;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                    uint64_t t29 = r27;
                    gm_l4 = t29;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t31);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_ascii_c9j36d1(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_ascii_c9j36d1 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    GM_STACK_CHECK_SHALLOW(&F, 270u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l1;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            void * t12 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
            uint8_t t16 = gm_f_is_space_uen38t5(t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                uint64_t t17 = gm_l1;
                uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_srcg0ns322676oc, 252, 47);
                uint64_t t20 = r18;
                gm_l1 = t20;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        for (;;) {
            uint64_t t21 = gm_l2;
            uint64_t t22 = gm_l1;
            uint8_t t23 = (t21 > t22);
            if (!t23) {
                goto gm_lb4;
            }
            void * t24 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t26 = gm_l2;
            uint64_t r27; bool o28 = __builtin_sub_overflow(t26, ((uint64_t)1ULL), &r27);
            if (o28) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 253, 40);
            uint64_t t29 = r27;
            if ((uintptr_t)t29 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t29, t25, gm_srcg0ns322676oc, 253, 38);
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)t29 * 1));
            uint8_t t31 = gm_f_is_space_uen38t5(t30);
            if (!t31) {
                goto gm_lb4;
            }
            {
                uint64_t t32 = gm_l2;
                uint64_t r33; bool o34 = __builtin_sub_overflow(t32, ((uint64_t)1ULL), &r33);
                if (o34) gm_trap("integer overflow in `-`", gm_srcg0ns322676oc, 253, 51);
                uint64_t t35 = r33;
                gm_l2 = t35;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t38 = gm_l1;
    uint64_t t39 = gm_l2;
    uint64_t t40 = (uintptr_t)t38;
    uint64_t t41 = (uintptr_t)t39;
    if (t40 > t41 || t41 > (uintptr_t)t37) gm_trap_slice(t40, t41, t37, gm_srcg0ns322676oc, 254, 12);
    uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)t38;
    gm_b16_8 t43;
    GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t36 + (uintptr_t)t38 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
    F.ret = t43;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_url_problem_38kdh3a(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_url_problem_38kdh3a F;
    gm_b16_8 gm_l0; /* url */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 327u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_skolmnfc0ccbd));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
    uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
    if (t9) {
        gm_b16_8 t10 = gm_l0;
        gm_tnpifv20irnph t11;
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t10);
        gm_b16_8 t12 = gm_f_format_ivhanlp((void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t13);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    gm_b16_8 t14 = gm_l0;
    gm_l1 = t14;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l2;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t20 = gm_l2;
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        gm_l3 = t21;
                        uint8_t t22 = gm_l3;
                        uint8_t t23 = gm_f_is_space_or_control_3uo6i3o(t22);
                        if (t23) {
                            gm_b16_8 t24 = gm_l0;
                            gm_b16_8 t25 = gm_f_debug_escape_t8t1h0j((void *)NULL, cx, NULL, t24);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t26 = gm_l3;
                            gm_b16_8 t27 = gm_f_debug_char_p6i205h((void *)NULL, cx, NULL, t26);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t28;
                            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t25);
                            GM_ST(gm_b16_8, ((uint8_t *)&t28 + 16), t27);
                            gm_b16_8 t29 = gm_f_format_uqgrksh((void *)NULL, cx, NULL, &t28);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t30);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcg0ns322676oc, 229, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l2;
            uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
            uint64_t t34 = r32;
            gm_l2 = t34;
        }
    }
gm_lb1:;
    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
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
