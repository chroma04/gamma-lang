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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t p3[6]; gm_b16_8 f3; void * f4; void * f5; gm_tl874t2atnlh3 f6; uint8_t pe[4]; } gm_t24301fas1b2a;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { void * f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t63o49kghhc9t;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; } gm_t9rbkbpjtolar;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tf2orqcrphmek;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
typedef struct { uint64_t f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tkb8hpcqf70t1;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tndsf0a4f4lj0;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t24301fas1b2a) == 72 && _Alignof(gm_t24301fas1b2a) == 8 && offsetof(gm_t24301fas1b2a, f0) == 0 && offsetof(gm_t24301fas1b2a, f1) == 16 && offsetof(gm_t24301fas1b2a, f2) == 17 && offsetof(gm_t24301fas1b2a, f3) == 24 && offsetof(gm_t24301fas1b2a, f4) == 40 && offsetof(gm_t24301fas1b2a, f5) == 48 && offsetof(gm_t24301fas1b2a, f6) == 56, "layout of `FieldDecl`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; } gm_t5bqtiarpjd2p;
_Static_assert(sizeof(gm_t63o49kghhc9t) == 24 && _Alignof(gm_t63o49kghhc9t) == 8 && offsetof(gm_t63o49kghhc9t, f0) == 0 && offsetof(gm_t63o49kghhc9t, f1) == 8, "layout of `Spread`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { void * f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t7bjbmukv26e7;
typedef struct { gm_t08olq97rscn3 f0; gm_b16_8 f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t99vmhfllumbh;
_Static_assert(sizeof(gm_t9rbkbpjtolar) == 6 && _Alignof(gm_t9rbkbpjtolar) == 1 && offsetof(gm_t9rbkbpjtolar, f0) == 0 && offsetof(gm_t9rbkbpjtolar, f1) == 1 && offsetof(gm_t9rbkbpjtolar, f2) == 2 && offsetof(gm_t9rbkbpjtolar, f3) == 3 && offsetof(gm_t9rbkbpjtolar, f4) == 4 && offsetof(gm_t9rbkbpjtolar, f5) == 5, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword, Keyword)`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; void * v1; } f1; } gm_tapdr2ag17fh7;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
typedef struct { gm_tibupt4dmcqai f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_t79rbdv4rafe5 f2; uint8_t f3; uint8_t pe[7]; } gm_tcfiotghd1s5k;
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
typedef struct { gm_t08olq97rscn3 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; void * f3; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tema2sg9jt2g9;
_Static_assert(sizeof(gm_tf2orqcrphmek) == 56 && _Alignof(gm_tf2orqcrphmek) == 8 && offsetof(gm_tf2orqcrphmek, f0) == 0 && offsetof(gm_tf2orqcrphmek, f1) == 16 && offsetof(gm_tf2orqcrphmek, f2) == 17 && offsetof(gm_tf2orqcrphmek, f3) == 24 && offsetof(gm_tf2orqcrphmek, f4) == 32 && offsetof(gm_tf2orqcrphmek, f5) == 40, "layout of `Param`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Command, Command, Command)`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
_Static_assert(sizeof(gm_tkb8hpcqf70t1) == 24 && _Alignof(gm_tkb8hpcqf70t1) == 8 && offsetof(gm_tkb8hpcqf70t1, f0) == 0 && offsetof(gm_tkb8hpcqf70t1, f1) == 8, "layout of `NamedDecl`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
_Static_assert(sizeof(gm_tndsf0a4f4lj0) == 48 && _Alignof(gm_tndsf0a4f4lj0) == 8 && offsetof(gm_tndsf0a4f4lj0, f0) == 0 && offsetof(gm_tndsf0a4f4lj0, f1) == 16 && offsetof(gm_tndsf0a4f4lj0, f2) == 24 && offsetof(gm_tndsf0a4f4lj0, f3) == 32, "layout of `Arm`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tnljbma3s3h16;
typedef struct { gm_t08olq97rscn3 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tpv68m88f9lcr;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
_Static_assert(sizeof(gm_t5bqtiarpjd2p) == 144 && _Alignof(gm_t5bqtiarpjd2p) == 8 && offsetof(gm_t5bqtiarpjd2p, f0) == 0 && offsetof(gm_t5bqtiarpjd2p, f1) == 8 && offsetof(gm_t5bqtiarpjd2p, f2) == 24 && offsetof(gm_t5bqtiarpjd2p, f3) == 64 && offsetof(gm_t5bqtiarpjd2p, f4) == 104, "layout of `Walk`");
typedef struct { gm_t08olq97rscn3 f0; gm_tlivgedjs5ps3 f1; } gm_t70h2c775g4n7;
_Static_assert(sizeof(gm_t7bjbmukv26e7) == 64 && _Alignof(gm_t7bjbmukv26e7) == 8 && offsetof(gm_t7bjbmukv26e7, f0) == 0 && offsetof(gm_t7bjbmukv26e7, f1) == 8 && offsetof(gm_t7bjbmukv26e7, f2) == 24 && offsetof(gm_t7bjbmukv26e7, f3) == 48, "layout of `WhenItems`");
_Static_assert(sizeof(gm_t99vmhfllumbh) == 72 && _Alignof(gm_t99vmhfllumbh) == 8 && offsetof(gm_t99vmhfllumbh, f0) == 0 && offsetof(gm_t99vmhfllumbh, f1) == 32 && offsetof(gm_t99vmhfllumbh, f2) == 48 && offsetof(gm_t99vmhfllumbh, f3) == 56, "layout of `Clause`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tapdr2ag17fh7) == 48 && _Alignof(gm_tapdr2ag17fh7) == 8 && offsetof(gm_tapdr2ag17fh7, f0) == 0 && offsetof(gm_tapdr2ag17fh7, f1) == 8, "layout of `WhenElse`");
_Static_assert(sizeof(gm_tcfiotghd1s5k) == 88 && _Alignof(gm_tcfiotghd1s5k) == 8 && offsetof(gm_tcfiotghd1s5k, f0) == 0 && offsetof(gm_tcfiotghd1s5k, f1) == 24 && offsetof(gm_tcfiotghd1s5k, f2) == 40 && offsetof(gm_tcfiotghd1s5k, f3) == 80, "layout of `TestDecl`");
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_tema2sg9jt2g9) == 88 && _Alignof(gm_tema2sg9jt2g9) == 8 && offsetof(gm_tema2sg9jt2g9, f0) == 0 && offsetof(gm_tema2sg9jt2g9, f1) == 32 && offsetof(gm_tema2sg9jt2g9, f2) == 40 && offsetof(gm_tema2sg9jt2g9, f3) == 56 && offsetof(gm_tema2sg9jt2g9, f4) == 64 && offsetof(gm_tema2sg9jt2g9, f5) == 72, "layout of `OpDecl`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t24301fas1b2a v0; gm_t7bjbmukv26e7 v1; } f1; } gm_tfc3oljlofib6;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_t08olq97rscn3 v1; void * v2; gm_tlcl4u558l6p5 v3; void * v4; void * v5; void * v6; gm_tagc77imt2chm v7; gm_b16_8 v8; } f1; } gm_tjh3d0vamiv89;
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tnljbma3s3h16 v0; gm_t7bjbmukv26e7 v1; gm_t63o49kghhc9t v2; } f1; } gm_tnc9an6m64suj;
_Static_assert(sizeof(gm_tnljbma3s3h16) == 64 && _Alignof(gm_tnljbma3s3h16) == 8 && offsetof(gm_tnljbma3s3h16, f0) == 0 && offsetof(gm_tnljbma3s3h16, f1) == 32 && offsetof(gm_tnljbma3s3h16, f2) == 40 && offsetof(gm_tnljbma3s3h16, f3) == 48, "layout of `Variant`");
_Static_assert(sizeof(gm_tpv68m88f9lcr) == 56 && _Alignof(gm_tpv68m88f9lcr) == 8 && offsetof(gm_tpv68m88f9lcr, f0) == 0 && offsetof(gm_tpv68m88f9lcr, f1) == 32 && offsetof(gm_tpv68m88f9lcr, f2) == 40, "layout of `Constraint`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_ttja7ii61nila;
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tjh3d0vamiv89 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t473rhe80jeqp;
_Static_assert(sizeof(gm_t70h2c775g4n7) == 104 && _Alignof(gm_t70h2c775g4n7) == 8 && offsetof(gm_t70h2c775g4n7, f0) == 0 && offsetof(gm_t70h2c775g4n7, f1) == 32, "layout of `(name: Ident, sig: FnSig)`");
_Static_assert(sizeof(gm_tfc3oljlofib6) == 80 && _Alignof(gm_tfc3oljlofib6) == 8 && offsetof(gm_tfc3oljlofib6, f0) == 0 && offsetof(gm_tfc3oljlofib6, f1) == 8, "layout of `StructMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t70h2c775g4n7 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_tg69e9d4krfe7;
_Static_assert(sizeof(gm_tjh3d0vamiv89) == 40 && _Alignof(gm_tjh3d0vamiv89) == 8 && offsetof(gm_tjh3d0vamiv89, f0) == 0 && offsetof(gm_tjh3d0vamiv89, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
_Static_assert(sizeof(gm_tnc9an6m64suj) == 72 && _Alignof(gm_tnc9an6m64suj) == 8 && offsetof(gm_tnc9an6m64suj, f0) == 0 && offsetof(gm_tnc9an6m64suj, f1) == 8, "layout of `UnionMember`");
_Static_assert(sizeof(gm_ttja7ii61nila) == 48 && _Alignof(gm_ttja7ii61nila) == 8 && offsetof(gm_ttja7ii61nila, f0) == 0 && offsetof(gm_ttja7ii61nila, f1) == 8, "layout of `IfElse`");
typedef struct { gm_tm4pc0emhrv1g f0; uint8_t f1; uint8_t pe[7]; } gm_tvr28kgomlp0c;
typedef struct { gm_t473rhe80jeqp f0; void * f1; } gm_t3aktd3erfnkj;
_Static_assert(sizeof(gm_t473rhe80jeqp) == 64 && _Alignof(gm_t473rhe80jeqp) == 8 && offsetof(gm_t473rhe80jeqp, f0) == 0 && offsetof(gm_t473rhe80jeqp, f1) == 8 && offsetof(gm_t473rhe80jeqp, f2) == 48, "layout of `Pattern`");
typedef struct { gm_b16_8 f0; gm_tg69e9d4krfe7 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t7rh4gj19r55v;
_Static_assert(sizeof(gm_tg69e9d4krfe7) == 112 && _Alignof(gm_tg69e9d4krfe7) == 8 && offsetof(gm_tg69e9d4krfe7, f0) == 0 && offsetof(gm_tg69e9d4krfe7, f1) == 8, "layout of `ForeignMemberKind`");
_Static_assert(sizeof(gm_tvr28kgomlp0c) == 56 && _Alignof(gm_tvr28kgomlp0c) == 8 && offsetof(gm_tvr28kgomlp0c, f0) == 0 && offsetof(gm_tvr28kgomlp0c, f1) == 48, "layout of `?Token`");
_Static_assert(sizeof(gm_t3aktd3erfnkj) == 72 && _Alignof(gm_t3aktd3erfnkj) == 8 && offsetof(gm_t3aktd3erfnkj, f0) == 0 && offsetof(gm_t3aktd3erfnkj, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
_Static_assert(sizeof(gm_t7rh4gj19r55v) == 144 && _Alignof(gm_t7rh4gj19r55v) == 8 && offsetof(gm_t7rh4gj19r55v, f0) == 0 && offsetof(gm_t7rh4gj19r55v, f1) == 16 && offsetof(gm_t7rh4gj19r55v, f2) == 128, "layout of `ForeignMember`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t3aktd3erfnkj v0; void * v1; } f1; } gm_tbt8l7se91k63;
_Static_assert(sizeof(gm_tbt8l7se91k63) == 80 && _Alignof(gm_tbt8l7se91k63) == 8 && offsetof(gm_tbt8l7se91k63, f0) == 0 && offsetof(gm_tbt8l7se91k63, f1) == 8, "layout of `CondPart`");
struct gm_fr_arms_mispnl2 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* spans */
    gm_tndsf0a4f4lj0 l6; /* a */
    gm_tm4pc0emhrv1g l13; /* kw */
    gm_b0_1 ret;
};
struct gm_fr_attrs_3vspdbj {
    gm_frame h;
    gm_tkacitepg5fk0 l4; /* a */
    gm_b0_1 ret;
};
struct gm_fr_binding_a49k958 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_block_like_anvvkfo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_block_oi00m6g {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_char_at_nuv0073 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_clauses_h2gudme {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* spans */
    gm_t99vmhfllumbh l6; /* c */
    gm_b0_1 ret;
};
struct gm_fr_close_of_73afib1 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_cond_vsfgk4q {
    gm_frame h;
    gm_tbt8l7se91k63 l4; /* part */
    gm_t473rhe80jeqp l5; /* pat */
    gm_b0_1 ret;
};
struct gm_fr_constraints_k103lle {
    gm_frame h;
    gm_tpv68m88f9lcr l4; /* c */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_8e4tjpi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qbupbr6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s801pu6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_expr_blad4f0 {
    gm_frame h;
    void * l0; /* w */
    gm_tjmgfr376jbv2 l3; /* x */
    gm_tm4pc0emhrv1g l4; /* kw */
    gm_trqfvmjtt4sij l12; /* spans */
    gm_tema2sg9jt2g9 l15; /* op */
    gm_t79rbdv4rafe5 l19; /* b */
    gm_t7rh4gj19r55v l26; /* m */
    gm_tlivgedjs5ps3 l27; /* s */
    gm_tcuumjkg5eni6 l32; /* br */
    gm_ttja7ii61nila l33; /* els */
    gm_t79rbdv4rafe5 l34; /* b */
    gm_t79rbdv4rafe5 l47; /* b */
    gm_b0_1 ret;
};
struct gm_fr_exprs_7tc67hd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_a71eo2p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_enquse0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_insert_0dabm9v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_item_hb0q2u8 {
    gm_frame h;
    gm_tv2uf4leil5hq l2; /* b */
    gm_t7bjbmukv26e7 l3; /* wi */
    gm_tcfiotghd1s5k l7; /* t */
    gm_b0_1 ret;
};
struct gm_fr_keyword_in_va1ke7s {
    gm_frame h;
    gm_tvr28kgomlp0c ret;
};
struct gm_fr_left_operand_btdqo3d {
    gm_frame h;
    gm_tjmgfr376jbv2 l2; /* x */
    void * ret;
};
struct gm_fr_line_break_in_krjdh47 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_dl2t337 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_items_mu72o7u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_jekodor {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_lpokg1m {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_new_walk_ogsq4g5 {
    gm_frame h;
    gm_t5bqtiarpjd2p l3; /* w */
    gm_tm4pc0emhrv1g l6; /* t */
    gm_t5bqtiarpjd2p ret;
};
struct gm_fr_next_char_g8g8a6b {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_note_k5lcdt9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_operand_oh0q4u1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_params_uaqp2ft {
    gm_frame h;
    gm_tf2orqcrphmek l4; /* p */
    gm_b0_1 ret;
};
struct gm_fr_parenthesize_t59d2ef {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pattern_hk1f5d6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_payload_6cvh3e1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_m052sre {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_pnf14h1 {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_69244k5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_bnsp8p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_replace_tt12fj1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_separate_5puk0fl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sig_6iqpe1t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmt_c52bbhg {
    gm_frame h;
    gm_tv2uf4leil5hq l3; /* b */
    gm_t43d6nbdfap6p l9; /* ws */
    gm_t473rhe80jeqp l10; /* pat */
    gm_t79rbdv4rafe5 l13; /* b */
    gm_b0_1 ret;
};
struct gm_fr_struct_lit_rrkubb1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_struct_members_ccm3f7v {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* spans */
    gm_tfc3oljlofib6 l6; /* m */
    gm_t24301fas1b2a l7; /* f */
    gm_t7bjbmukv26e7 l9; /* mw */
    gm_b0_1 ret;
};
struct gm_fr_tok_from_s55b0sq {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_trail_74088qj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tuple_value_56nq2ek {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_union_lit_if0cqi7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_union_members_u043ub2 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* spans */
    gm_tnc9an6m64suj l7; /* m */
    gm_tnljbma3s3h16 l8; /* v */
    gm_t7bjbmukv26e7 l11; /* mw */
    gm_b0_1 ret;
};
struct gm_fr_walk_file_r488gqj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_when_cond_d57u1t6 {
    gm_frame h;
    void * l0; /* w */
    gm_b0_1 ret;
};
struct gm_fr_when_items_s4u6j1r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_when_stmt_pbf8btb {
    gm_frame h;
    gm_tapdr2ag17fh7 l2; /* e */
    gm_t79rbdv4rafe5 l3; /* b */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_arms_mispnl2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_attrs_3vspdbj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_binding_a49k958(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_block_like_anvvkfo(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_oi00m6g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_char_at_nuv0073(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_clauses_h2gudme(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint32_t gm_f_close_of_73afib1(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_cond_vsfgk4q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_constraints_k103lle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8e4tjpi(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qbupbr6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s801pu6(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_blad4f0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_exprs_7tc67hd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_a71eo2p(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_enquse0(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_tkrfoqu(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_insert_0dabm9v(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_insert_3ia1v1g(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_item_hb0q2u8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_keyword_in_va1ke7s(void *gm_out, void * a0, uint32_t a1, uint32_t a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_tvr28kgomlp0c gm_f_keyword_in_va1ke7s_c(void * a0, uint32_t a1, uint32_t a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) void * gm_f_left_operand_btdqo3d(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_line_break_in_krjdh47(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_dl2t337(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_list_items_mu72o7u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint32_t a3);
inline __attribute__((aligned(4))) void gm_f_list_jekodor(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_new_walk_ogsq4g5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) uint32_t gm_f_next_char_g8g8a6b(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_k5lcdt9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_operand_oh0q4u1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_params_uaqp2ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_parenthesize_t59d2ef(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_pattern_hk1f5d6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_payload_6cvh3e1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m052sre(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_69244k5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_replace_tt12fj1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_separate_5puk0fl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_sig_6iqpe1t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_c52bbhg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_struct_lit_rrkubb1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_struct_members_ccm3f7v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
__attribute__((aligned(4))) uint64_t gm_f_tok_from_s55b0sq(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_trail_74088qj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_tuple_value_56nq2ek(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_union_lit_if0cqi7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_union_members_u043ub2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_walk_file_r488gqj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_cond_d57u1t6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_items_s4u6j1r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_when_stmt_pbf8btb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline bool gm_lt467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_lt8l669blqfv(const uint8_t *a, const uint8_t *b);
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s8p1h96ji9kh0[6];
extern const uint8_t gm_sc8o4oaph9gbr[2];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_smkijcjdhajsg[5];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_snoai0j6d9u36[7];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcln40udu15m5c[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srra7148bulnk[4];
extern const uint8_t gm_sutpsdq7ir42q[47];
extern const uint8_t gm_suuv0qpi4v4e4[8];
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
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) uint8_t gm_f_char_at_nuv0073(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_char_at_nuv0073 F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 74u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 8) + 8));
    uint8_t t6 = (t3 < t5);
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 8));
        uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
        uint32_t t10 = gm_l1;
        if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcln40udu15m5c, 92, 77);
        uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t10 * 1));
        gm_l2 = t11;
    } else {
        gm_l2 = ((uint8_t)0ULL);
    }
    uint8_t t12 = gm_l2;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8e4tjpi(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8e4tjpi F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qbupbr6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qbupbr6 F;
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
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_a71eo2p(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_a71eo2p F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_expr_blad4f0 *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    gm_b0_1 t4 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_enquse0(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_enquse0 F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_when_cond_d57u1t6 *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    gm_b0_1 t4 = gm_f_when_cond_d57u1t6((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_insert_0dabm9v(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_insert_0dabm9v F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* at */
    gm_b16_8 gm_l2; /* text */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint32_t t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) void gm_f_list_dl2t337(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_dl2t337 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8e4tjpi();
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
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lpokg1m F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qbupbr6();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_note_k5lcdt9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_note_k5lcdt9 F;
    void * gm_l0; /* w */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 104);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_m052sre((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_parenthesize_t59d2ef(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2) {
    struct gm_fr_parenthesize_t59d2ef F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_smooaouqmm8dj));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(1));
    gm_b0_1 t5 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint32_t t7 = gm_l2;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s1asl1e1tvb0k));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(1));
    gm_b0_1 t9 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t6, t7, t8);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_m052sre(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_m052sre F;
    void * gm_l0; /* l */
    gm_tbgd14esf0jvi gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8e4tjpi();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_69244k5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pnf14h1 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qbupbr6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_bnsp8p9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_69244k5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_69244k5 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_bnsp8p9 F;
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
inline bool gm_lt467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) < GM_LD(uint32_t, b);
}
inline bool gm_lt8l669blqfv(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return gm_lt467d5cm1d5(a + 0, b + 0);
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return gm_lt467d5cm1d5(a + 4, b + 4);
    return false;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_arms_mispnl2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_arms_mispnl2 F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* arms */
    uint32_t gm_l2; /* close */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint32_t gm_l10; /* at */
    uint32_t gm_l11; /* last */
    void * gm_l12; /* g */
    GM_STACK_CHECK(&F, 700u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tvr28kgomlp0c gm_l14;
    gm_trqfvmjtt4sij t16;
    gm_f_list_7s4om10((void *)&t16, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t16;
    gm_b16_8 t17 = gm_l1;
    gm_l4 = t17;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t23 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t21) + (uintptr_t)t23 * 48), 48);
                        gm_l8 = ((uint64_t)0ULL);
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                        gm_l7 = t24;
                        {
                            for (;;) {
                                uint64_t t25 = gm_l8;
                                uint64_t t26 = gm_l7;
                                uint8_t t27 = (t25 < t26);
                                if (!t27) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            uint64_t t28 = gm_l8;
                                            gm_l9 = t28;
                                            void * t29 = gm_l0;
                                            void * t30 = GM_LD(void *, ((uint8_t *)&F.l6));
                                            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                            uint64_t t32 = gm_l9;
                                            void * t33 = (void *)(((uint8_t *)t30) + (uintptr_t)t32 * 64);
                                            gm_b0_1 t34 = gm_f_pattern_hk1f5d6((void *)NULL, cx, NULL, t29, t33);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint64_t t35 = gm_l9;
                                            uint8_t t36 = (t35 > ((uint64_t)0ULL));
                                            if (t36) {
                                                void * t37 = gm_l0;
                                                void * t38 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                uint64_t t40 = gm_l9;
                                                uint64_t r41; bool o42 = __builtin_sub_overflow(t40, ((uint64_t)1ULL), &r41);
                                                if (o42) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 540, 42);
                                                uint64_t t43 = r41;
                                                if ((uintptr_t)t43 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t43, t39, gm_srcln40udu15m5c, 540, 35);
                                                uint32_t t44 = GM_LD(uint32_t, (((((uint8_t *)t38) + (uintptr_t)t43 * 64) + 48) + 8));
                                                uint32_t t45 = gm_f_next_char_g8g8a6b(t37, t44);
                                                gm_l10 = t45;
                                                void * t46 = gm_l0;
                                                uint32_t t47 = gm_l10;
                                                uint8_t t48 = gm_f_char_at_nuv0073(t46, t47);
                                                uint8_t t49 = ((t48 == ((uint8_t)44ULL)));
                                                if (t49) {
                                                    void * t50 = gm_l0;
                                                    uint32_t t51 = gm_l10;
                                                    uint32_t t52 = gm_l10;
                                                    uint32_t r53; bool o54 = __builtin_add_overflow(t52, ((uint32_t)1ULL), &r53);
                                                    if (o54) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 541, 57);
                                                    uint32_t t55 = r53;
                                                    gm_b16_8 t56;
                                                    GM_ST(void *, (uint8_t *)&t56, (void *)(gm_srra7148bulnk));
                                                    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(3));
                                                    gm_b0_1 t57 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t50, t51, t55, t56);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 537, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t58 = gm_l8;
                                uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                                uint64_t t61 = r59;
                                gm_l8 = t61;
                            }
                        }
gm_lb6:;
                        void * t62 = GM_LD(void *, ((uint8_t *)&F.l6));
                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                        uint64_t r65; bool o66 = __builtin_sub_overflow(t64, ((uint64_t)1ULL), &r65);
                        if (o66) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 544, 24);
                        uint64_t t67 = r65;
                        if ((uintptr_t)t67 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t67, t63, gm_srcln40udu15m5c, 544, 17);
                        uint32_t t68 = GM_LD(uint32_t, (((((uint8_t *)t62) + (uintptr_t)t67 * 64) + 48) + 8));
                        gm_l11 = t68;
                        {
                            {
                                uint8_t t69 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l6) + 16)) != 0);
                                if (!t69) {
                                    goto gm_lb12;
                                }
                                void * t70 = GM_LD(void *, (((uint8_t *)&F.l6) + 16));
                                gm_l12 = t70;
                                {
                                    {
                                        {
                                            void * t71 = gm_l0;
                                            uint32_t t72 = gm_l11;
                                            void * t73 = gm_l12;
                                            uint32_t t74 = GM_LD(uint32_t, ((((uint8_t *)t73) + 80) + 4));
                                            gm_t9qkh0rsooc8d t75;
                                            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)13ULL));
                                            gm_f_keyword_in_va1ke7s((void *)&gm_l14, t71, t72, t74, t75);
                                        }
                                        uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l14))[48] != 0);
                                        if (!t76) {
                                            goto gm_lb14;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l14), 48);
                                        }
                                        void * t77 = gm_l0;
                                        uint32_t t78 = GM_LD(uint32_t, ((((uint8_t *)&F.l13) + 32) + 4));
                                        uint32_t t79 = GM_LD(uint32_t, ((((uint8_t *)&F.l13) + 32) + 8));
                                        gm_b16_8 t80;
                                        GM_ST(void *, (uint8_t *)&t80, (void *)(gm_smglbbtmdmip2));
                                        GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(5));
                                        gm_b0_1 t81 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t77, t78, t79, t80);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                void * t82 = gm_l0;
                                void * t83 = gm_l12;
                                gm_b0_1 t84 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t82, t83);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        void * t85 = gm_l0;
                        void * t86 = GM_LD(void *, (((uint8_t *)&F.l6) + 24));
                        gm_b0_1 t87 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t85, t86);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t88 = (void *)((uint8_t *)&F.l3);
                        void * t89 = gm_l0;
                        uint32_t t90 = GM_LD(uint32_t, ((uint8_t *)t89));
                        void * t91 = GM_LD(void *, (((uint8_t *)&F.l6) + 24));
                        uint32_t t92 = GM_LD(uint32_t, ((((uint8_t *)t91) + 80) + 4));
                        uint32_t t93 = GM_LD(uint32_t, ((((uint8_t *)&F.l6) + 32) + 8));
                        gm_tl874t2atnlh3 t94;
                        GM_ST(uint32_t, ((uint8_t *)&t94 + 0), t90);
                        GM_ST(uint32_t, ((uint8_t *)&t94 + 4), t92);
                        GM_ST(uint32_t, ((uint8_t *)&t94 + 8), t93);
                        gm_b0_1 t95 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t88, t94);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 536, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t96 = gm_l5;
            uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)1ULL), &r97);
            uint64_t t99 = r97;
            gm_l5 = t99;
        }
    }
gm_lb1:;
    void * t100 = gm_l0;
    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
    gm_b16_8 t103;
    GM_ST(void *, (uint8_t *)&t103, (void *)(gm_sc8o4oaph9gbr));
    GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(1));
    uint32_t t104 = gm_l2;
    gm_b0_1 t105 = gm_f_list_items_mu72o7u((void *)NULL, cx, NULL, t100, t102, t103, t104);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_attrs_3vspdbj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_attrs_3vspdbj F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* attrs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l5; /* args */
    GM_STACK_CHECK(&F, 194u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l1;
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
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 72), 72);
                        {
                            {
                                uint8_t t16 = (uint8_t)(((((uint8_t *)&F.l4) + 32))[16] != 0);
                                if (!t16) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 32));
                                gm_l5 = t17;
                                void * t18 = gm_l0;
                                gm_b16_8 t19 = gm_l5;
                                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
                                gm_b0_1 t21 = gm_f_exprs_7tc67hd((void *)NULL, cx, NULL, t18, t20);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 196, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_binding_a49k958(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_binding_a49k958 F;
    void * gm_l0; /* w */
    void * gm_l1; /* b */
    void * gm_l2; /* t */
    GM_STACK_CHECK(&F, 210u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t4 = gm_l1;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 8) + 8));
    uint8_t t6 = (t5 > ((uint64_t)1ULL));
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = gm_l1;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t10, gm_srcln40udu15m5c, 207, 41);
        uint32_t t11 = GM_LD(uint32_t, (((((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 32) + 16) + 4));
        void * t12 = gm_l1;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
        uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
        void * t15 = gm_l1;
        uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 8) + 8));
        uint64_t r17; bool o18 = __builtin_sub_overflow(t16, ((uint64_t)1ULL), &r17);
        if (o18) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 207, 69);
        uint64_t t19 = r17;
        if ((uintptr_t)t19 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t19, t14, gm_srcln40udu15m5c, 207, 61);
        uint32_t t20 = GM_LD(uint32_t, (((((uint8_t *)t13) + (uintptr_t)t19 * 32) + 16) + 8));
        gm_b0_1 t21 = gm_f_parenthesize_t59d2ef((void *)NULL, cx, NULL, t7, t11, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            void * t22 = gm_l1;
            uint8_t t23 = (uint8_t)(GM_LD(void *, (((uint8_t *)t22) + 24)) != 0);
            if (!t23) {
                goto gm_lb2;
            }
            void * t24 = GM_LD(void *, (((uint8_t *)t22) + 24));
            gm_l2 = t24;
            void * t25 = gm_l0;
            void * t26 = gm_l2;
            gm_b0_1 t27 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t28 = gm_l0;
    void * t29 = gm_l1;
    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 40));
    gm_b0_1 t31 = gm_f_tuple_value_56nq2ek((void *)NULL, cx, NULL, t28, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t32 = gm_l0;
    void * t33 = gm_l1;
    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 40));
    gm_b0_1 t35 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t32, t34);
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
__attribute__((aligned(4))) uint8_t gm_f_block_like_anvvkfo(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_block_like_anvvkfo F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    uint64_t gm_l3; /* i */
    gm_t9qkh0rsooc8d gm_l4; /* k */
    gm_t9qkh0rsooc8d gm_l5; /* p */
    gm_t9qkh0rsooc8d gm_l6; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint32_t t13 = gm_l2;
    uint8_t t14 = ((t13 == ((uint32_t)0ULL)));
    if (t14) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t15 = gm_l0;
        uint32_t t16 = gm_l2;
        uint32_t r17; bool o18 = __builtin_sub_overflow(t16, ((uint32_t)1ULL), &r17);
        if (o18) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 105, 29);
        uint32_t t19 = r17;
        uint8_t t20 = gm_f_char_at_nuv0073(t15, t19);
        uint8_t t21 = (!(t20 == ((uint8_t)125ULL)));
        gm_l7 = t21;
    }
    uint8_t t22 = gm_l7;
    if (t22) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t23 = gm_l0;
    uint32_t t24 = gm_l1;
    uint64_t t25 = gm_f_tok_from_s55b0sq(t23, t24);
    gm_l3 = t25;
    uint64_t t26 = gm_l3;
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 24) + 8));
    uint8_t t29 = (t26 >= t28);
    if (t29) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 24));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 24) + 8));
    uint64_t t33 = gm_l3;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcln40udu15m5c, 108, 11);
    {
        {
            uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 48) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)2ULL));
            if (!t35) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t36 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t31) + (uintptr_t)t33 * 48) + 8));
            gm_l4 = t36;
            gm_t9qkh0rsooc8d t37 = gm_l4;
            gm_t9qkh0rsooc8d t38;
            GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)13ULL));
            gm_t9qkh0rsooc8d t39;
            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)17ULL));
            gm_t9qkh0rsooc8d t40;
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)30ULL));
            gm_t9qkh0rsooc8d t41;
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)12ULL));
            gm_t9qkh0rsooc8d t42;
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)31ULL));
            gm_t9qkh0rsooc8d t43;
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)29ULL));
            gm_t9rbkbpjtolar t44;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t44 + 0), t38);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t44 + 1), t39);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t44 + 2), t40);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t44 + 3), t41);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t44 + 4), t42);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t44 + 5), t43);
            uint8_t t45 = 0;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t44) + 0, ((uint8_t *)&t37))) t45 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t44) + 1, ((uint8_t *)&t37))) t45 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t44) + 2, ((uint8_t *)&t37))) t45 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t44) + 3, ((uint8_t *)&t37))) t45 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t44) + 4, ((uint8_t *)&t37))) t45 = 1;
            if (gm_eq2ceic3f8rp(((uint8_t *)&t44) + 5, ((uint8_t *)&t37))) t45 = 1;
            uint8_t t46 = (uint8_t)(t45);
            if (t46) {
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
            {
                {
                    gm_t9qkh0rsooc8d t47 = gm_l4;
                    gm_t9qkh0rsooc8d t48;
                    GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)4ULL));
                    gm_t9qkh0rsooc8d t49;
                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)8ULL));
                    gm_t0am46iohlpol t50;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 0), t48);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 1), t49);
                    uint8_t t51 = 0;
                    if (gm_eq2ceic3f8rp(((uint8_t *)&t50) + 0, ((uint8_t *)&t47))) t51 = 1;
                    if (gm_eq2ceic3f8rp(((uint8_t *)&t50) + 1, ((uint8_t *)&t47))) t51 = 1;
                    uint8_t t52 = (uint8_t)(t51);
                    if (!t52) {
                        goto gm_lb4;
                    }
                    uint64_t t53 = gm_l3;
                    uint64_t r54; bool o55 = __builtin_add_overflow(t53, ((uint64_t)1ULL), &r54);
                    if (o55) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 111, 45);
                    uint64_t t56 = r54;
                    void * t57 = gm_l0;
                    uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t57) + 24) + 8));
                    uint8_t t59 = (t56 < t58);
                    if (!t59) {
                        goto gm_lb4;
                    }
                    {
                        void * t60 = gm_l0;
                        void * t61 = GM_LD(void *, (((uint8_t *)t60) + 24));
                        uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 24) + 8));
                        uint64_t t63 = gm_l3;
                        uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
                        if (o65) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 111, 80);
                        uint64_t t66 = r64;
                        if ((uintptr_t)t66 >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)t66, t62, gm_srcln40udu15m5c, 111, 73);
                        gm_t9qkh0rsooc8d t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)66ULL));
                        uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t61) + (uintptr_t)t66 * 48) + 0));
                        uint8_t t69 = (uint8_t)(t68 == ((uint8_t)8ULL));
                        if (t69) {
                            gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t61) + (uintptr_t)t66 * 48) + 8));
                            t69 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t70), ((uint8_t *)&t67));
                        }
                        uint8_t t71 = (uint8_t)(t69);
                        gm_t3fcbuehh3bs2 t72 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t61) + (uintptr_t)t66 * 48));
                        gm_t3fcbuehh3bs2 t73;
                        GM_ST(uint8_t, (uint8_t *)&t73 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t73 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t73 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t73 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&t73 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t73 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t73 + 8), t67);
                        F.ret = t71;
                        goto gm_fret;
                    }
                }
gm_lb4:;
            }
gm_lb3:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t74 = GM_LD(uint8_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 48) + 0));
            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)8ULL));
            if (!t75) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t76 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t31) + (uintptr_t)t33 * 48) + 8));
            gm_l5 = t76;
            gm_t9qkh0rsooc8d t77 = gm_l5;
            uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&t77) + 0));
            uint8_t t79 = (uint8_t)((t78 == ((uint8_t)66ULL)));
            gm_t9qkh0rsooc8d t80;
            GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)66ULL));
            F.ret = t79;
            goto gm_fret;
        }
gm_lb5:;
        {
            uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t31) + (uintptr_t)t33 * 48) + 0));
            uint8_t t82 = (uint8_t)(t81 == ((uint8_t)0ULL));
            if (!t82) {
                goto gm_lb6;
            }
            {
                {
                    uint64_t t83 = gm_l3;
                    uint64_t r84; bool o85 = __builtin_add_overflow(t83, ((uint64_t)2ULL), &r84);
                    if (o85) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 117, 16);
                    uint64_t t86 = r84;
                    void * t87 = gm_l0;
                    uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t87) + 24) + 8));
                    uint8_t t89 = (t86 < t88);
                    if (!t89) {
                        goto gm_lb8;
                    }
                    {
                        void * t90 = gm_l0;
                        void * t91 = GM_LD(void *, (((uint8_t *)t90) + 24));
                        uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)t90) + 24) + 8));
                        uint64_t t93 = gm_l3;
                        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                        if (o95) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 117, 46);
                        uint64_t t96 = r94;
                        if ((uintptr_t)t96 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t96, t92, gm_srcln40udu15m5c, 117, 39);
                        gm_t9qkh0rsooc8d t97;
                        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)56ULL));
                        uint8_t t98 = GM_LD(uint8_t, ((((uint8_t *)t91) + (uintptr_t)t96 * 48) + 0));
                        uint8_t t99 = (uint8_t)(t98 == ((uint8_t)8ULL));
                        if (t99) {
                            gm_t9qkh0rsooc8d t100 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t91) + (uintptr_t)t96 * 48) + 8));
                            t99 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t100), ((uint8_t *)&t97));
                        }
                        uint8_t t101 = (uint8_t)(t99);
                        if (!t101) {
                            goto gm_lb8;
                        }
                    }
                    {
                        {
                            void * t102 = gm_l0;
                            void * t103 = GM_LD(void *, (((uint8_t *)t102) + 24));
                            uint64_t t104 = GM_LD(uint64_t, ((((uint8_t *)t102) + 24) + 8));
                            uint64_t t105 = gm_l3;
                            uint64_t r106; bool o107 = __builtin_add_overflow(t105, ((uint64_t)2ULL), &r106);
                            if (o107) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 118, 42);
                            uint64_t t108 = r106;
                            if ((uintptr_t)t108 >= (uintptr_t)(t104)) gm_trap_index((uintptr_t)t108, t104, gm_srcln40udu15m5c, 118, 35);
                            uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t103) + (uintptr_t)t108 * 48) + 0));
                            uint8_t t110 = (uint8_t)(t109 == ((uint8_t)2ULL));
                            if (!t110) {
                                goto gm_lb10;
                            }
                            gm_t9qkh0rsooc8d t111 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t103) + (uintptr_t)t108 * 48) + 8));
                            gm_l6 = t111;
                            gm_t9qkh0rsooc8d t112 = gm_l6;
                            gm_t9qkh0rsooc8d t113;
                            GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)30ULL));
                            gm_t9qkh0rsooc8d t114;
                            GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)12ULL));
                            gm_t9qkh0rsooc8d t115;
                            GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)31ULL));
                            gm_tk22flr9mh3ql t116;
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 0), t113);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 1), t114);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 2), t115);
                            uint8_t t117 = 0;
                            if (gm_eq2ceic3f8rp(((uint8_t *)&t116) + 0, ((uint8_t *)&t112))) t117 = 1;
                            if (gm_eq2ceic3f8rp(((uint8_t *)&t116) + 1, ((uint8_t *)&t112))) t117 = 1;
                            if (gm_eq2ceic3f8rp(((uint8_t *)&t116) + 2, ((uint8_t *)&t112))) t117 = 1;
                            uint8_t t118 = (uint8_t)(t117);
                            F.ret = t118;
                            goto gm_fret;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb6:;
        {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 108, 5);
    }
gm_lb1:;
    uint8_t t119 = gm_l8;
    F.ret = t119;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_block_oi00m6g(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_block_oi00m6g F;
    void * gm_l0; /* w */
    void * gm_l1; /* b */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    void * gm_l5; /* st */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l3;
                        gm_l4 = t12;
                        void * t13 = gm_l1;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 8) + 8));
                        uint64_t t16 = gm_l4;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcln40udu15m5c, 220, 16);
                        void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 144);
                        gm_l5 = t17;
                        void * t18 = gm_l0;
                        void * t19 = gm_l5;
                        gm_b0_1 t20 = gm_f_stmt_c52bbhg((void *)NULL, cx, NULL, t18, t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t21 = gm_l4;
                        uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                        if (o23) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 222, 12);
                        uint64_t t24 = r22;
                        void * t25 = gm_l1;
                        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
                        uint8_t t27 = (t24 < t26);
                        if (t27) {
                            void * t28 = gm_l0;
                            void * t29 = gm_l5;
                            uint32_t t30 = GM_LD(uint32_t, ((((uint8_t *)t29) + 128) + 4));
                            void * t31 = gm_l5;
                            uint32_t t32 = GM_LD(uint32_t, ((((uint8_t *)t31) + 128) + 8));
                            gm_b16_8 t33;
                            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_spod3tmkh25up));
                            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(1));
                            gm_b0_1 t34 = gm_f_separate_5puk0fl((void *)NULL, cx, NULL, t28, t30, t32, t33);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 219, 5);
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
extern __attribute__((aligned(4))) uint8_t gm_f_char_at_nuv0073(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_clauses_h2gudme(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_clauses_h2gudme F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* cs */
    gm_tl874t2atnlh3 gm_l2; /* whole */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 301u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_7s4om10((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l4 = t8;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l5;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t14 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t12) + (uintptr_t)t14 * 72), 72);
                        void * t15 = gm_l0;
                        void * t16 = GM_LD(void *, (((uint8_t *)&F.l6) + 48));
                        gm_b0_1 t17 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t15, t16);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t18 = (void *)((uint8_t *)&F.l3);
                        void * t19 = gm_l0;
                        uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)t19));
                        void * t21 = GM_LD(void *, (((uint8_t *)&F.l6) + 48));
                        uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)t21) + 80) + 4));
                        uint32_t t23 = GM_LD(uint32_t, ((((uint8_t *)&F.l6) + 56) + 8));
                        gm_tl874t2atnlh3 t24;
                        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t20);
                        GM_ST(uint32_t, ((uint8_t *)&t24 + 4), t22);
                        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), t23);
                        gm_b0_1 t25 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t18, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 557, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l5;
            uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
            uint64_t t29 = r27;
            gm_l5 = t29;
        }
    }
gm_lb1:;
    void * t30 = gm_l0;
    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sc8o4oaph9gbr));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(1));
    uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
    uint32_t r35; bool o36 = __builtin_sub_overflow(t34, ((uint32_t)1ULL), &r35);
    if (o36) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 561, 36);
    uint32_t t37 = r35;
    gm_b0_1 t38 = gm_f_list_items_mu72o7u((void *)NULL, cx, NULL, t30, t32, t33, t37);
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
inline __attribute__((aligned(4))) uint32_t gm_f_close_of_73afib1(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_close_of_73afib1 F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* from */
    uint64_t gm_l3; /* i */
    int32_t gm_l4; /* depth */
    GM_STACK_CHECK_SHALLOW(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t9 = gm_l0;
    uint32_t t10 = gm_l2;
    uint64_t t11 = gm_f_tok_from_s55b0sq(t9, t10);
    gm_l3 = t11;
    gm_l4 = ((int32_t)0LL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            void * t13 = gm_l0;
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t13) + 24) + 8));
            uint8_t t15 = (t12 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = gm_l0;
                void * t17 = GM_LD(void *, (((uint8_t *)t16) + 24));
                uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 24) + 8));
                uint64_t t19 = gm_l3;
                if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcln40udu15m5c, 459, 15);
                {
                    {
                        uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t17) + (uintptr_t)t19 * 48) + 0));
                        uint8_t t21 = (uint8_t)(t20 == ((uint8_t)8ULL));
                        if (!t21) {
                            goto gm_lb5;
                        }
                        uint8_t t22 = GM_LD(uint8_t, (((((uint8_t *)t17) + (uintptr_t)t19 * 48) + 8) + 0));
                        uint8_t t23 = (uint8_t)(t22 == ((uint8_t)66ULL));
                        if (!t23) {
                            goto gm_lb5;
                        }
                        int32_t t24 = gm_l4;
                        int32_t r25; bool o26 = __builtin_add_overflow(t24, ((int32_t)1LL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 460, 34);
                        int32_t t27 = r25;
                        gm_l4 = t27;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t17) + (uintptr_t)t19 * 48) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)8ULL));
                        if (!t29) {
                            goto gm_lb6;
                        }
                        uint8_t t30 = GM_LD(uint8_t, (((((uint8_t *)t17) + (uintptr_t)t19 * 48) + 8) + 0));
                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)67ULL));
                        if (!t31) {
                            goto gm_lb6;
                        }
                        int32_t t32 = gm_l4;
                        int32_t r33; bool o34 = __builtin_sub_overflow(t32, ((int32_t)1LL), &r33);
                        if (o34) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 462, 17);
                        int32_t t35 = r33;
                        gm_l4 = t35;
                        int32_t t36 = gm_l4;
                        uint8_t t37 = ((t36 == ((int32_t)0LL)));
                        if (t37) {
                            void * t38 = gm_l0;
                            void * t39 = GM_LD(void *, (((uint8_t *)t38) + 24));
                            uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t38) + 24) + 8));
                            uint64_t t41 = gm_l3;
                            if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srcln40udu15m5c, 463, 40);
                            uint32_t t42 = GM_LD(uint32_t, (((((uint8_t *)t39) + (uintptr_t)t41 * 48) + 32) + 4));
                            F.ret = t42;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        goto gm_lb4;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 459, 9);
                }
gm_lb4:;
                uint64_t t43 = gm_l3;
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 467, 9);
                uint64_t t46 = r44;
                gm_l3 = t46;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint32_t t47 = gm_l1;
    F.ret = t47;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_cond_vsfgk4q(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_cond_vsfgk4q F;
    void * gm_l0; /* w */
    void * gm_l1; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l6; /* value */
    void * gm_l7; /* e */
    GM_STACK_CHECK(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t10 = gm_l1;
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 80), 80);
                        {
                            {
                                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)&F.l4) + 8), 64);
                                void * t20 = GM_LD(void *, ((((uint8_t *)&F.l4) + 8) + 64));
                                gm_l6 = t20;
                                void * t21 = gm_l0;
                                void * t22 = (void *)((uint8_t *)&F.l5);
                                gm_b0_1 t23 = gm_f_pattern_hk1f5d6((void *)NULL, cx, NULL, t21, t22);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t24 = gm_l0;
                                void * t25 = gm_l6;
                                gm_b0_1 t26 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t24, t25);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
                                if (!t28) {
                                    goto gm_lb8;
                                }
                                void * t29 = GM_LD(void *, (((uint8_t *)&F.l4) + 8));
                                gm_l7 = t29;
                                void * t30 = gm_l0;
                                void * t31 = gm_l7;
                                gm_b0_1 t32 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t30, t31);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 276, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 275, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l3;
            uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
            uint64_t t36 = r34;
            gm_l3 = t36;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_constraints_k103lle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_constraints_k103lle F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* cs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t7 = gm_l1;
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
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t13 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t11) + (uintptr_t)t13 * 56), 56);
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, (((uint8_t *)&F.l4) + 32));
                        gm_b0_1 t16 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t14, t15);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 300, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t17 = gm_l3;
            uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)1ULL), &r18);
            uint64_t t20 = r18;
            gm_l3 = t20;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_expr_blad4f0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expr_blad4f0 F;
    void * gm_l1; /* e */
    void * gm_l2; /* l */
    void * gm_l5; /* s */
    void * gm_l6; /* u */
    gm_b16_8 gm_l7; /* attrs */
    void * gm_l8; /* inner */
    void * gm_l9; /* u */
    void * gm_l10; /* el */
    gm_b16_8 gm_l11; /* ps */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    void * gm_l16; /* r */
    void * gm_l17; /* d */
    void * gm_l18; /* f */
    void * gm_l20; /* x */
    void * gm_l21; /* s */
    void * gm_l22; /* h */
    void * gm_l23; /* fb */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    void * gm_l28; /* t */
    void * gm_l29; /* i */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    void * gm_l35; /* body */
    void * gm_l36; /* mx */
    void * gm_l37; /* wx */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    gm_th2lqbo77pvsc gm_l40; /* inst */
    gm_b16_8 gm_l41; /* es */
    void * gm_l42; /* on */
    void * gm_l43; /* fx */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    uint64_t gm_l46; /* i */
    gm_t3mf58gv9kf3n gm_l48; /* r */
    void * gm_l49; /* v */
    GM_STACK_CHECK(&F, 2683u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    void * gm_l50;
    gm_tvr28kgomlp0c gm_l51;
    {
        {
            {
                void * t74 = gm_l1;
                void * t75 = gm_f_left_operand_btdqo3d(t74);
                gm_l50 = t75;
                uint8_t t76 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l50)) != 0);
                if (!t76) {
                    goto gm_lb2;
                }
                void * t77 = GM_LD(void *, ((uint8_t *)&gm_l50));
                gm_l2 = t77;
                void * t78 = F.l0;
                void * t79 = gm_l2;
                gm_b0_1 t80 = gm_f_operand_oh0q4u1((void *)NULL, cx, NULL, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t81 = gm_l1;
        {
            {
                {
                    uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)14ULL));
                    if (!t83) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l3), ((((uint8_t *)t81) + 8) + 8), 64);
                    void * t84 = F.l0;
                    void * t85 = GM_LD(void *, ((uint8_t *)&F.l3));
                    gm_b0_1 t86 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            {
                                void * t87 = F.l0;
                                void * t88 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint32_t t89 = GM_LD(uint32_t, ((((uint8_t *)t88) + 80) + 8));
                                void * t90 = GM_LD(void *, (((uint8_t *)&F.l3) + 48));
                                uint32_t t91 = GM_LD(uint32_t, ((((uint8_t *)t90) + 80) + 4));
                                gm_t9qkh0rsooc8d t92;
                                GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)6ULL));
                                gm_f_keyword_in_va1ke7s((void *)&gm_l51, t87, t89, t91, t92);
                            }
                            uint8_t t93 = (uint8_t)((((uint8_t *)&gm_l51))[48] != 0);
                            if (!t93) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l51), 48);
                            }
                            void * t94 = F.l0;
                            uint32_t t95 = GM_LD(uint32_t, ((((uint8_t *)&F.l4) + 32) + 4));
                            uint32_t t96 = GM_LD(uint32_t, ((((uint8_t *)&F.l4) + 32) + 8));
                            gm_b16_8 t97;
                            GM_ST(void *, (uint8_t *)&t97, (void *)(gm_spi47lg4tr80j));
                            GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(2));
                            gm_b0_1 t98 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t94, t95, t96, t97);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                    }
gm_lb5:;
                    void * t99 = F.l0;
                    void * t100 = GM_LD(void *, (((uint8_t *)&F.l3) + 48));
                    gm_b0_1 t101 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t99, t100);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t102 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)16ULL));
                    if (!t103) {
                        goto gm_lb7;
                    }
                    void * t104 = F.l0;
                    void * t105 = gm_l1;
                    gm_tl874t2atnlh3 t106 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t105) + 80));
                    gm_b16_8 t107;
                    GM_ST(void *, (uint8_t *)&t107, (void *)(gm_sutpsdq7ir42q));
                    GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(46));
                    gm_b0_1 t108 = gm_f_note_k5lcdt9((void *)NULL, cx, NULL, t104, t106, t107);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)33ULL));
                    if (!t110) {
                        goto gm_lb8;
                    }
                    void * t111 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l5 = t111;
                    void * t112 = F.l0;
                    void * t113 = gm_l5;
                    gm_b0_1 t114 = gm_f_struct_lit_rrkubb1((void *)NULL, cx, NULL, t112, t113);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t115 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t116 = (uint8_t)(t115 == ((uint8_t)34ULL));
                    if (!t116) {
                        goto gm_lb9;
                    }
                    void * t117 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l6 = t117;
                    void * t118 = F.l0;
                    void * t119 = gm_l6;
                    gm_b0_1 t120 = gm_f_union_lit_if0cqi7((void *)NULL, cx, NULL, t118, t119, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
            }
            {
                {
                    uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)36ULL));
                    if (!t122) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t123 = GM_LD(gm_b16_8, ((((uint8_t *)t81) + 8) + 8));
                    gm_l7 = t123;
                    void * t124 = GM_LD(void *, (((((uint8_t *)t81) + 8) + 8) + 16));
                    gm_l8 = t124;
                    void * t125 = F.l0;
                    gm_b16_8 t126 = gm_l7;
                    gm_b16_8 t127 = GM_LD(gm_b16_8, ((uint8_t *)&t126));
                    gm_b0_1 t128 = gm_f_attrs_3vspdbj((void *)NULL, cx, NULL, t125, t127);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            void * t129 = gm_l8;
                            uint8_t t130 = GM_LD(uint8_t, ((((uint8_t *)t129) + 8) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)34ULL));
                            if (!t131) {
                                goto gm_lb12;
                            }
                            void * t132 = GM_LD(void *, ((((uint8_t *)t129) + 8) + 8));
                            gm_l9 = t132;
                            uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t134 = ((t133 == ((uint64_t)1ULL)));
                            if (!t134) {
                                goto gm_lb12;
                            }
                            void * t135 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t136)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t136, gm_srcln40udu15m5c, 340, 63);
                            gm_b16_8 t137 = GM_LD(gm_b16_8, (((uint8_t *)t135) + (uintptr_t)((uint64_t)0ULL) * 72));
                            gm_b16_8 t138;
                            GM_ST(void *, (uint8_t *)&t138, (void *)(gm_suuv0qpi4v4e4));
                            GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(7));
                            uint8_t t139 = (gm_eq0iqiubfm7e(((uint8_t *)&t137), ((uint8_t *)&t138)));
                            if (!t139) {
                                goto gm_lb12;
                            }
                            void * t140 = F.l0;
                            void * t141 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t142)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t142, gm_srcln40udu15m5c, 342, 27);
                            uint32_t t143 = GM_LD(uint32_t, (((((uint8_t *)t141) + (uintptr_t)((uint64_t)0ULL) * 72) + 56) + 4));
                            void * t144 = F.l0;
                            void * t145 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t146, gm_srcln40udu15m5c, 342, 57);
                            uint32_t t147 = GM_LD(uint32_t, (((((uint8_t *)t145) + (uintptr_t)((uint64_t)0ULL) * 72) + 56) + 8));
                            uint32_t t148 = gm_f_next_char_g8g8a6b(t144, t147);
                            gm_b16_8 t149;
                            GM_ST(void *, (uint8_t *)&t149, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t149 + 8, (uintptr_t)(0));
                            gm_b0_1 t150 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t140, t143, t148, t149);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t151 = F.l0;
                            void * t152 = gm_l9;
                            gm_b0_1 t153 = gm_f_union_lit_if0cqi7((void *)NULL, cx, NULL, t151, t152, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        void * t154 = F.l0;
                        void * t155 = gm_l8;
                        gm_b0_1 t156 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t154, t155);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb11:;
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    uint8_t t157 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t158 = (uint8_t)(t157 == ((uint8_t)35ULL));
                    if (!t158) {
                        goto gm_lb13;
                    }
                    void * t159 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l10 = t159;
                    {
                        {
                            void * t160 = gm_l10;
                            uint8_t t161 = (uint8_t)((((uint8_t *)t160))[16] != 0);
                            if (!t161) {
                                goto gm_lb15;
                            }
                            gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)t160));
                            gm_l11 = t162;
                            void * t163 = F.l0;
                            gm_b16_8 t164 = gm_l11;
                            gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                            gm_b0_1 t166 = gm_f_params_uaqp2ft((void *)NULL, cx, NULL, t163, t165);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                    }
gm_lb14:;
                    gm_trqfvmjtt4sij t167;
                    gm_f_list_7s4om10((void *)&t167, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l12 = t167;
                    void * t168 = gm_l10;
                    gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)t168) + 24));
                    gm_l13 = t169;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t171 = gm_l14;
                            uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t173 = (t171 < t172);
                            if (!t173) {
                                goto gm_lb16;
                            }
                            {
                                void * t174 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t176 = gm_l14;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l15), (((uint8_t *)t174) + (uintptr_t)t176 * 88), 88);
                                        void * t177 = F.l0;
                                        gm_b16_8 t178 = GM_LD(gm_b16_8, (((uint8_t *)&F.l15) + 40));
                                        gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                                        gm_b0_1 t180 = gm_f_params_uaqp2ft((void *)NULL, cx, NULL, t177, t179);
                                        if (gm_unw.kind) {
                                            goto gm_ll170;
                                        }
                                        {
                                            {
                                                uint8_t t181 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l15) + 56)) != 0);
                                                if (!t181) {
                                                    goto gm_lb22;
                                                }
                                                void * t182 = GM_LD(void *, (((uint8_t *)&F.l15) + 56));
                                                gm_l16 = t182;
                                                void * t183 = F.l0;
                                                void * t184 = gm_l16;
                                                gm_b0_1 t185 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t183, t184);
                                                if (gm_unw.kind) {
                                                    goto gm_ll170;
                                                }
                                                goto gm_lb21;
                                            }
gm_lb22:;
                                        }
gm_lb21:;
                                        {
                                            {
                                                uint8_t t186 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l15) + 64)) != 0);
                                                if (!t186) {
                                                    goto gm_lb24;
                                                }
                                                void * t187 = GM_LD(void *, (((uint8_t *)&F.l15) + 64));
                                                gm_l17 = t187;
                                                void * t188 = F.l0;
                                                void * t189 = gm_l17;
                                                gm_b0_1 t190 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t188, t189);
                                                if (gm_unw.kind) {
                                                    goto gm_ll170;
                                                }
                                                goto gm_lb23;
                                            }
gm_lb24:;
                                        }
gm_lb23:;
                                        void * t191 = (void *)((uint8_t *)&F.l12);
                                        gm_tl874t2atnlh3 t192 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l15) + 72));
                                        gm_b0_1 t193 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t191, t192);
                                        if (gm_unw.kind) {
                                            goto gm_ll170;
                                        }
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 351, 13);
                                }
gm_lb19:;
                            }
gm_lb18:;
                            uint64_t t194 = gm_l14;
                            uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                            uint64_t t197 = r195;
                            gm_l14 = t197;
                        }
                    }
                    goto gm_ls198;
gm_ll170:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb16; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb18; }
                    }
                    goto gm_lad;
gm_ls198:;
gm_lb16:;
                    void * t199 = F.l0;
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                    gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                    gm_b16_8 t202;
                    GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sc8o4oaph9gbr));
                    GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(1));
                    void * t203 = gm_l10;
                    uint32_t t204 = GM_LD(uint32_t, ((((uint8_t *)t203) + 40) + 8));
                    uint32_t r205; bool o206 = __builtin_sub_overflow(t204, ((uint32_t)1ULL), &r205);
                    if (o206) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 357, 44);
                    uint32_t t207 = r205;
                    gm_b0_1 t208 = gm_f_list_items_mu72o7u((void *)NULL, cx, NULL, t199, t201, t202, t207);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t209 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t210 = (uint8_t)(t209 == ((uint8_t)37ULL));
                    if (!t210) {
                        goto gm_lb25;
                    }
                    void * t211 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l18 = t211;
                    void * t212 = F.l0;
                    void * t213 = gm_l18;
                    void * t214 = (void *)((uint8_t *)t213);
                    gm_b0_1 t215 = gm_f_sig_6iqpe1t((void *)NULL, cx, NULL, t212, t214);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t216 = F.l0;
                    void * t217 = gm_l18;
                    gm_b16_8 t218 = GM_LD(gm_b16_8, (((uint8_t *)t217) + 72));
                    gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                    gm_b0_1 t220 = gm_f_constraints_k103lle((void *)NULL, cx, NULL, t216, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t221 = gm_l18;
                    {
                        {
                            uint8_t t222 = GM_LD(uint8_t, ((((uint8_t *)t221) + 88) + 0));
                            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)0ULL));
                            if (!t223) {
                                goto gm_lb27;
                            }
                            memmove(((uint8_t *)&F.l19), ((((uint8_t *)t221) + 88) + 8), 40);
                            void * t224 = F.l0;
                            void * t225 = (void *)((uint8_t *)&F.l19);
                            gm_b0_1 t226 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t224, t225);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        {
                            uint8_t t227 = GM_LD(uint8_t, ((((uint8_t *)t221) + 88) + 0));
                            uint8_t t228 = (uint8_t)(t227 == ((uint8_t)1ULL));
                            if (!t228) {
                                goto gm_lb28;
                            }
                            void * t229 = GM_LD(void *, ((((uint8_t *)t221) + 88) + 8));
                            gm_l20 = t229;
                            void * t230 = F.l0;
                            void * t231 = gm_l20;
                            gm_b0_1 t232 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t230, t231);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb26;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 362, 13);
                    }
gm_lb26:;
                    goto gm_lb3;
                }
gm_lb25:;
                {
                    uint8_t t233 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t234 = (uint8_t)(t233 == ((uint8_t)31ULL));
                    if (!t234) {
                        goto gm_lb29;
                    }
                    void * t235 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l21 = t235;
                    void * t236 = F.l0;
                    void * t237 = gm_l21;
                    gm_b0_1 t238 = gm_f_sig_6iqpe1t((void *)NULL, cx, NULL, t236, t237);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb29:;
                {
                    uint8_t t239 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t240 = (uint8_t)(t239 == ((uint8_t)38ULL));
                    if (!t240) {
                        goto gm_lb30;
                    }
                    void * t241 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l22 = t241;
                    void * t242 = F.l0;
                    void * t243 = gm_l22;
                    void * t244 = GM_LD(void *, ((uint8_t *)t243));
                    gm_b0_1 t245 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t242, t244);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t246 = F.l0;
                    void * t247 = gm_l22;
                    gm_b16_8 t248 = GM_LD(gm_b16_8, (((uint8_t *)t247) + 8));
                    gm_b16_8 t249 = GM_LD(gm_b16_8, ((uint8_t *)&t248));
                    void * t250 = gm_l22;
                    gm_tl874t2atnlh3 t251 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t250) + 24));
                    gm_b0_1 t252 = gm_f_clauses_h2gudme((void *)NULL, cx, NULL, t246, t249, t251);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t253 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t254 = (uint8_t)(t253 == ((uint8_t)40ULL));
                    if (!t254) {
                        goto gm_lb31;
                    }
                    void * t255 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l23 = t255;
                    void * t256 = gm_l23;
                    gm_b16_8 t257 = GM_LD(gm_b16_8, (((uint8_t *)t256) + 24));
                    gm_l24 = t257;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t259 = gm_l25;
                            uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t261 = (t259 < t260);
                            if (!t261) {
                                goto gm_lb32;
                            }
                            {
                                void * t262 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t264 = gm_l25;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l26), (((uint8_t *)t262) + (uintptr_t)t264 * 144), 144);
                                        void * t265 = F.l0;
                                        gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                        gm_b16_8 t267 = GM_LD(gm_b16_8, ((uint8_t *)&t266));
                                        gm_b0_1 t268 = gm_f_attrs_3vspdbj((void *)NULL, cx, NULL, t265, t267);
                                        if (gm_unw.kind) {
                                            goto gm_ll258;
                                        }
                                        {
                                            {
                                                uint8_t t269 = GM_LD(uint8_t, ((((uint8_t *)&F.l26) + 16) + 0));
                                                uint8_t t270 = (uint8_t)(t269 == ((uint8_t)0ULL));
                                                if (!t270) {
                                                    goto gm_lb38;
                                                }
                                                memmove(((uint8_t *)&F.l27), (((((uint8_t *)&F.l26) + 16) + 8) + 32), 72);
                                                void * t271 = F.l0;
                                                void * t272 = (void *)((uint8_t *)&F.l27);
                                                gm_b0_1 t273 = gm_f_sig_6iqpe1t((void *)NULL, cx, NULL, t271, t272);
                                                if (gm_unw.kind) {
                                                    goto gm_ll258;
                                                }
                                                goto gm_lb37;
                                            }
gm_lb38:;
                                            {
                                                uint8_t t274 = GM_LD(uint8_t, ((((uint8_t *)&F.l26) + 16) + 0));
                                                uint8_t t275 = (uint8_t)(t274 == ((uint8_t)1ULL));
                                                if (!t275) {
                                                    goto gm_lb39;
                                                }
                                                void * t276 = GM_LD(void *, (((((uint8_t *)&F.l26) + 16) + 8) + 32));
                                                gm_l28 = t276;
                                                void * t277 = F.l0;
                                                void * t278 = gm_l28;
                                                gm_b0_1 t279 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t277, t278);
                                                if (gm_unw.kind) {
                                                    goto gm_ll258;
                                                }
                                                goto gm_lb37;
                                            }
gm_lb39:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 375, 17);
                                        }
gm_lb37:;
                                        goto gm_lb35;
                                    }
gm_lb36:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 373, 13);
                                }
gm_lb35:;
                            }
gm_lb34:;
                            uint64_t t280 = gm_l25;
                            uint64_t r281; bool o282 = __builtin_add_overflow(t280, ((uint64_t)1ULL), &r281);
                            uint64_t t283 = r281;
                            gm_l25 = t283;
                        }
                    }
                    goto gm_ls284;
gm_ll258:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb32; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb34; }
                    }
                    goto gm_lad;
gm_ls284:;
gm_lb32:;
                    goto gm_lb3;
                }
gm_lb31:;
                {
                    uint8_t t285 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t286 = (uint8_t)(t285 == ((uint8_t)41ULL));
                    if (!t286) {
                        goto gm_lb40;
                    }
                    void * t287 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l29 = t287;
                    void * t288 = gm_l29;
                    gm_b16_8 t289 = GM_LD(gm_b16_8, ((uint8_t *)t288));
                    gm_l30 = t289;
                    gm_l31 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t291 = gm_l31;
                            uint64_t t292 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint8_t t293 = (t291 < t292);
                            if (!t293) {
                                goto gm_lb41;
                            }
                            {
                                void * t294 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                uint64_t t296 = gm_l31;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l32), (((uint8_t *)t294) + (uintptr_t)t296 * 72), 72);
                                        void * t297 = F.l0;
                                        void * t298 = (void *)((uint8_t *)&F.l32);
                                        gm_b0_1 t299 = gm_f_cond_vsfgk4q((void *)NULL, cx, NULL, t297, t298);
                                        if (gm_unw.kind) {
                                            goto gm_ll290;
                                        }
                                        void * t300 = F.l0;
                                        void * t301 = (void *)(((uint8_t *)&F.l32) + 32);
                                        gm_b0_1 t302 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t300, t301);
                                        if (gm_unw.kind) {
                                            goto gm_ll290;
                                        }
                                        goto gm_lb44;
                                    }
gm_lb45:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 382, 13);
                                }
gm_lb44:;
                            }
gm_lb43:;
                            uint64_t t303 = gm_l31;
                            uint64_t r304; bool o305 = __builtin_add_overflow(t303, ((uint64_t)1ULL), &r304);
                            uint64_t t306 = r304;
                            gm_l31 = t306;
                        }
                    }
                    goto gm_ls307;
gm_ll290:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb41; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb43; }
                    }
                    goto gm_lad;
gm_ls307:;
gm_lb41:;
                    {
                        {
                            void * t308 = gm_l29;
                            uint8_t t309 = (uint8_t)(((((uint8_t *)t308) + 16))[48] != 0);
                            if (!t309) {
                                goto gm_lb47;
                            }
                            memmove(((uint8_t *)&F.l33), (((uint8_t *)t308) + 16), 48);
                            {
                                {
                                    uint8_t t310 = GM_LD(uint8_t, (((uint8_t *)&F.l33) + 0));
                                    uint8_t t311 = (uint8_t)(t310 == ((uint8_t)0ULL));
                                    if (!t311) {
                                        goto gm_lb49;
                                    }
                                    memmove(((uint8_t *)&F.l34), (((uint8_t *)&F.l33) + 8), 40);
                                    void * t312 = F.l0;
                                    void * t313 = (void *)((uint8_t *)&F.l34);
                                    gm_b0_1 t314 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t312, t313);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb48;
                                }
gm_lb49:;
                                {
                                    uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&F.l33) + 0));
                                    uint8_t t316 = (uint8_t)(t315 == ((uint8_t)1ULL));
                                    if (!t316) {
                                        goto gm_lb50;
                                    }
                                    void * t317 = GM_LD(void *, ((((uint8_t *)&F.l33) + 8) + 32));
                                    gm_l35 = t317;
                                    void * t318 = F.l0;
                                    void * t319 = gm_l35;
                                    gm_b0_1 t320 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t318, t319);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb48;
                                }
gm_lb50:;
                                gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 387, 17);
                            }
gm_lb48:;
                            goto gm_lb46;
                        }
gm_lb47:;
                    }
gm_lb46:;
                    goto gm_lb3;
                }
gm_lb40:;
            }
            {
                {
                    uint8_t t321 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t322 = (uint8_t)(t321 == ((uint8_t)42ULL));
                    if (!t322) {
                        goto gm_lb51;
                    }
                    void * t323 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l36 = t323;
                    void * t324 = F.l0;
                    void * t325 = gm_l36;
                    void * t326 = GM_LD(void *, ((uint8_t *)t325));
                    gm_b0_1 t327 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t324, t326);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t328 = F.l0;
                    void * t329 = gm_l36;
                    gm_b16_8 t330 = GM_LD(gm_b16_8, (((uint8_t *)t329) + 8));
                    gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
                    void * t332 = gm_l36;
                    uint32_t t333 = GM_LD(uint32_t, ((((uint8_t *)t332) + 24) + 8));
                    uint32_t r334; bool o335 = __builtin_sub_overflow(t333, ((uint32_t)1ULL), &r334);
                    if (o335) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 395, 29);
                    uint32_t t336 = r334;
                    gm_b0_1 t337 = gm_f_arms_mispnl2((void *)NULL, cx, NULL, t328, t331, t336);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb51:;
                {
                    uint8_t t338 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t339 = (uint8_t)(t338 == ((uint8_t)43ULL));
                    if (!t339) {
                        goto gm_lb52;
                    }
                    void * t340 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l37 = t340;
                    void * t341 = F.l0;
                    void * t342 = gm_l37;
                    gm_b16_8 t343 = GM_LD(gm_b16_8, (((uint8_t *)t342) + 40));
                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&t343));
                    gm_b0_1 t345 = gm_f_exprs_7tc67hd((void *)NULL, cx, NULL, t341, t344);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t346 = gm_l37;
                    gm_b16_8 t347 = GM_LD(gm_b16_8, (((uint8_t *)t346) + 56));
                    gm_l38 = t347;
                    gm_l39 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t349 = gm_l39;
                            uint64_t t350 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                            uint8_t t351 = (t349 < t350);
                            if (!t351) {
                                goto gm_lb53;
                            }
                            {
                                void * t352 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                uint64_t t354 = gm_l39;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l40), (((uint8_t *)t352) + (uintptr_t)t354 * 24), 24);
                                        {
                                            {
                                                uint8_t t355 = (uint8_t)((((uint8_t *)&gm_l40))[16] != 0);
                                                if (!t355) {
                                                    goto gm_lb59;
                                                }
                                                gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l40));
                                                gm_l41 = t356;
                                                void * t357 = F.l0;
                                                gm_b16_8 t358 = gm_l41;
                                                gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)&t358));
                                                gm_b0_1 t360 = gm_f_exprs_7tc67hd((void *)NULL, cx, NULL, t357, t359);
                                                if (gm_unw.kind) {
                                                    goto gm_ll348;
                                                }
                                                goto gm_lb58;
                                            }
gm_lb59:;
                                        }
gm_lb58:;
                                        goto gm_lb56;
                                    }
gm_lb57:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 399, 13);
                                }
gm_lb56:;
                            }
gm_lb55:;
                            uint64_t t361 = gm_l39;
                            uint64_t r362; bool o363 = __builtin_add_overflow(t361, ((uint64_t)1ULL), &r362);
                            uint64_t t364 = r362;
                            gm_l39 = t364;
                        }
                    }
                    goto gm_ls365;
gm_ll348:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb53; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb55; }
                    }
                    goto gm_lad;
gm_ls365:;
gm_lb53:;
                    {
                        {
                            void * t366 = gm_l37;
                            uint8_t t367 = (uint8_t)(GM_LD(void *, (((uint8_t *)t366) + 72)) != 0);
                            if (!t367) {
                                goto gm_lb61;
                            }
                            void * t368 = GM_LD(void *, (((uint8_t *)t366) + 72));
                            gm_l42 = t368;
                            void * t369 = F.l0;
                            void * t370 = gm_l42;
                            gm_b0_1 t371 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t369, t370);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb60;
                        }
gm_lb61:;
                    }
gm_lb60:;
                    void * t372 = F.l0;
                    void * t373 = gm_l37;
                    void * t374 = (void *)(((uint8_t *)t373) + 80);
                    gm_b0_1 t375 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t372, t374);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb52:;
            }
            {
                {
                    uint8_t t376 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t377 = (uint8_t)(t376 == ((uint8_t)44ULL));
                    if (!t377) {
                        goto gm_lb62;
                    }
                    void * t378 = GM_LD(void *, ((((uint8_t *)t81) + 8) + 8));
                    gm_l43 = t378;
                    gm_l45 = ((uint64_t)0ULL);
                    void * t379 = gm_l43;
                    uint64_t t380 = GM_LD(uint64_t, ((((uint8_t *)t379) + 40) + 8));
                    gm_l44 = t380;
                    {
                        for (;;) {
                            uint64_t t382 = gm_l45;
                            uint64_t t383 = gm_l44;
                            uint8_t t384 = (t382 < t383);
                            if (!t384) {
                                goto gm_lb63;
                            }
                            {
                                {
                                    {
                                        uint64_t t385 = gm_l45;
                                        gm_l46 = t385;
                                        void * t386 = F.l0;
                                        void * t387 = gm_l43;
                                        void * t388 = GM_LD(void *, (((uint8_t *)t387) + 40));
                                        uint64_t t389 = GM_LD(uint64_t, ((((uint8_t *)t387) + 40) + 8));
                                        uint64_t t390 = gm_l46;
                                        if ((uintptr_t)t390 >= (uintptr_t)(t389)) gm_trap_index((uintptr_t)t390, t389, gm_srcln40udu15m5c, 406, 50);
                                        void * t391 = (void *)(((uint8_t *)t388) + (uintptr_t)t390 * 64);
                                        gm_b0_1 t392 = gm_f_pattern_hk1f5d6((void *)NULL, cx, NULL, t386, t391);
                                        if (gm_unw.kind) {
                                            goto gm_ll381;
                                        }
                                        goto gm_lb66;
                                    }
gm_lb67:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 406, 13);
                                }
gm_lb66:;
                            }
gm_lb65:;
                            uint64_t t393 = gm_l45;
                            uint64_t r394; bool o395 = __builtin_add_overflow(t393, ((uint64_t)1ULL), &r394);
                            uint64_t t396 = r394;
                            gm_l45 = t396;
                        }
                    }
                    goto gm_ls397;
gm_ll381:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb63; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb65; }
                    }
                    goto gm_lad;
gm_ls397:;
gm_lb63:;
                    void * t398 = F.l0;
                    void * t399 = gm_l43;
                    void * t400 = GM_LD(void *, (((uint8_t *)t399) + 56));
                    gm_b0_1 t401 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t398, t400);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t402 = F.l0;
                    void * t403 = gm_l43;
                    void * t404 = (void *)(((uint8_t *)t403) + 64);
                    gm_b0_1 t405 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t402, t404);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb62:;
                {
                    uint8_t t406 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t407 = (uint8_t)(t406 == ((uint8_t)45ULL));
                    if (!t407) {
                        goto gm_lb68;
                    }
                    memmove(((uint8_t *)&F.l47), ((((uint8_t *)t81) + 8) + 8), 40);
                    void * t408 = F.l0;
                    void * t409 = (void *)((uint8_t *)&F.l47);
                    gm_b0_1 t410 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t408, t409);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb68:;
                {
                    uint8_t t411 = GM_LD(uint8_t, ((((uint8_t *)t81) + 8) + 0));
                    uint8_t t412 = (uint8_t)(t411 == ((uint8_t)49ULL));
                    if (!t412) {
                        goto gm_lb69;
                    }
                    gm_t3mf58gv9kf3n t413 = GM_LD(gm_t3mf58gv9kf3n, ((((uint8_t *)t81) + 8) + 8));
                    gm_l48 = t413;
                    void * t414 = F.l0;
                    void * t415 = gm_l1;
                    uint32_t t416 = GM_LD(uint32_t, ((((uint8_t *)t415) + 80) + 4));
                    uint32_t r417; bool o418 = __builtin_add_overflow(t416, ((uint32_t)6ULL), &r417);
                    if (o418) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 413, 23);
                    uint32_t t419 = r417;
                    void * t420 = GM_LD(void *, ((uint8_t *)&gm_l48));
                    uint32_t t421 = GM_LD(uint32_t, ((((uint8_t *)t420) + 80) + 4));
                    gm_b16_8 t422;
                    GM_ST(void *, (uint8_t *)&t422, (void *)(gm_smooaouqmm8dj));
                    GM_ST(uintptr_t, (uint8_t *)&t422 + 8, (uintptr_t)(1));
                    gm_b0_1 t423 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t414, t419, t421, t422);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t424 = F.l0;
                    void * t425 = GM_LD(void *, ((uint8_t *)&gm_l48));
                    gm_b0_1 t426 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t424, t425);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t427 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l48) + 8)) != 0);
                            if (!t427) {
                                goto gm_lb71;
                            }
                            void * t428 = GM_LD(void *, (((uint8_t *)&gm_l48) + 8));
                            gm_l49 = t428;
                            void * t429 = F.l0;
                            void * t430 = gm_l49;
                            gm_b0_1 t431 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t429, t430);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t432 = F.l0;
                            void * t433 = gm_l49;
                            uint32_t t434 = GM_LD(uint32_t, ((((uint8_t *)t433) + 80) + 8));
                            gm_b16_8 t435;
                            GM_ST(void *, (uint8_t *)&t435, (void *)(gm_s1asl1e1tvb0k));
                            GM_ST(uintptr_t, (uint8_t *)&t435 + 8, (uintptr_t)(1));
                            gm_b0_1 t436 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t432, t434, t435);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb70;
                        }
gm_lb71:;
                        void * t437 = F.l0;
                        void * t438 = GM_LD(void *, ((uint8_t *)&gm_l48));
                        uint32_t t439 = GM_LD(uint32_t, ((((uint8_t *)t438) + 80) + 8));
                        gm_b16_8 t440;
                        GM_ST(void *, (uint8_t *)&t440, (void *)(gm_s1asl1e1tvb0k));
                        GM_ST(uintptr_t, (uint8_t *)&t440 + 8, (uintptr_t)(1));
                        gm_b0_1 t441 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t437, t439, t440);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb70:;
                    goto gm_lb3;
                }
gm_lb69:;
            }
            {
                {
                    void * t442 = gm_l1;
                    gm_closure t443 = ((gm_closure){(void *)gm_f_fn_a71eo2p, (void *)&F.h, cx});
                    gm_f_for_each_child_tkrfoqu(t442, t443);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb72:;
                gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 329, 5);
            }
        }
gm_lb3:;
    }
    {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exprs_7tc67hd(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_exprs_7tc67hd F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* es */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l2 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint64_t t9 = gm_l2;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l3;
                        gm_l4 = t11;
                        void * t12 = gm_l0;
                        void * t13 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t15 = gm_l4;
                        void * t16 = (void *)(((uint8_t *)t13) + (uintptr_t)t15 * 96);
                        gm_b0_1 t17 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t12, t16);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 202, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l3;
            uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
            uint64_t t21 = r19;
            gm_l3 = t21;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_a71eo2p(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_enquse0(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_insert_0dabm9v(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_item_hb0q2u8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_item_hb0q2u8 F;
    void * gm_l0; /* w */
    void * gm_l1; /* it */
    void * gm_l4; /* h */
    gm_b16_8 gm_l5; /* ps */
    gm_b16_8 gm_l6; /* es */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 456u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t12 = gm_l0;
    void * t13 = gm_l1;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 40));
    gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
    gm_b0_1 t16 = gm_f_attrs_3vspdbj((void *)NULL, cx, NULL, t12, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t17 = gm_l1;
    {
        {
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t17) + 64) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
            if (!t19) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t17) + 64) + 8), 64);
            void * t20 = gm_l0;
            void * t21 = (void *)((uint8_t *)&F.l2);
            gm_b0_1 t22 = gm_f_binding_a49k958((void *)NULL, cx, NULL, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t17) + 64) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)1ULL));
            if (!t24) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t17) + 64) + 8), 64);
            void * t25 = gm_l0;
            void * t26 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t27 = gm_f_when_items_s4u6j1r((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t17) + 64) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)2ULL));
            if (!t29) {
                goto gm_lb4;
            }
            void * t30 = GM_LD(void *, ((((uint8_t *)t17) + 64) + 8));
            gm_l4 = t30;
            {
                {
                    void * t31 = gm_l4;
                    uint8_t t32 = (uint8_t)((((uint8_t *)t31))[16] != 0);
                    if (!t32) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)t31));
                    gm_l5 = t33;
                    void * t34 = gm_l0;
                    gm_b16_8 t35 = gm_l5;
                    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                    gm_b0_1 t37 = gm_f_params_uaqp2ft((void *)NULL, cx, NULL, t34, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            void * t38 = gm_l0;
            void * t39 = gm_l4;
            void * t40 = GM_LD(void *, (((uint8_t *)t39) + 24));
            gm_b0_1 t41 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t38, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t42 = gm_l0;
            void * t43 = gm_l4;
            void * t44 = GM_LD(void *, (((uint8_t *)t43) + 32));
            gm_b0_1 t45 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t42, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    void * t46 = gm_l4;
                    uint8_t t47 = (uint8_t)(((((uint8_t *)t46) + 40))[16] != 0);
                    if (!t47) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)t46) + 40));
                    gm_l6 = t48;
                    void * t49 = gm_l0;
                    gm_b16_8 t50 = gm_l6;
                    gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                    gm_b0_1 t52 = gm_f_exprs_7tc67hd((void *)NULL, cx, NULL, t49, t51);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            void * t53 = gm_l0;
            void * t54 = gm_l4;
            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t54) + 64));
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
            void * t57 = gm_l4;
            gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t57) + 80));
            gm_b0_1 t59 = gm_f_clauses_h2gudme((void *)NULL, cx, NULL, t53, t56, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)t17) + 64) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)3ULL));
            if (!t61) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&F.l7), ((((uint8_t *)t17) + 64) + 8), 88);
            void * t62 = gm_l0;
            void * t63 = (void *)(((uint8_t *)&F.l7) + 40);
            gm_b0_1 t64 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t62, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t17) + 64) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)4ULL));
            if (!t66) {
                goto gm_lb10;
            }
            void * t67 = GM_LD(void *, ((((uint8_t *)t17) + 64) + 8));
            gm_l8 = t67;
            void * t68 = gm_l0;
            void * t69 = gm_l8;
            gm_b0_1 t70 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t68, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 172, 5);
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
inline __attribute__((aligned(4))) void gm_f_keyword_in_va1ke7s(void *gm_out, void * a0, uint32_t a1, uint32_t a2, gm_t9qkh0rsooc8d a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_keyword_in_va1ke7s F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    gm_t9qkh0rsooc8d gm_l3; /* kw */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 308u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t5 = gm_l0;
    uint32_t t6 = gm_l1;
    uint64_t t7 = gm_f_tok_from_s55b0sq(t5, t6);
    gm_l4 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 24) + 8));
            uint8_t t11 = (t8 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 24));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 24) + 8));
            uint64_t t15 = gm_l4;
            if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcln40udu15m5c, 67, 30);
            uint32_t t16 = GM_LD(uint32_t, (((((uint8_t *)t13) + (uintptr_t)t15 * 48) + 32) + 4));
            uint32_t t17 = gm_l2;
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                {
                    void * t19 = gm_l0;
                    void * t20 = GM_LD(void *, (((uint8_t *)t19) + 24));
                    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 24) + 8));
                    uint64_t t22 = gm_l4;
                    if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srcln40udu15m5c, 68, 12);
                    gm_t9qkh0rsooc8d t23 = gm_l3;
                    uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t20) + (uintptr_t)t22 * 48) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
                    if (t25) {
                        gm_t9qkh0rsooc8d t26 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t20) + (uintptr_t)t22 * 48) + 8));
                        t25 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t26), ((uint8_t *)&t23));
                    }
                    uint8_t t27 = (uint8_t)(t25);
                    gm_t3fcbuehh3bs2 t28 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t20) + (uintptr_t)t22 * 48));
                    gm_t3fcbuehh3bs2 t29;
                    GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t29 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t29 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t29 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)2ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 8), t23);
                    if (t27) {
                        void * t30 = gm_l0;
                        void * t31 = GM_LD(void *, (((uint8_t *)t30) + 24));
                        uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 24) + 8));
                        uint64_t t33 = gm_l4;
                        if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srcln40udu15m5c, 68, 52);
                        gm_tm4pc0emhrv1g t34 = GM_LD(gm_tm4pc0emhrv1g, (((uint8_t *)t31) + (uintptr_t)t33 * 48));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tvr28kgomlp0c *)gm_out) + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tvr28kgomlp0c *)gm_out) + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tvr28kgomlp0c *)gm_out) + 52, 0);
                        GM_ST(gm_tm4pc0emhrv1g, ((uint8_t *)&(*(gm_tvr28kgomlp0c *)gm_out)), t34);
                        ((uint8_t *)&(*(gm_tvr28kgomlp0c *)gm_out))[48] = 1;
                        goto gm_fdone;
                    }
                }
                uint64_t t35 = gm_l4;
                uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)1ULL), &r36);
                if (o37) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 69, 9);
                uint64_t t38 = r36;
                gm_l4 = t38;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    memset(&(*(gm_tvr28kgomlp0c *)gm_out), 0, sizeof (*(gm_tvr28kgomlp0c *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tvr28kgomlp0c gm_f_keyword_in_va1ke7s_c(void * a0, uint32_t a1, uint32_t a2, gm_t9qkh0rsooc8d a3) { gm_tvr28kgomlp0c gm_r; gm_f_keyword_in_va1ke7s(&gm_r, a0, a1, a2, a3); return gm_r; }
inline __attribute__((aligned(4))) void * gm_f_left_operand_btdqo3d(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_left_operand_btdqo3d F;
    void * gm_l0; /* e */
    void * gm_l1; /* lhs */
    void * gm_l3; /* base */
    void * gm_l4; /* base */
    void * gm_l5; /* base */
    void * gm_l6; /* base */
    void * gm_l7; /* base */
    void * gm_l8; /* callee */
    gm_tao63pk3r18v5 gm_l9; /* sl */
    GM_STACK_CHECK_SHALLOW(&F, 250u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l10;
    void * t15 = gm_l0;
    {
        {
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)13ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, (((((uint8_t *)t15) + 8) + 8) + 8));
            gm_l1 = t18;
            void * t19 = gm_l1;
            gm_l10 = t19;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)14ULL));
            if (!t21) {
                goto gm_lb3;
            }
            memmove(((uint8_t *)&F.l2), ((((uint8_t *)t15) + 8) + 8), 64);
            void * t22 = GM_LD(void *, ((uint8_t *)&F.l2));
            gm_l10 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                {
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)23ULL));
                    if (!t24) {
                        goto gm_lb6;
                    }
                    void * t25 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
                    gm_l3 = t25;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
                    uint8_t t27 = (uint8_t)(t26 == ((uint8_t)24ULL));
                    if (!t27) {
                        goto gm_lb7;
                    }
                    void * t28 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
                    gm_l3 = t28;
                    goto gm_lb5;
                }
gm_lb7:;
                {
                    uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)21ULL));
                    if (!t30) {
                        goto gm_lb8;
                    }
                    void * t31 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
                    gm_l3 = t31;
                    goto gm_lb5;
                }
gm_lb8:;
                {
                    uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)17ULL));
                    if (!t33) {
                        goto gm_lb9;
                    }
                    void * t34 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
                    gm_l3 = t34;
                    goto gm_lb5;
                }
gm_lb9:;
                {
                    uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)19ULL));
                    if (!t36) {
                        goto gm_lb10;
                    }
                    void * t37 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
                    gm_l3 = t37;
                    goto gm_lb5;
                }
gm_lb10:;
                goto gm_lb4;
            }
gm_lb5:;
            void * t38 = gm_l3;
            gm_l10 = t38;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)20ULL));
            if (!t40) {
                goto gm_lb11;
            }
            void * t41 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
            gm_l8 = t41;
            void * t42 = gm_l8;
            gm_l10 = t42;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)22ULL));
            if (!t44) {
                goto gm_lb12;
            }
            memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t15) + 8) + 8), 32);
            void * t45 = GM_LD(void *, ((uint8_t *)&gm_l9));
            gm_l10 = t45;
            goto gm_lb1;
        }
gm_lb12:;
        {
            gm_l10 = ((void *)0);
            goto gm_lb1;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 312, 63);
    }
gm_lb1:;
    void * t46 = gm_l10;
    F.ret = t46;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_line_break_in_krjdh47(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_line_break_in_krjdh47 F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    uint32_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* <tmp> */
    uint32_t gm_l5; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t7 = gm_l1;
    gm_l4 = t7;
    uint32_t t8 = gm_l2;
    gm_l3 = t8;
    {
        for (;;) {
            uint32_t t9 = gm_l4;
            uint32_t t10 = gm_l3;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint32_t t12 = gm_l4;
                        gm_l5 = t12;
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 8));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 8) + 8));
                        uint32_t t16 = gm_l5;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcln40udu15m5c, 97, 12);
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)t16 * 1));
                        uint8_t t18 = ((t17 == ((uint8_t)10ULL)));
                        if (t18) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 96, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint32_t t19 = gm_l4;
            uint32_t r20; bool o21 = __builtin_add_overflow(t19, ((uint32_t)1ULL), &r20);
            uint32_t t22 = r20;
            gm_l4 = t22;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_list_items_mu72o7u(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint32_t a3) {
    struct gm_fr_list_items_mu72o7u F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* spans */
    gm_b16_8 gm_l2; /* sep */
    uint32_t gm_l3; /* close */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_tl874t2atnlh3 gm_l7; /* s */
    GM_STACK_CHECK(&F, 335u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkb8hpcqf70t1 gm_l8;
    gm_b16_8 t7 = gm_l1;
    gm_l4 = t7;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l5;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                uint64_t t11 = gm_l5;
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t14 = gm_l5;
                gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + (uintptr_t)t14 * 12));
                GM_ST(uint32_t, (uint8_t *)&gm_l8 + 20, 0);
                GM_ST(uint64_t, ((uint8_t *)&gm_l8 + 0), t11);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l8 + 8), t15);
                {
                    {
                        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                        gm_l6 = t16;
                        gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 8));
                        gm_l7 = t17;
                        uint64_t t18 = gm_l6;
                        uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
                        if (o20) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 156, 12);
                        uint64_t t21 = r19;
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t23 = (t21 < t22);
                        if (t23) {
                            void * t24 = gm_l0;
                            uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
                            gm_b16_8 t27 = gm_l2;
                            gm_b0_1 t28 = gm_f_separate_5puk0fl((void *)NULL, cx, NULL, t24, t25, t26, t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            gm_b16_8 t29 = gm_l2;
                            gm_b16_8 t30;
                            GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sc8o4oaph9gbr));
                            GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(1));
                            uint8_t t31 = (gm_eq0iqiubfm7e(((uint8_t *)&t29), ((uint8_t *)&t30)));
                            if (t31) {
                                void * t32 = gm_l0;
                                uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                                uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
                                uint32_t t35 = gm_l3;
                                gm_b0_1 t36 = gm_f_trail_74088qj((void *)NULL, cx, NULL, t32, t33, t34, t35);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 155, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l5;
            uint64_t r38; bool o39 = __builtin_add_overflow(t37, ((uint64_t)1ULL), &r38);
            uint64_t t40 = r38;
            gm_l5 = t40;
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
inline __attribute__((aligned(4))) void gm_f_new_walk_ogsq4g5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_new_walk_ogsq4g5 F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* text */
    void * gm_l2; /* lexed */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 491u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        gm_trqfvmjtt4sij t9;
        gm_f_list_lpokg1m((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t10;
        gm_f_list_jekodor((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t11;
        gm_f_list_dl2t337((void *)&t11, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5bqtiarpjd2p t12;
        GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t12 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t12 + 8), t8);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 24), t9);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 64), t10);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t12 + 104), t11);
        F.l3 = t12;
    }
    void * t13 = gm_l2;
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
    gm_l4 = t14;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l5;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t20 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t18) + (uintptr_t)t20 * 48), 48);
                        }
                        {
                            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                            uint8_t t22 = (uint8_t)(!(t21 == ((uint8_t)9ULL)));
                            gm_t3fcbuehh3bs2 t23 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l6));
                            gm_t3fcbuehh3bs2 t24;
                            GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t24 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t24 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t24 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)9ULL));
                            if (t22) {
                                void * t25 = (void *)(((uint8_t *)&F.l3) + 24);
                                gm_b0_1 t26 = gm_f_push_pnf14h1((void *)NULL, cx, NULL, t25, &(*(gm_tm4pc0emhrv1g *)((uint8_t *)&F.l6)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 29, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t27 = gm_l5;
            uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
            uint64_t t30 = r28;
            gm_l5 = t30;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 144);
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
__attribute__((aligned(4))) uint32_t gm_f_next_char_g8g8a6b(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_char_g8g8a6b F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* at */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* t */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 285u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint32_t t10 = gm_l1;
    uint64_t t11 = (uint64_t)t10;
    gm_l2 = t11;
    void * t12 = gm_l0;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 8));
    gm_l3 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l2;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t19 = gm_l2;
                uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)t19 * 1));
                gm_l4 = t20;
                uint8_t t21 = gm_l4;
                uint8_t t22 = ((t21 == ((uint8_t)32ULL)));
                if (t22) {
                    gm_l7 = ((uint8_t)1);
                } else {
                    uint8_t t23 = gm_l4;
                    uint8_t t24 = ((t23 == ((uint8_t)9ULL)));
                    gm_l7 = t24;
                }
                uint8_t t25 = gm_l7;
                if (t25) {
                    gm_l6 = ((uint8_t)1);
                } else {
                    uint8_t t26 = gm_l4;
                    uint8_t t27 = ((t26 == ((uint8_t)10ULL)));
                    gm_l6 = t27;
                }
                uint8_t t28 = gm_l6;
                if (t28) {
                    gm_l5 = ((uint8_t)1);
                } else {
                    uint8_t t29 = gm_l4;
                    uint8_t t30 = ((t29 == ((uint8_t)13ULL)));
                    gm_l5 = t30;
                }
                uint8_t t31 = gm_l5;
                if (t31) {
                    uint64_t t32 = gm_l2;
                    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                    if (o34) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 82, 13);
                    uint64_t t35 = r33;
                    gm_l2 = t35;
                } else {
                    {
                        {
                            uint8_t t36 = gm_l4;
                            uint8_t t37 = ((t36 == ((uint8_t)47ULL)));
                            if (!t37) {
                                goto gm_lb5;
                            }
                            uint64_t t38 = gm_l2;
                            uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                            if (o40) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 83, 32);
                            uint64_t t41 = r39;
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint8_t t43 = (t41 < t42);
                            if (!t43) {
                                goto gm_lb5;
                            }
                            void * t44 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t46 = gm_l2;
                            uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)1ULL), &r47);
                            if (o48) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 83, 52);
                            uint64_t t49 = r47;
                            if ((uintptr_t)t49 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t49, t45, gm_srcln40udu15m5c, 83, 50);
                            uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t44) + (uintptr_t)t49 * 1));
                            uint8_t t51 = ((t50 == ((uint8_t)47ULL)));
                            if (!t51) {
                                goto gm_lb5;
                            }
                            {
                                for (;;) {
                                    uint64_t t52 = gm_l2;
                                    uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint8_t t54 = (t52 < t53);
                                    if (!t54) {
                                        goto gm_lb6;
                                    }
                                    void * t55 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t57 = gm_l2;
                                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)t55) + (uintptr_t)t57 * 1));
                                    uint8_t t59 = (!(t58 == ((uint8_t)10ULL)));
                                    if (!t59) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint64_t t60 = gm_l2;
                                        uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                                        if (o62) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 84, 52);
                                        uint64_t t63 = r61;
                                        gm_l2 = t63;
                                    }
gm_lb8:;
                                }
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        goto gm_lb1;
                    }
gm_lb4:;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t64 = gm_l2;
    if (!((uint64_t)(t64) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcln40udu15m5c, 89, 12);
    uint32_t t65 = (uint32_t)t64;
    F.ret = t65;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_note_k5lcdt9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_operand_oh0q4u1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_operand_oh0q4u1 F;
    void * gm_l0; /* w */
    void * gm_l1; /* x */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    void * t17 = gm_l1;
    {
        {
            uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t17) + 8) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)41ULL));
            if (!t19) {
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
        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 306, 8);
    }
gm_lb1:;
    uint8_t t20 = gm_l6;
    if (t20) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t21 = gm_l1;
        {
            {
                uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)42ULL));
                if (!t23) {
                    goto gm_lb5;
                }
                gm_l7 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l7 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 306, 28);
        }
gm_lb4:;
        uint8_t t24 = gm_l7;
        gm_l5 = t24;
    }
    uint8_t t25 = gm_l5;
    if (t25) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t26 = gm_l1;
        {
            {
                uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
                uint8_t t28 = (uint8_t)(t27 == ((uint8_t)43ULL));
                if (!t28) {
                    goto gm_lb8;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb7;
            }
gm_lb8:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb7;
            }
gm_lb9:;
            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 306, 51);
        }
gm_lb7:;
        uint8_t t29 = gm_l8;
        gm_l4 = t29;
    }
    uint8_t t30 = gm_l4;
    if (t30) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t31 = gm_l1;
        {
            {
                uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t31) + 8) + 0));
                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)44ULL));
                if (!t33) {
                    goto gm_lb11;
                }
                gm_l9 = ((uint8_t)1);
                goto gm_lb10;
            }
gm_lb11:;
            {
                gm_l9 = ((uint8_t)0);
                goto gm_lb10;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 306, 73);
        }
gm_lb10:;
        uint8_t t34 = gm_l9;
        gm_l3 = t34;
    }
    uint8_t t35 = gm_l3;
    if (t35) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t36 = gm_l1;
        {
            {
                uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t36) + 8) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)45ULL));
                if (!t38) {
                    goto gm_lb14;
                }
                gm_l10 = ((uint8_t)1);
                goto gm_lb13;
            }
gm_lb14:;
            {
                gm_l10 = ((uint8_t)0);
                goto gm_lb13;
            }
gm_lb15:;
            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 306, 94);
        }
gm_lb13:;
        uint8_t t39 = gm_l10;
        gm_l2 = t39;
    }
    uint8_t t40 = gm_l2;
    if (t40) {
        void * t41 = gm_l0;
        void * t42 = gm_l1;
        uint32_t t43 = GM_LD(uint32_t, ((((uint8_t *)t42) + 80) + 4));
        void * t44 = gm_l1;
        uint32_t t45 = GM_LD(uint32_t, ((((uint8_t *)t44) + 80) + 8));
        gm_b0_1 t46 = gm_f_parenthesize_t59d2ef((void *)NULL, cx, NULL, t41, t43, t45);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_params_uaqp2ft(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_params_uaqp2ft F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* ps */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    void * gm_l5; /* t */
    void * gm_l6; /* d */
    GM_STACK_CHECK(&F, 187u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t11 = gm_l1;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t17 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t15) + (uintptr_t)t17 * 56), 56);
                        {
                            {
                                uint8_t t18 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l4) + 24)) != 0);
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                void * t19 = GM_LD(void *, (((uint8_t *)&F.l4) + 24));
                                gm_l5 = t19;
                                void * t20 = gm_l0;
                                void * t21 = gm_l5;
                                gm_b0_1 t22 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t20, t21);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            {
                                uint8_t t23 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l4) + 32)) != 0);
                                if (!t23) {
                                    goto gm_lb9;
                                }
                                void * t24 = GM_LD(void *, (((uint8_t *)&F.l4) + 32));
                                gm_l6 = t24;
                                void * t25 = gm_l0;
                                void * t26 = gm_l6;
                                gm_b0_1 t27 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t25, t26);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 287, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
            uint64_t t31 = r29;
            gm_l3 = t31;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_parenthesize_t59d2ef(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_pattern_hk1f5d6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_pattern_hk1f5d6 F;
    void * gm_l0; /* w */
    void * gm_l1; /* p */
    void * gm_l2; /* inner */
    void * gm_l3; /* inner */
    void * gm_l4; /* inner */
    gm_tagc77imt2chm gm_l5; /* pp */
    gm_b16_8 gm_l6; /* args */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    gm_b16_8 gm_l10; /* args */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    GM_STACK_CHECK(&F, 497u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t24 = gm_l1;
    {
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)2ULL));
            if (!t26) {
                goto gm_lb2;
            }
            void * t27 = gm_l0;
            void * t28 = gm_l1;
            uint32_t t29 = GM_LD(uint32_t, ((((uint8_t *)t28) + 48) + 4));
            uint8_t t30 = gm_f_char_at_nuv0073(t27, t29);
            uint8_t t31 = ((t30 == ((uint8_t)63ULL)));
            if (t31) {
                void * t32 = gm_l0;
                void * t33 = gm_l1;
                uint32_t t34 = GM_LD(uint32_t, ((((uint8_t *)t33) + 48) + 4));
                void * t35 = gm_l1;
                uint32_t t36 = GM_LD(uint32_t, ((((uint8_t *)t35) + 48) + 4));
                uint32_t r37; bool o38 = __builtin_add_overflow(t36, ((uint32_t)1ULL), &r37);
                if (o38) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 567, 76);
                uint32_t t39 = r37;
                gm_b16_8 t40;
                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(0));
                gm_b0_1 t41 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t32, t34, t39, t40);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)6ULL));
                    if (!t43) {
                        goto gm_lb5;
                    }
                    void * t44 = GM_LD(void *, ((((uint8_t *)t24) + 8) + 8));
                    gm_l2 = t44;
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t45 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t46 = (uint8_t)(t45 == ((uint8_t)7ULL));
                    if (!t46) {
                        goto gm_lb6;
                    }
                    void * t47 = GM_LD(void *, ((((uint8_t *)t24) + 8) + 8));
                    gm_l2 = t47;
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)8ULL));
                    if (!t49) {
                        goto gm_lb7;
                    }
                    void * t50 = GM_LD(void *, ((((uint8_t *)t24) + 8) + 8));
                    gm_l2 = t50;
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            void * t51 = gm_l0;
            void * t52 = gm_l2;
            gm_b0_1 t53 = gm_f_pattern_hk1f5d6((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)9ULL));
            if (!t55) {
                goto gm_lb8;
            }
            memmove(((uint8_t *)&gm_l5), ((((uint8_t *)t24) + 8) + 8), 32);
            {
                {
                    uint8_t t56 = (uint8_t)(((((uint8_t *)&gm_l5) + 8))[16] != 0);
                    if (!t56) {
                        goto gm_lb10;
                    }
                    gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                    gm_l6 = t57;
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    gm_l7 = t58;
                    {
                        for (;;) {
                            uint64_t t59 = gm_l8;
                            uint64_t t60 = gm_l7;
                            uint8_t t61 = (t59 < t60);
                            if (!t61) {
                                goto gm_lb11;
                            }
                            {
                                {
                                    {
                                        uint64_t t62 = gm_l8;
                                        gm_l9 = t62;
                                        void * t63 = gm_l0;
                                        void * t64 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t66 = gm_l9;
                                        void * t67 = (void *)((((uint8_t *)t64) + (uintptr_t)t66 * 120) + 40);
                                        gm_b0_1 t68 = gm_f_pattern_hk1f5d6((void *)NULL, cx, NULL, t63, t67);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 570, 13);
                                }
gm_lb14:;
                            }
gm_lb13:;
                            uint64_t t69 = gm_l8;
                            uint64_t r70; bool o71 = __builtin_add_overflow(t69, ((uint64_t)1ULL), &r70);
                            uint64_t t72 = r70;
                            gm_l8 = t72;
                        }
                    }
gm_lb11:;
                    goto gm_lb9;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t74 = (uint8_t)(t73 == ((uint8_t)10ULL));
            if (!t74) {
                goto gm_lb16;
            }
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((((uint8_t *)t24) + 8) + 8));
            gm_l10 = t75;
            gm_l12 = ((uint64_t)0ULL);
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            gm_l11 = t76;
            {
                for (;;) {
                    uint64_t t77 = gm_l12;
                    uint64_t t78 = gm_l11;
                    uint8_t t79 = (t77 < t78);
                    if (!t79) {
                        goto gm_lb17;
                    }
                    {
                        {
                            {
                                uint64_t t80 = gm_l12;
                                gm_l13 = t80;
                                void * t81 = gm_l0;
                                void * t82 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint64_t t84 = gm_l13;
                                void * t85 = (void *)((((uint8_t *)t82) + (uintptr_t)t84 * 120) + 40);
                                gm_b0_1 t86 = gm_f_pattern_hk1f5d6((void *)NULL, cx, NULL, t81, t85);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb20;
                            }
gm_lb21:;
                            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 572, 25);
                        }
gm_lb20:;
                    }
gm_lb19:;
                    uint64_t t87 = gm_l12;
                    uint64_t r88; bool o89 = __builtin_add_overflow(t87, ((uint64_t)1ULL), &r88);
                    uint64_t t90 = r88;
                    gm_l12 = t90;
                }
            }
gm_lb17:;
            goto gm_lb1;
        }
gm_lb16:;
        {
            goto gm_lb1;
        }
gm_lb22:;
        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 566, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_payload_6cvh3e1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_payload_6cvh3e1 F;
    void * gm_l0; /* w */
    void * gm_l1; /* v */
    void * gm_l2; /* p */
    gm_b16_8 gm_l3; /* elems */
    GM_STACK_CHECK(&F, 229u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    uint8_t gm_l5;
    {
        {
            void * t7 = gm_l2;
            uint8_t t8 = GM_LD(uint8_t, ((((uint8_t *)t7) + 8) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)10ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = GM_LD(gm_b16_8, ((((uint8_t *)t7) + 8) + 8));
            gm_l3 = t10;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = ((t11 == ((uint64_t)1ULL)));
            if (t12) {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_srcln40udu15m5c, 524, 60);
                {
                    {
                        uint8_t t15 = (uint8_t)(((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 144))[32] != 0);
                        if (t15) {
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
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 524, 60);
                }
gm_lb3:;
                uint8_t t16 = gm_l5;
                gm_l4 = t16;
            } else {
                gm_l4 = ((uint8_t)0);
            }
            uint8_t t17 = gm_l4;
            uint8_t t18 = (uint8_t)!t17;
            if (!t18) {
                goto gm_lb2;
            }
            void * t19 = gm_l0;
            void * t20 = gm_l1;
            uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t20) + 16) + 8));
            void * t22 = gm_l2;
            uint32_t t23 = GM_LD(uint32_t, ((((uint8_t *)t22) + 80) + 4));
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(0));
            gm_b0_1 t25 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t19, t21, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t26 = gm_l0;
    void * t27 = gm_l1;
    uint32_t t28 = GM_LD(uint32_t, ((((uint8_t *)t27) + 16) + 8));
    void * t29 = gm_l2;
    uint32_t t30 = GM_LD(uint32_t, ((((uint8_t *)t29) + 80) + 4));
    gm_b16_8 t31;
    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_smooaouqmm8dj));
    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
    gm_b0_1 t32 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t26, t28, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t33 = gm_l0;
    void * t34 = gm_l2;
    uint32_t t35 = GM_LD(uint32_t, ((((uint8_t *)t34) + 80) + 8));
    gm_b16_8 t36;
    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s1asl1e1tvb0k));
    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(1));
    gm_b0_1 t37 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t33, t35, t36);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_replace_tt12fj1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_b16_8 a3) {
    struct gm_fr_replace_tt12fj1 F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    gm_b16_8 gm_l3; /* text */
    uint64_t gm_l4; /* at */
    GM_STACK_CHECK(&F, 298u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 64) + 8));
    gm_l4 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l4;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, (((uint8_t *)t9) + 64));
            uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 64) + 8));
            uint64_t t12 = gm_l4;
            uint64_t r13; bool o14 = __builtin_sub_overflow(t12, ((uint64_t)1ULL), &r13);
            if (o14) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 41, 31);
            uint64_t t15 = r13;
            if ((uintptr_t)t15 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t15, t11, gm_srcln40udu15m5c, 41, 23);
            uint32_t t16 = GM_LD(uint32_t, ((((uint8_t *)t10) + (uintptr_t)t15 * 32) + 4));
            void * t17 = gm_l0;
            void * t18 = GM_LD(void *, (((uint8_t *)t17) + 64));
            uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 64) + 8));
            uint64_t t20 = gm_l4;
            uint64_t r21; bool o22 = __builtin_sub_overflow(t20, ((uint64_t)1ULL), &r21);
            if (o22) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 41, 56);
            uint64_t t23 = r21;
            if ((uintptr_t)t23 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t23, t19, gm_srcln40udu15m5c, 41, 48);
            uint32_t t24 = GM_LD(uint32_t, ((((uint8_t *)t18) + (uintptr_t)t23 * 32) + 8));
            gm_tcc1rq4n1avb2 t25;
            GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t16);
            GM_ST(uint32_t, ((uint8_t *)&t25 + 4), t24);
            uint32_t t26 = gm_l1;
            uint32_t t27 = gm_l2;
            gm_tcc1rq4n1avb2 t28;
            GM_ST(uint32_t, ((uint8_t *)&t28 + 0), t26);
            GM_ST(uint32_t, ((uint8_t *)&t28 + 4), t27);
            uint8_t t29 = (uint8_t)gm_lt8l669blqfv(((uint8_t *)&t28), ((uint8_t *)&t25));
            if (!t29) {
                goto gm_lb1;
            }
            {
                uint64_t t30 = gm_l4;
                uint64_t r31; bool o32 = __builtin_sub_overflow(t30, ((uint64_t)1ULL), &r31);
                if (o32) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 41, 86);
                uint64_t t33 = r31;
                gm_l4 = t33;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t34 = gm_l0;
    void * t35 = (void *)(((uint8_t *)t34) + 64);
    uint64_t t36 = gm_l4;
    void * t37 = gm_l0;
    uint32_t t38 = GM_LD(uint32_t, ((uint8_t *)t37));
    uint32_t t39 = gm_l1;
    uint32_t t40 = gm_l2;
    gm_tl874t2atnlh3 t41;
    GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t38);
    GM_ST(uint32_t, ((uint8_t *)&t41 + 4), t39);
    GM_ST(uint32_t, ((uint8_t *)&t41 + 8), t40);
    gm_b16_8 t42 = gm_l3;
    gm_tbgd14esf0jvi t43;
    GM_ST(uint32_t, (uint8_t *)&t43 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t43 + 0), t41);
    GM_ST(gm_b16_8, ((uint8_t *)&t43 + 16), t42);
    gm_b0_1 t44 = gm_f_insert_3ia1v1g((void *)NULL, cx, NULL, t35, t36, &t43);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_separate_5puk0fl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_b16_8 a3) {
    struct gm_fr_separate_5puk0fl F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    gm_b16_8 gm_l3; /* sep */
    uint32_t gm_l4; /* at */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l6;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l2;
    uint32_t t4 = gm_f_next_char_g8g8a6b(t2, t3);
    gm_l4 = t4;
    void * t5 = gm_l0;
    uint32_t t6 = gm_l4;
    uint8_t t7 = gm_f_char_at_nuv0073(t5, t6);
    gm_l5 = t7;
    uint8_t t8 = gm_l5;
    uint8_t t9 = ((t8 == ((uint8_t)59ULL)));
    if (t9) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint8_t t10 = gm_l5;
        uint8_t t11 = ((t10 == ((uint8_t)44ULL)));
        gm_l6 = t11;
    }
    uint8_t t12 = gm_l6;
    if (t12) {
        uint8_t t13 = gm_l5;
        void * t14 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t15, gm_srcln40udu15m5c, 133, 21);
        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t14) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t17 = (!(t13 == t16));
        if (t17) {
            void * t18 = gm_l0;
            uint32_t t19 = gm_l4;
            uint32_t t20 = gm_l4;
            uint32_t r21; bool o22 = __builtin_add_overflow(t20, ((uint32_t)1ULL), &r21);
            if (o22) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 133, 44);
            uint32_t t23 = r21;
            gm_b16_8 t24 = gm_l3;
            gm_b0_1 t25 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t18, t19, t23, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t26 = gm_l0;
    uint32_t t27 = gm_l1;
    uint32_t t28 = gm_l2;
    uint8_t t29 = gm_f_block_like_anvvkfo(t26, t27, t28);
    if (t29) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t30 = gm_l0;
    uint32_t t31 = gm_l2;
    gm_b16_8 t32 = gm_l3;
    gm_b0_1 t33 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t30, t31, t32);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sig_6iqpe1t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_sig_6iqpe1t F;
    void * gm_l0; /* w */
    void * gm_l1; /* s */
    void * gm_l2; /* r */
    gm_b16_8 gm_l3; /* es */
    GM_STACK_CHECK(&F, 186u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_params_uaqp2ft((void *)NULL, cx, NULL, t6, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t11 = gm_l1;
            uint8_t t12 = (uint8_t)(GM_LD(void *, (((uint8_t *)t11) + 24)) != 0);
            if (!t12) {
                goto gm_lb2;
            }
            void * t13 = GM_LD(void *, (((uint8_t *)t11) + 24));
            gm_l2 = t13;
            void * t14 = gm_l0;
            void * t15 = gm_l2;
            gm_b0_1 t16 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t17 = gm_l1;
            uint8_t t18 = (uint8_t)(((((uint8_t *)t17) + 32))[16] != 0);
            if (!t18) {
                goto gm_lb4;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 32));
            gm_l3 = t19;
            void * t20 = gm_l0;
            gm_b16_8 t21 = gm_l3;
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
            gm_b0_1 t23 = gm_f_exprs_7tc67hd((void *)NULL, cx, NULL, t20, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_c52bbhg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmt_c52bbhg F;
    void * gm_l0; /* w */
    void * gm_l1; /* st */
    gm_b16_8 gm_l2; /* attrs */
    gm_b16_8 gm_l4; /* places */
    void * gm_l5; /* value */
    void * gm_l6; /* e */
    void * gm_l7; /* body */
    void * gm_l8; /* ws */
    void * gm_l11; /* value */
    void * gm_l12; /* fallback */
    GM_STACK_CHECK(&F, 545u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t11 = gm_l1;
    {
        {
            uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = GM_LD(gm_b16_8, ((((uint8_t *)t11) + 8) + 8));
            gm_l2 = t14;
            memmove(((uint8_t *)&F.l3), (((((uint8_t *)t11) + 8) + 8) + 16), 64);
            void * t15 = gm_l0;
            gm_b16_8 t16 = gm_l2;
            gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&t16));
            gm_b0_1 t18 = gm_f_attrs_3vspdbj((void *)NULL, cx, NULL, t15, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t19 = gm_l0;
            void * t20 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t21 = gm_f_binding_a49k958((void *)NULL, cx, NULL, t19, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)1ULL));
            if (!t23) {
                goto gm_lb3;
            }
            gm_b16_8 t24 = GM_LD(gm_b16_8, ((((uint8_t *)t11) + 8) + 8));
            gm_l4 = t24;
            void * t25 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 24));
            gm_l5 = t25;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t27 = (t26 > ((uint64_t)1ULL));
            if (t27) {
                void * t28 = gm_l0;
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t30, gm_srcln40udu15m5c, 233, 48);
                uint32_t t31 = GM_LD(uint32_t, (((((uint8_t *)t29) + (uintptr_t)((uint64_t)0ULL) * 96) + 80) + 4));
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t r35; bool o36 = __builtin_sub_overflow(t34, ((uint64_t)1ULL), &r35);
                if (o36) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 233, 74);
                uint64_t t37 = r35;
                if ((uintptr_t)t37 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t37, t33, gm_srcln40udu15m5c, 233, 67);
                uint32_t t38 = GM_LD(uint32_t, (((((uint8_t *)t32) + (uintptr_t)t37 * 96) + 80) + 8));
                gm_b0_1 t39 = gm_f_parenthesize_t59d2ef((void *)NULL, cx, NULL, t28, t31, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t40 = gm_l0;
            gm_b16_8 t41 = gm_l4;
            gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
            gm_b0_1 t43 = gm_f_exprs_7tc67hd((void *)NULL, cx, NULL, t40, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t44 = gm_l0;
            void * t45 = gm_l5;
            gm_b0_1 t46 = gm_f_tuple_value_56nq2ek((void *)NULL, cx, NULL, t44, t45);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t47 = gm_l0;
            void * t48 = gm_l5;
            gm_b0_1 t49 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t47, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t51 = (uint8_t)(t50 == ((uint8_t)2ULL));
            if (!t51) {
                goto gm_lb4;
            }
            void * t52 = GM_LD(void *, ((((uint8_t *)t11) + 8) + 8));
            gm_l6 = t52;
            void * t53 = gm_l0;
            void * t54 = gm_l6;
            gm_b0_1 t55 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)3ULL));
            if (!t57) {
                goto gm_lb5;
            }
            void * t58 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 8));
            gm_l7 = t58;
            void * t59 = gm_l0;
            void * t60 = gm_l7;
            gm_b0_1 t61 = gm_f_stmt_c52bbhg((void *)NULL, cx, NULL, t59, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)4ULL));
            if (!t63) {
                goto gm_lb6;
            }
            void * t64 = GM_LD(void *, ((((uint8_t *)t11) + 8) + 8));
            gm_l8 = t64;
            void * t65 = gm_l0;
            void * t66 = gm_l8;
            gm_b0_1 t67 = gm_f_when_stmt_pbf8btb((void *)NULL, cx, NULL, t65, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)5ULL));
            if (!t69) {
                goto gm_lb7;
            }
            memmove(((uint8_t *)&F.l9), ((((uint8_t *)t11) + 8) + 8), 112);
            void * t70 = gm_l0;
            void * t71 = (void *)(((uint8_t *)&F.l9) + 40);
            gm_b0_1 t72 = gm_f_cond_vsfgk4q((void *)NULL, cx, NULL, t70, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t73 = gm_l0;
            void * t74 = (void *)(((uint8_t *)&F.l9) + 72);
            gm_b0_1 t75 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t77 = (uint8_t)(t76 == ((uint8_t)6ULL));
            if (!t77) {
                goto gm_lb8;
            }
            memmove(((uint8_t *)&F.l10), ((((uint8_t *)t11) + 8) + 8), 64);
            void * t78 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 64));
            gm_l11 = t78;
            void * t79 = GM_LD(void *, (((((uint8_t *)t11) + 8) + 8) + 72));
            gm_l12 = t79;
            void * t80 = gm_l0;
            void * t81 = (void *)((uint8_t *)&F.l10);
            gm_b0_1 t82 = gm_f_pattern_hk1f5d6((void *)NULL, cx, NULL, t80, t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t83 = gm_l0;
            void * t84 = gm_l11;
            gm_b0_1 t85 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t83, t84);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t86 = gm_l0;
            void * t87 = gm_l12;
            gm_b0_1 t88 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t86, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t11) + 8) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)7ULL));
            if (!t90) {
                goto gm_lb9;
            }
            memmove(((uint8_t *)&F.l13), ((((uint8_t *)t11) + 8) + 8), 40);
            void * t91 = gm_l0;
            void * t92 = (void *)((uint8_t *)&F.l13);
            gm_b0_1 t93 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t91, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 227, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_struct_lit_rrkubb1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_struct_lit_rrkubb1 F;
    void * gm_l0; /* w */
    void * gm_l1; /* s */
    gm_b16_8 gm_l2; /* ps */
    GM_STACK_CHECK(&F, 209u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = (uint8_t)((((uint8_t *)t4))[16] != 0);
            if (!t5) {
                goto gm_lb2;
            }
            gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)t4));
            gm_l2 = t6;
            void * t7 = gm_l0;
            gm_b16_8 t8 = gm_l2;
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
            gm_b0_1 t10 = gm_f_params_uaqp2ft((void *)NULL, cx, NULL, t7, t9);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 24));
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    gm_b0_1 t15 = gm_f_constraints_k103lle((void *)NULL, cx, NULL, t11, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 40));
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
    void * t20 = gm_l1;
    uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t20) + 56) + 8));
    uint32_t r22; bool o23 = __builtin_sub_overflow(t21, ((uint32_t)1ULL), &r22);
    if (o23) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 429, 33);
    uint32_t t24 = r22;
    gm_b0_1 t25 = gm_f_struct_members_ccm3f7v((void *)NULL, cx, NULL, t16, t19, t24);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_struct_members_ccm3f7v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_struct_members_ccm3f7v F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* ms */
    uint32_t gm_l2; /* close */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l8; /* d */
    gm_b16_8 gm_l10; /* els */
    GM_STACK_CHECK(&F, 523u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t14;
    gm_f_list_7s4om10((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t14;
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
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t19) + (uintptr_t)t21 * 80), 80);
                        {
                            {
                                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l6) + 8), 72);
                                void * t24 = gm_l0;
                                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                                gm_b0_1 t27 = gm_f_attrs_3vspdbj((void *)NULL, cx, NULL, t24, t26);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t28 = gm_l0;
                                void * t29 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                                gm_b0_1 t30 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t28, t29);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t31 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l7) + 48)) != 0);
                                        if (!t31) {
                                            goto gm_lb9;
                                        }
                                        void * t32 = GM_LD(void *, (((uint8_t *)&F.l7) + 48));
                                        gm_l8 = t32;
                                        void * t33 = gm_l0;
                                        void * t34 = gm_l8;
                                        gm_b0_1 t35 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t33, t34);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                void * t36 = (void *)((uint8_t *)&F.l3);
                                gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l7) + 56));
                                gm_b0_1 t38 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)1ULL));
                                if (!t40) {
                                    goto gm_lb10;
                                }
                                memmove(((uint8_t *)&F.l9), (((uint8_t *)&F.l6) + 8), 64);
                                void * t41 = gm_l0;
                                void * t42 = GM_LD(void *, ((uint8_t *)&F.l9));
                                gm_b0_1 t43 = gm_f_when_cond_d57u1t6((void *)NULL, cx, NULL, t41, t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t44 = gm_l0;
                                gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 8));
                                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                                void * t47 = gm_l0;
                                uint32_t t48 = GM_LD(uint32_t, ((((uint8_t *)&F.l9) + 48) + 4));
                                void * t49 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint32_t t50 = GM_LD(uint32_t, ((((uint8_t *)t49) + 80) + 8));
                                uint32_t t51 = gm_f_close_of_73afib1(t47, t48, t50);
                                gm_b0_1 t52 = gm_f_struct_members_ccm3f7v((void *)NULL, cx, NULL, t44, t46, t51);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t53 = (uint8_t)(((((uint8_t *)&F.l9) + 24))[16] != 0);
                                        if (!t53) {
                                            goto gm_lb12;
                                        }
                                        gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 24));
                                        gm_l10 = t54;
                                        void * t55 = gm_l0;
                                        gm_b16_8 t56 = gm_l10;
                                        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
                                        uint32_t t58 = GM_LD(uint32_t, ((((uint8_t *)&F.l9) + 48) + 8));
                                        uint32_t r59; bool o60 = __builtin_sub_overflow(t58, ((uint32_t)1ULL), &r59);
                                        if (o60) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 445, 61);
                                        uint32_t t61 = r59;
                                        gm_b0_1 t62 = gm_f_struct_members_ccm3f7v((void *)NULL, cx, NULL, t55, t57, t61);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                void * t63 = (void *)((uint8_t *)&F.l3);
                                gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l9) + 48));
                                gm_b0_1 t65 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t63, t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 435, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 434, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t66 = gm_l5;
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            uint64_t t69 = r67;
            gm_l5 = t69;
        }
    }
gm_lb1:;
    void * t70 = gm_l0;
    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
    gm_b16_8 t73;
    GM_ST(void *, (uint8_t *)&t73, (void *)(gm_sc8o4oaph9gbr));
    GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(1));
    uint32_t t74 = gm_l2;
    gm_b0_1 t75 = gm_f_list_items_mu72o7u((void *)NULL, cx, NULL, t70, t72, t73, t74);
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
inline __attribute__((aligned(4))) uint64_t gm_f_tok_from_s55b0sq(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tok_from_s55b0sq F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* at */
    uint64_t gm_l2; /* lo */
    uint64_t gm_l3; /* hi */
    uint64_t gm_l4; /* mid */
    GM_STACK_CHECK_SHALLOW(&F, 206u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 24) + 8));
    gm_l3 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t7 < t8);
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l2;
                uint64_t t11 = gm_l3;
                uint64_t t12 = gm_l2;
                uint64_t r13; bool o14 = __builtin_sub_overflow(t11, t12, &r13);
                if (o14) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 58, 22);
                uint64_t t15 = r13;
                if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcln40udu15m5c, 58, 21);
                uint64_t t16 = (uint64_t)(t15 / ((uint64_t)2ULL));
                uint64_t r17; bool o18 = __builtin_add_overflow(t10, t16, &r17);
                if (o18) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 58, 16);
                uint64_t t19 = r17;
                gm_l4 = t19;
                void * t20 = gm_l0;
                void * t21 = GM_LD(void *, (((uint8_t *)t20) + 24));
                uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 24) + 8));
                uint64_t t23 = gm_l4;
                if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srcln40udu15m5c, 59, 12);
                uint32_t t24 = GM_LD(uint32_t, (((((uint8_t *)t21) + (uintptr_t)t23 * 48) + 32) + 4));
                uint32_t t25 = gm_l1;
                uint8_t t26 = (t24 < t25);
                if (t26) {
                    uint64_t t27 = gm_l4;
                    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                    if (o29) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 59, 44);
                    uint64_t t30 = r28;
                    gm_l2 = t30;
                } else {
                    uint64_t t31 = gm_l4;
                    gm_l3 = t31;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t32 = gm_l2;
    F.ret = t32;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_trail_74088qj(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    struct gm_fr_trail_74088qj F;
    void * gm_l0; /* w */
    uint32_t gm_l1; /* lo */
    uint32_t gm_l2; /* hi */
    uint32_t gm_l3; /* close */
    uint32_t gm_l4; /* at */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l6;
    uint8_t gm_l7;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l2;
    uint32_t t4 = gm_f_next_char_g8g8a6b(t2, t3);
    gm_l4 = t4;
    void * t5 = gm_l0;
    uint32_t t6 = gm_l4;
    uint8_t t7 = gm_f_char_at_nuv0073(t5, t6);
    gm_l5 = t7;
    uint8_t t8 = gm_l5;
    uint8_t t9 = ((t8 == ((uint8_t)59ULL)));
    if (t9) {
        void * t10 = gm_l0;
        uint32_t t11 = gm_l4;
        uint32_t t12 = gm_l4;
        uint32_t r13; bool o14 = __builtin_add_overflow(t12, ((uint32_t)1ULL), &r13);
        if (o14) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 146, 23);
        uint32_t t15 = r13;
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sc8o4oaph9gbr));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(1));
        gm_b0_1 t17 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t10, t11, t15, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t18 = gm_l5;
    uint8_t t19 = ((t18 == ((uint8_t)44ULL)));
    if (t19) {
        gm_l7 = ((uint8_t)1);
    } else {
        void * t20 = gm_l0;
        uint32_t t21 = gm_l1;
        uint32_t t22 = gm_l2;
        uint8_t t23 = gm_f_block_like_anvvkfo(t20, t21, t22);
        gm_l7 = t23;
    }
    uint8_t t24 = gm_l7;
    if (t24) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t25 = gm_l0;
        uint32_t t26 = gm_l2;
        uint32_t t27 = gm_l3;
        uint8_t t28 = gm_f_line_break_in_krjdh47(t25, t26, t27);
        uint8_t t29 = (uint8_t)!t28;
        gm_l6 = t29;
    }
    uint8_t t30 = gm_l6;
    if (t30) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t31 = gm_l0;
    uint32_t t32 = gm_l2;
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_sc8o4oaph9gbr));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(1));
    gm_b0_1 t34 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t31, t32, t33);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_tuple_value_56nq2ek(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_tuple_value_56nq2ek F;
    void * gm_l0; /* w */
    void * gm_l1; /* v */
    GM_STACK_CHECK(&F, 82u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    {
        {
            void * t7 = gm_l1;
            {
                {
                    uint8_t t8 = GM_LD(uint8_t, ((((uint8_t *)t7) + 8) + 0));
                    uint8_t t9 = (uint8_t)(t8 == ((uint8_t)10ULL));
                    if (!t9) {
                        goto gm_lb4;
                    }
                    gm_l2 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l2 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 324, 8);
            }
gm_lb3:;
            uint8_t t10 = gm_l2;
            if (!t10) {
                goto gm_lb2;
            }
            void * t11 = gm_l0;
            void * t12 = gm_l1;
            uint32_t t13 = GM_LD(uint32_t, ((((uint8_t *)t12) + 80) + 4));
            uint8_t t14 = gm_f_char_at_nuv0073(t11, t13);
            uint8_t t15 = (!(t14 == ((uint8_t)40ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l0;
            void * t17 = gm_l1;
            uint32_t t18 = GM_LD(uint32_t, ((((uint8_t *)t17) + 80) + 4));
            void * t19 = gm_l1;
            uint32_t t20 = GM_LD(uint32_t, ((((uint8_t *)t19) + 80) + 8));
            gm_b0_1 t21 = gm_f_parenthesize_t59d2ef((void *)NULL, cx, NULL, t16, t18, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_union_lit_if0cqi7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_union_lit_if0cqi7 F;
    void * gm_l0; /* w */
    void * gm_l1; /* u */
    uint8_t gm_l2; /* untagged */
    void * gm_l3; /* t */
    uint64_t gm_l4; /* i */
    gm_tl874t2atnlh3 gm_l5; /* open */
    uint64_t gm_l6; /* j */
    gm_tl874t2atnlh3 gm_l7; /* close */
    gm_b16_8 gm_l8; /* ps */
    GM_STACK_CHECK(&F, 771u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t12 = gm_l2;
            uint8_t t13 = (uint8_t)!t12;
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, (((uint8_t *)t14) + 8));
            uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 8) + 8));
            void * t17 = gm_l1;
            uint32_t t18 = GM_LD(uint32_t, ((((uint8_t *)t17) + 64) + 4));
            uint64_t t19 = (uintptr_t)t18;
            uint64_t t20 = (uintptr_t)t16;
            if (t19 > t20 || t20 > (uintptr_t)t16) gm_trap_slice(t19, t20, t16, gm_srcln40udu15m5c, 475, 25);
            uint64_t t21 = ((uintptr_t)t16) - (uintptr_t)t18;
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t15 + (uintptr_t)t18 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
            gm_b16_8 t23;
            GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s8p1h96ji9kh0));
            GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(5));
            uint8_t t24 = gm_f_starts_with_6vvt01e(t22, t23);
            if (!t24) {
                goto gm_lb2;
            }
            void * t25 = gm_l0;
            void * t26 = gm_l1;
            uint32_t t27 = GM_LD(uint32_t, ((((uint8_t *)t26) + 64) + 4));
            void * t28 = gm_l1;
            uint32_t t29 = GM_LD(uint32_t, ((((uint8_t *)t28) + 64) + 4));
            uint32_t r30; bool o31 = __builtin_add_overflow(t29, ((uint32_t)5ULL), &r30);
            if (o31) gm_trap("integer overflow in `+`", gm_srcln40udu15m5c, 475, 89);
            uint32_t t32 = r30;
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_smkijcjdhajsg));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(4));
            gm_b0_1 t34 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t25, t27, t32, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t35 = gm_l1;
            uint8_t t36 = (uint8_t)(GM_LD(void *, ((uint8_t *)t35)) != 0);
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = GM_LD(void *, ((uint8_t *)t35));
            gm_l3 = t37;
            void * t38 = gm_l0;
            void * t39 = gm_l3;
            uint32_t t40 = GM_LD(uint32_t, ((((uint8_t *)t39) + 80) + 4));
            uint64_t t41 = gm_f_tok_from_s55b0sq(t38, t40);
            gm_l4 = t41;
            {
                {
                    uint64_t t42 = gm_l4;
                    uint8_t t43 = (t42 > ((uint64_t)0ULL));
                    if (!t43) {
                        goto gm_lb6;
                    }
                    {
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, (((uint8_t *)t44) + 24));
                        uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t44) + 24) + 8));
                        uint64_t t47 = gm_l4;
                        uint64_t r48; bool o49 = __builtin_sub_overflow(t47, ((uint64_t)1ULL), &r48);
                        if (o49) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 479, 29);
                        uint64_t t50 = r48;
                        if ((uintptr_t)t50 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t50, t46, gm_srcln40udu15m5c, 479, 22);
                        gm_t9qkh0rsooc8d t51;
                        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)62ULL));
                        uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t45) + (uintptr_t)t50 * 48) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)8ULL));
                        if (t53) {
                            gm_t9qkh0rsooc8d t54 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t45) + (uintptr_t)t50 * 48) + 8));
                            t53 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t54), ((uint8_t *)&t51));
                        }
                        uint8_t t55 = (uint8_t)(t53);
                        if (!t55) {
                            goto gm_lb6;
                        }
                    }
                    void * t56 = gm_l0;
                    void * t57 = GM_LD(void *, (((uint8_t *)t56) + 24));
                    uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t56) + 24) + 8));
                    uint64_t t59 = gm_l4;
                    uint64_t r60; bool o61 = __builtin_sub_overflow(t59, ((uint64_t)1ULL), &r60);
                    if (o61) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 480, 28);
                    uint64_t t62 = r60;
                    if ((uintptr_t)t62 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t62, t58, gm_srcln40udu15m5c, 480, 21);
                    gm_tl874t2atnlh3 t63 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t57) + (uintptr_t)t62 * 48) + 32));
                    gm_l5 = t63;
                    void * t64 = gm_l0;
                    uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
                    uint32_t t66 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                    gm_b16_8 t67;
                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_s3p0rbs9hc3lg));
                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(1));
                    gm_b0_1 t68 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t64, t65, t66, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t69 = gm_l0;
                    void * t70 = gm_l3;
                    uint32_t t71 = GM_LD(uint32_t, ((((uint8_t *)t70) + 80) + 8));
                    uint64_t t72 = gm_f_tok_from_s55b0sq(t69, t71);
                    gm_l6 = t72;
                    {
                        {
                            uint64_t t73 = gm_l6;
                            void * t74 = gm_l0;
                            uint64_t t75 = GM_LD(uint64_t, ((((uint8_t *)t74) + 24) + 8));
                            uint8_t t76 = (t73 < t75);
                            if (!t76) {
                                goto gm_lb8;
                            }
                            {
                                void * t77 = gm_l0;
                                void * t78 = GM_LD(void *, (((uint8_t *)t77) + 24));
                                uint64_t t79 = GM_LD(uint64_t, ((((uint8_t *)t77) + 24) + 8));
                                uint64_t t80 = gm_l6;
                                if ((uintptr_t)t80 >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)t80, t79, gm_srcln40udu15m5c, 483, 35);
                                gm_t9qkh0rsooc8d t81;
                                GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)63ULL));
                                uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t78) + (uintptr_t)t80 * 48) + 0));
                                uint8_t t83 = (uint8_t)(t82 == ((uint8_t)8ULL));
                                if (t83) {
                                    gm_t9qkh0rsooc8d t84 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t78) + (uintptr_t)t80 * 48) + 8));
                                    t83 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t84), ((uint8_t *)&t81));
                                }
                                uint8_t t85 = (uint8_t)(t83);
                                if (!t85) {
                                    goto gm_lb8;
                                }
                            }
                            void * t86 = gm_l0;
                            void * t87 = GM_LD(void *, (((uint8_t *)t86) + 24));
                            uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 24) + 8));
                            uint64_t t89 = gm_l6;
                            if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srcln40udu15m5c, 484, 26);
                            gm_tl874t2atnlh3 t90 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t87) + (uintptr_t)t89 * 48) + 32));
                            gm_l7 = t90;
                            void * t91 = gm_l0;
                            uint32_t t92 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 8));
                            gm_b16_8 t94;
                            GM_ST(void *, (uint8_t *)&t94, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(0));
                            gm_b0_1 t95 = gm_f_replace_tt12fj1((void *)NULL, cx, NULL, t91, t92, t93, t94);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                    }
gm_lb7:;
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            void * t96 = gm_l0;
            void * t97 = gm_l3;
            gm_b0_1 t98 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t96, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            void * t99 = gm_l1;
            uint8_t t100 = (uint8_t)(((((uint8_t *)t99) + 8))[16] != 0);
            if (!t100) {
                goto gm_lb10;
            }
            gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)t99) + 8));
            gm_l8 = t101;
            void * t102 = gm_l0;
            gm_b16_8 t103 = gm_l8;
            gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&t103));
            gm_b0_1 t105 = gm_f_params_uaqp2ft((void *)NULL, cx, NULL, t102, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    void * t106 = gm_l0;
    void * t107 = gm_l1;
    gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)t107) + 32));
    gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&t108));
    gm_b0_1 t110 = gm_f_constraints_k103lle((void *)NULL, cx, NULL, t106, t109);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t111 = gm_l0;
    void * t112 = gm_l1;
    gm_b16_8 t113 = GM_LD(gm_b16_8, (((uint8_t *)t112) + 48));
    gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
    void * t115 = gm_l1;
    uint32_t t116 = GM_LD(uint32_t, ((((uint8_t *)t115) + 64) + 8));
    uint32_t r117; bool o118 = __builtin_sub_overflow(t116, ((uint32_t)1ULL), &r117);
    if (o118) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 492, 32);
    uint32_t t119 = r117;
    uint8_t t120 = gm_l2;
    gm_b0_1 t121 = gm_f_union_members_u043ub2((void *)NULL, cx, NULL, t111, t114, t119, t120);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_union_members_u043ub2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2, uint8_t a3) {
    struct gm_fr_union_members_u043ub2 F;
    void * gm_l0; /* w */
    gm_b16_8 gm_l1; /* ms */
    uint32_t gm_l2; /* close */
    uint8_t gm_l3; /* untagged */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l9; /* p */
    void * gm_l10; /* x */
    gm_b16_8 gm_l12; /* els */
    gm_t63o49kghhc9t gm_l13; /* s */
    GM_STACK_CHECK(&F, 591u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_trqfvmjtt4sij t17;
    gm_f_list_7s4om10((void *)&t17, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l4 = t17;
    gm_b16_8 t18 = gm_l1;
    gm_l5 = t18;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l6;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t24 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t22) + (uintptr_t)t24 * 72), 72);
                        {
                            {
                                uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)&F.l7) + 8), 64);
                                {
                                    {
                                        uint8_t t27 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l8) + 32)) != 0);
                                        if (!t27) {
                                            goto gm_lb9;
                                        }
                                        void * t28 = GM_LD(void *, (((uint8_t *)&F.l8) + 32));
                                        gm_l9 = t28;
                                        void * t29 = gm_l0;
                                        void * t30 = gm_l9;
                                        gm_b0_1 t31 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t29, t30);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t32 = gm_l3;
                                        uint8_t t33 = (uint8_t)!t32;
                                        if (t33) {
                                            void * t34 = gm_l0;
                                            void * t35 = (void *)((uint8_t *)&F.l8);
                                            void * t36 = gm_l9;
                                            gm_b0_1 t37 = gm_f_payload_6cvh3e1((void *)NULL, cx, NULL, t34, t35, t36);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                {
                                    {
                                        uint8_t t38 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l8) + 40)) != 0);
                                        if (!t38) {
                                            goto gm_lb11;
                                        }
                                        void * t39 = GM_LD(void *, (((uint8_t *)&F.l8) + 40));
                                        gm_l10 = t39;
                                        void * t40 = gm_l0;
                                        void * t41 = gm_l10;
                                        gm_b0_1 t42 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t40, t41);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                void * t43 = (void *)((uint8_t *)&F.l4);
                                gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 48));
                                gm_b0_1 t45 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t43, t44);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)1ULL));
                                if (!t47) {
                                    goto gm_lb12;
                                }
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&F.l7) + 8), 64);
                                void * t48 = gm_l0;
                                void * t49 = GM_LD(void *, ((uint8_t *)&F.l11));
                                gm_b0_1 t50 = gm_f_when_cond_d57u1t6((void *)NULL, cx, NULL, t48, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t51 = gm_l0;
                                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 8));
                                gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
                                void * t54 = gm_l0;
                                uint32_t t55 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 48) + 4));
                                void * t56 = GM_LD(void *, ((uint8_t *)&F.l11));
                                uint32_t t57 = GM_LD(uint32_t, ((((uint8_t *)t56) + 80) + 8));
                                uint32_t t58 = gm_f_close_of_73afib1(t54, t55, t57);
                                uint8_t t59 = gm_l3;
                                gm_b0_1 t60 = gm_f_union_members_u043ub2((void *)NULL, cx, NULL, t51, t53, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t61 = (uint8_t)(((((uint8_t *)&F.l11) + 24))[16] != 0);
                                        if (!t61) {
                                            goto gm_lb14;
                                        }
                                        gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 24));
                                        gm_l12 = t62;
                                        void * t63 = gm_l0;
                                        gm_b16_8 t64 = gm_l12;
                                        gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                                        uint32_t t66 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 48) + 8));
                                        uint32_t r67; bool o68 = __builtin_sub_overflow(t66, ((uint32_t)1ULL), &r67);
                                        if (o68) gm_trap("integer overflow in `-`", gm_srcln40udu15m5c, 510, 60);
                                        uint32_t t69 = r67;
                                        uint8_t t70 = gm_l3;
                                        gm_b0_1 t71 = gm_f_union_members_u043ub2((void *)NULL, cx, NULL, t63, t65, t69, t70);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                void * t72 = (void *)((uint8_t *)&F.l4);
                                gm_tl874t2atnlh3 t73 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 48));
                                gm_b0_1 t74 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t72, t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            {
                                uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)2ULL));
                                if (!t76) {
                                    goto gm_lb15;
                                }
                                memmove(((uint8_t *)&gm_l13), (((uint8_t *)&F.l7) + 8), 24);
                                void * t77 = gm_l0;
                                void * t78 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                gm_b0_1 t79 = gm_f_expr_blad4f0((void *)NULL, cx, NULL, t77, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t80 = (void *)((uint8_t *)&F.l4);
                                gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 8));
                                gm_b0_1 t82 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t80, t81);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb15:;
                            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 498, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 497, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t83 = gm_l6;
            uint64_t r84; bool o85 = __builtin_add_overflow(t83, ((uint64_t)1ULL), &r84);
            uint64_t t86 = r84;
            gm_l6 = t86;
        }
    }
gm_lb1:;
    void * t87 = gm_l0;
    gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
    gm_b16_8 t90;
    GM_ST(void *, (uint8_t *)&t90, (void *)(gm_sc8o4oaph9gbr));
    GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(1));
    uint32_t t91 = gm_l2;
    gm_b0_1 t92 = gm_f_list_items_mu72o7u((void *)NULL, cx, NULL, t87, t89, t90, t91);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_walk_file_r488gqj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_walk_file_r488gqj F;
    void * gm_l0; /* w */
    void * gm_l1; /* f */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)0ULL);
    void * t7 = gm_l1;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    gm_l2 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = gm_l2;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l3;
                        gm_l4 = t12;
                        void * t13 = gm_l0;
                        void * t14 = gm_l1;
                        void * t15 = GM_LD(void *, ((uint8_t *)t14));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
                        uint64_t t17 = gm_l4;
                        if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_srcln40udu15m5c, 167, 39);
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 160);
                        gm_b0_1 t19 = gm_f_item_hb0q2u8((void *)NULL, cx, NULL, t13, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 167, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_when_cond_d57u1t6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_when_cond_d57u1t6 F;
    void * gm_l1; /* e */
    gm_t08olq97rscn3 gm_l2; /* id */
    GM_STACK_CHECK(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)6ULL));
            if (!t6) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t4) + 8) + 8), 32);
            gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_snoai0j6d9u36));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(6));
            uint8_t t9 = (gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
            if (t9) {
                void * t10 = F.l0;
                uint32_t t11 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sfi2ha42r1nr2));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(1));
                gm_b0_1 t13 = gm_f_insert_0dabm9v((void *)NULL, cx, NULL, t10, t11, t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t14 = gm_l1;
    gm_closure t15 = ((gm_closure){(void *)gm_f_fn_enquse0, (void *)&F.h, cx});
    gm_f_for_each_child_tkrfoqu(t14, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_when_items_s4u6j1r(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_when_items_s4u6j1r F;
    void * gm_l0; /* w */
    void * gm_l1; /* wi */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* i */
    gm_b16_8 gm_l5; /* els */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    GM_STACK_CHECK(&F, 323u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t14 = gm_l0;
    void * t15 = gm_l1;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    gm_b0_1 t17 = gm_f_when_cond_d57u1t6((void *)NULL, cx, NULL, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t18 = gm_l1;
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t18) + 8) + 8));
    gm_l2 = t19;
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = gm_l2;
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t23 = gm_l3;
                        gm_l4 = t23;
                        void * t24 = gm_l0;
                        void * t25 = gm_l1;
                        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 8));
                        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 8) + 8));
                        uint64_t t28 = gm_l4;
                        if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srcln40udu15m5c, 189, 39);
                        void * t29 = (void *)(((uint8_t *)t26) + (uintptr_t)t28 * 160);
                        gm_b0_1 t30 = gm_f_item_hb0q2u8((void *)NULL, cx, NULL, t24, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 189, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l3;
            uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
            uint64_t t34 = r32;
            gm_l3 = t34;
        }
    }
gm_lb1:;
    {
        {
            void * t35 = gm_l1;
            uint8_t t36 = (uint8_t)(((((uint8_t *)t35) + 24))[16] != 0);
            if (!t36) {
                goto gm_lb7;
            }
            gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 24));
            gm_l5 = t37;
            gm_l7 = ((uint64_t)0ULL);
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            gm_l6 = t38;
            {
                for (;;) {
                    uint64_t t39 = gm_l7;
                    uint64_t t40 = gm_l6;
                    uint8_t t41 = (t39 < t40);
                    if (!t41) {
                        goto gm_lb8;
                    }
                    {
                        {
                            {
                                uint64_t t42 = gm_l7;
                                gm_l8 = t42;
                                void * t43 = gm_l0;
                                void * t44 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                uint64_t t46 = gm_l8;
                                void * t47 = (void *)(((uint8_t *)t44) + (uintptr_t)t46 * 160);
                                gm_b0_1 t48 = gm_f_item_hb0q2u8((void *)NULL, cx, NULL, t43, t47);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 191, 9);
                        }
gm_lb11:;
                    }
gm_lb10:;
                    uint64_t t49 = gm_l7;
                    uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                    uint64_t t52 = r50;
                    gm_l7 = t52;
                }
            }
gm_lb8:;
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_when_stmt_pbf8btb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_when_stmt_pbf8btb F;
    void * gm_l0; /* w */
    void * gm_l1; /* ws */
    void * gm_l4; /* inner */
    GM_STACK_CHECK(&F, 125u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = gm_l1;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_b0_1 t10 = gm_f_when_cond_d57u1t6((void *)NULL, cx, NULL, t7, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    gm_b0_1 t14 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t11, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t15 = gm_l1;
            uint8_t t16 = (uint8_t)(((((uint8_t *)t15) + 48))[48] != 0);
            if (!t16) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l2), (((uint8_t *)t15) + 48), 48);
            {
                {
                    uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
                    if (!t18) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)&F.l2) + 8), 40);
                    void * t19 = gm_l0;
                    void * t20 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t21 = gm_f_block_oi00m6g((void *)NULL, cx, NULL, t19, t20);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)1ULL));
                    if (!t23) {
                        goto gm_lb5;
                    }
                    void * t24 = GM_LD(void *, (((uint8_t *)&F.l2) + 8));
                    gm_l4 = t24;
                    void * t25 = gm_l0;
                    void * t26 = gm_l4;
                    gm_b0_1 t27 = gm_f_when_stmt_pbf8btb((void *)NULL, cx, NULL, t25, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcln40udu15m5c, 258, 9);
            }
gm_lb3:;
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
