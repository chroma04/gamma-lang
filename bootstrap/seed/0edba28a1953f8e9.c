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
/* On 32-bit systems, files over 2 GiB and times after 2038 (glibc's default is 32 bits). */
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif
#ifndef _TIME_BITS
#define _TIME_BITS 64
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
#if defined(__linux__)
#include <sys/syscall.h>
#endif
/* glibc's posix_spawn starts a child without copying the parent's address space (clone with
 * CLONE_VM | CLONE_VFORK), reports a failed exec, and can change the child's directory
 * (2.29): Proc.spawn uses it instead of fork, which costs time in proportion to the
 * parent's memory. */
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 29))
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
 * v of C type T at address p. */
#define GM_LD(T, p) ({ T gm_ld_v_; memcpy(&gm_ld_v_, (const void *)(p), sizeof(T)); gm_ld_v_; })
#define GM_ST(T, p, v) do { T gm_st_v_ = (v); memcpy((void *)(p), &gm_st_v_, sizeof(T)); } while (0)
/* Leaves the `n` bytes at `p` as they are, but defined to the C compiler, which must take them
 * to have been written: reading memory that was never assigned has no meaning in C. */
#define GM_UNSPECIFIED(p, n) __asm__("" : "=m"(*(uint8_t(*)[n])(p)))
/* A mask (`#simd [N]bool`, a byte 0 or 1 per lane) of 16 lanes or more is read as bits,
 * 16 lanes at a time, with a byte movemask where the target has one (cgen/vector.gm). */
#if defined(__SSE2__)
#define GM_MASK_BITS 1
typedef char gm_c16 __attribute__((vector_size(16)));
#endif
/* The value v as C type T of the same size: a blob as its mirror or back. */
#define GM_CONV(T, v) ({ union { __typeof__(v) s; T d; } gm_cv_u_; gm_cv_u_.s = (v); gm_cv_u_.d; })
/* Round half to even. The MinGW C library lacks roundeven; rint does it in the default
 * rounding mode, which programs never change. */
/* The rounding of a float to a whole number (for a conversion to an integer) without the C
 * library, which a freestanding program lacks and whose functions a target without
 * instructions for it would call. Below 2^52 in magnitude a double converts to a 64-bit
 * integer exactly once its fraction is dropped; above, and for infinities and NaN, it is
 * whole. (The sign of a zero result may differ from the C library's, which no conversion to
 * an integer sees.) */
static inline double gm_trunc_f64(double x) { return x > -0x1p52 && x < 0x1p52 ? (double)(int64_t)x : x; }
static inline double gm_floor_f64(double x) {
    double t = gm_trunc_f64(x);
    return t > x ? t - 1 : t;
}
static inline double gm_ceil_f64(double x) {
    double t = gm_trunc_f64(x);
    return t < x ? t + 1 : t;
}
static inline double gm_roundeven_f64(double x) {
    double t = gm_trunc_f64(x), d = x - t; /* exact */
    double s = x < 0 ? -1 : 1;
    if (d * s > 0.5 || (d * s == 0.5 && (int64_t)t % 2 != 0)) t += s;
    return t;
}
#if defined(GM_FREESTANDING)
#define GM_TRUNC(x) gm_trunc_f64(x)
#define GM_FLOOR(x) gm_floor_f64(x)
#define GM_CEIL(x) gm_ceil_f64(x)
#define GM_ROUNDEVEN(x) gm_roundeven_f64(x)
#else
#define GM_TRUNC(x) __builtin_trunc(x)
#define GM_FLOOR(x) __builtin_floor(x)
#define GM_CEIL(x) __builtin_ceil(x)
/* Neither MinGW nor musl has roundeven; rint is the same, as the rounding mode never changes. */
#if defined(_WIN32) || (defined(__linux__) && !defined(__GLIBC__))
#define GM_ROUNDEVEN(x) __builtin_rint(x)
#else
#define GM_ROUNDEVEN(x) __builtin_roundeven(x)
#endif
#endif
/* `#fast_math` functions: float contraction and reassociation are permitted (§5.3). */
#if defined(__clang__)
#define GM_FAST_MATH_ATTR
#define GM_FAST_MATH_BODY _Pragma("clang fp contract(fast) reassociate(on)")
#else
#define GM_FAST_MATH_ATTR __attribute__((optimize("associative-math", "no-signed-zeros", "no-trapping-math", "fp-contract=fast")))
#define GM_FAST_MATH_BODY
#endif
/* Pointer arithmetic and tagging. GM_PTR_ADD adds a byte offset (any value: a negative
 * offset wraps around). GM_PTR_TAG and GM_PTR_UNTAG set and clear a mark on a function's
 * address, and GM_PTR_TAGGED tells whether it is set: bit 0, as the generated functions
 * are aligned; on WebAssembly, where a function's "address" is its index in the function
 * table and alignment means nothing, the top bit, as no table is that large.
 *
 * On Arm bit 0 of a function's address is set if it is Thumb code, and a Thumb function of C
 * may be at any even address. But an address ends in 0, 1 or 3 (of 4) and never in 2, and an
 * unmarked pointer to test is always to a generated function, which is aligned to 4 bytes and
 * so ends in GM_ARM_FN. The mark turns that ending into 2, and the others are marks already. */
#define GM_INT_TO_PTR(n) ((void *)(uintptr_t)(n))
#define GM_PTR_ADD(p, n) ((void *)((uintptr_t)(p) + (uintptr_t)(n)))
#ifdef __arm__
#ifdef __thumb__
#define GM_ARM_FN 1u
#else
#define GM_ARM_FN 0u
#endif
static inline uintptr_t gm_fn_tag(uintptr_t p) { return (p & 3) == GM_ARM_FN ? p - GM_ARM_FN + 2 : p; }
static inline uintptr_t gm_fn_untag(uintptr_t p) { return (p & 3) == 2 ? p - 2 + GM_ARM_FN : p; }
static inline bool gm_fn_tagged(uintptr_t p) { return (p & 3) != GM_ARM_FN; }
#else
#ifdef __wasm__
#define GM_PTR_TAG_BIT ((uintptr_t)1 << (sizeof(uintptr_t) * 8 - 1))
#else
#define GM_PTR_TAG_BIT ((uintptr_t)1)
#endif
static inline uintptr_t gm_fn_tag(uintptr_t p) { return p | GM_PTR_TAG_BIT; }
static inline uintptr_t gm_fn_untag(uintptr_t p) { return p & ~GM_PTR_TAG_BIT; }
static inline bool gm_fn_tagged(uintptr_t p) { return (p & GM_PTR_TAG_BIT) != 0; }
#endif
#define GM_PTR_TAG(p) ((void *)gm_fn_tag((uintptr_t)(p)))
#define GM_PTR_UNTAG(p) ((void *)gm_fn_untag((uintptr_t)(p)))
#define GM_PTR_TAGGED(p) gm_fn_tagged((uintptr_t)(p))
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

#define GM_F16(x) ((_Float16)(x))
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

/* ---- native Safe mode (GIMSO InvisiCaps, §18.7) ---------------------------------------- */

#ifdef GM_SAFE

typedef struct {
    uintptr_t ptr; /* untrusted integer address */
    uint64_t cap;  /* 0 = null capability, else (gen << GM_CAP_IDX_BITS) | idx */
} gm_sptr;

/* A read-only view of an in-flight value or memory range with its InvisiCap shadow words. */
typedef struct {
    const uint8_t *p;
    const uint64_t *c;
    size_t c_len;
} gm_sview;

enum {
    GM_CAP_LIVE     = 1u << 0,
    GM_CAP_HEAP     = 1u << 1,
    GM_CAP_READONLY = 1u << 2,
    GM_CAP_FUNC     = 1u << 3,
    GM_CAP_STACK    = 1u << 4,
    GM_CAP_STATIC   = 1u << 5,
    GM_CAP_TLS      = 1u << 6,
    GM_CAP_FOREIGN  = 1u << 7,  /* memory of C: a block it has allocated, or all the rest */
    GM_CAP_FREED    = 1u << 8,
    GM_CAP_SHARED   = 1u << 9,  /* a STACK or TLS capability that another thread has used */
    GM_CAP_EXPOSED  = 1u << 10, /* C has been given its address (gm_safe_expose) */
    GM_CAP_IN_C     = 1u << 11, /* a running foreign call may be moving the pointers it holds */
    GM_CAP_LENT     = 1u << 12, /* in use as a fiber's stack (freestanding) */
    GM_CAP_ROOM     = 1u << 13, /* a HEAP block with zeroed room for its shadow after it */
    GM_CAP_PART     = 1u << 14  /* a piece of a HEAP block, or of a PART, with a lifetime of its own */
};

typedef struct gm_cap {
    uint64_t gen_flags; /* upper 36 bits: generation; lower 28 bits: GM_CAP_* flags */
    uintptr_t lo;       /* base address (or function entry address for GM_CAP_FUNC) */
    size_t orig_size;   /* original byte length (for diagnostics & aux sizing) */
    size_t r_size;      /* readable byte length (0 if FREED or FUNC) */
    size_t w_size;      /* writable byte length (0 if READONLY, FREED, or FUNC) */
    uint64_t *aux;      /* lazily allocated shadow array of capability handles */
    uint64_t extra;     /* HEAP: the block malloc returned; FUNC: signature hash; STACK, TLS:
                           the thread it belongs to (&gm_safe_me); PART: the index of what
                           it is a piece of, then that of the next piece in the list */
    union {
        uintptr_t entry;        /* FUNC: its entry point for Gamma code (`lo` is the one for C) */
        struct {
            uint32_t uses;      /* the calls of the system and of C that are using the memory */
            uint32_t parts;     /* HEAP, PART: the index of the first of its pieces */
        };
    };
} gm_cap;

typedef struct gm_safe_frame_cap {
    uint64_t cap;
    struct gm_safe_frame_cap *prev;
} gm_safe_frame_cap;

/* The pointers that an object held when a foreign call that may move them began. */
typedef struct {
    gm_cap *cap;
    size_t first, count;        /* the words covered */
    uintptr_t *raw;             /* the words, then their capabilities, as last seen */
    uint64_t *caps;
    uintptr_t *sorted_raw;      /* the pointers of `raw` in order (made when first needed) */
    uint64_t *sorted_caps;
    size_t nsorted;
    bool nested;                /* an enclosing foreign call covers the object too */
} gm_safe_ffi_obj;

#define GM_SAFE_FFI_INLINE_OBJS 4
#define GM_SAFE_FFI_INLINE_WORDS 16
typedef struct gm_safe_ffi_frame {
    struct gm_safe_ffi_frame *prev;
    const gm_sptr *args;
    size_t nargs;
    gm_safe_ffi_obj *objs;
    size_t nobjs;
    gm_safe_ffi_obj objs_inline[GM_SAFE_FFI_INLINE_OBJS];
    uint64_t words_inline[GM_SAFE_FFI_INLINE_WORDS];
    size_t words_used;
} gm_safe_ffi_frame;

/* What a foreign function may do to the pointers in the memory an argument points to, by the
 * parameter's type: move and change them within the T it points to (GM_FFI_SIZE) or in all
 * that follows (GM_FFI_ALL), or nothing. GM_FFI_PTRS: T holds pointers, which C may use, and
 * without GM_FFI_CONST, may make. */
#define GM_FFI_NONE ((size_t)0)
#define GM_FFI_PTRS ((size_t)1)
#define GM_FFI_CONST ((size_t)2)
#define GM_FFI_ALL (~(size_t)3)
#define GM_FFI_SIZE(n) ((size_t)(n) << 2)

/* Hosted programs may run threads, so memory is reused only once no thread can still be
 * accessing it (see "reclaiming memory" in rt_safe.c). */
#if !defined(GM_FREESTANDING) && !defined(GM_WASI)
#define GM_SAFE_THREADS 1
#endif

typedef struct { uint32_t first, n; } gm_safe_idxs;   /* a list of free capabilities, and its length */

typedef struct {
    uint64_t *handle;
    const void *addr;
    size_t size;
    uint32_t flags;
    uint64_t fn_sig;
    const void *entry;          /* of a function: what Gamma code calls */
} gm_safe_static_desc;

typedef struct {
    uint64_t *owner_handle;
    size_t offset;
    uint64_t *target_handle;
} gm_safe_aux_desc;

#ifdef GM_FREESTANDING
/* A freestanding program's capabilities are in one static table: those of its functions,
 * constants and globals (GM_SAFE_STATICS, from the compiler) and as many more for the
 * addressed locals live at a time. */
#ifndef GM_SAFE_STATICS
#define GM_SAFE_STATICS 256
#endif
#ifndef GM_SAFE_LOCALS
#define GM_SAFE_LOCALS 256
#endif
#define GM_SAFE_CAPS ((size_t)(GM_SAFE_STATICS) + (GM_SAFE_LOCALS) + 2)
GM_API_VAR gm_cap gm_safe_table[GM_SAFE_CAPS];
#define GM_CAP_AT(idx) (&gm_safe_table[idx])
#else
#define GM_CAP_CHUNK_BITS 14
#define GM_CAP_MAX_CHUNKS 16384
#define GM_CAP_CHUNK_SIZE (1u << GM_CAP_CHUNK_BITS)
#define GM_CAP_CHUNK_MASK (GM_CAP_CHUNK_SIZE - 1u)
GM_API_VAR gm_cap *gm_safe_chunks[GM_CAP_MAX_CHUNKS];
#define GM_CAP_AT(idx) (&gm_safe_chunks[(idx) >> GM_CAP_CHUNK_BITS][(idx) & GM_CAP_CHUNK_MASK])
#endif
/* The atomic accesses of the Safe runtime. A 32-bit freestanding target has one thread and
 * often no 64-bit atomics (the compiler would call a library that is not there), so its
 * accesses are plain. */
#if defined(GM_FREESTANDING) && UINTPTR_MAX == 0xffffffffu
#define GM_SAFE_LOAD(p, order) (*(p))
#define GM_SAFE_STORE(p, v, order) ((void)(*(p) = (v)))
#define GM_SAFE_OR(p, v, order) ({ uint64_t *at_ = (p), old_ = *at_; *at_ = old_ | (v); old_; })
#define GM_SAFE_AND(p, v, order) ({ uint64_t *at_ = (p), old_ = *at_; *at_ = old_ & (v); old_; })
#define GM_SAFE_CAS(p, old, v) (*(p) == *(old) ? (*(p) = (v), true) : (*(old) = *(p), false))
#else
#define GM_SAFE_LOAD(p, order) __atomic_load_n(p, order)
#define GM_SAFE_STORE(p, v, order) __atomic_store_n(p, v, order)
#define GM_SAFE_OR(p, v, order) __atomic_fetch_or(p, v, order)
#define GM_SAFE_AND(p, v, order) __atomic_fetch_and(p, v, order)
#define GM_SAFE_CAS(p, old, v) __atomic_compare_exchange_n(p, old, v, 0, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE)
#endif

#define GM_CAP_IDX_BITS 28
#define GM_CAP_IDX_MASK ((1ULL << GM_CAP_IDX_BITS) - 1ULL)
#define GM_CAP_GEN_MASK (~GM_CAP_IDX_MASK)
#define GM_CAP_MAX_GEN ((1ULL << (64 - GM_CAP_IDX_BITS)) - 1ULL)
#define GM_SPTR_NULL ((gm_sptr){0, 0})

/* The capability of all memory that C owns; its index is 1. */
#define GM_SAFE_FOREIGN_IDX 1u
#define GM_SAFE_FOREIGN_CAP ((1ULL << GM_CAP_IDX_BITS) | GM_SAFE_FOREIGN_IDX)
/* Addresses that no object has: null and its neighbors, and the last page. C libraries give
 * some of them a meaning (SIG_IGN, MAP_FAILED, SQLITE_TRANSIENT), so they cross to and from C
 * without a capability. */
#define GM_SAFE_NO_ADDR(a) ((uintptr_t)(a) + 4096u < 8192u)
GM_API_VAR GM_TLS gm_safe_frame_cap *gm_safe_stack_top;
GM_API_VAR GM_TLS gm_safe_ffi_frame *gm_safe_ffi_top;

GM_API _Noreturn void gm_safe_trap_null(uintptr_t addr, const char *file, uint32_t line, uint32_t col);
GM_API _Noreturn void gm_safe_trap_uaf(gm_sptr p, size_t len, bool write, const char *file, uint32_t line, uint32_t col);
GM_API _Noreturn void gm_safe_trap_oob(gm_sptr p, const gm_cap *c, size_t len, bool write, const char *file, uint32_t line, uint32_t col);
GM_API _Noreturn void gm_safe_trap_fn(gm_sptr p, const char *why, const char *file, uint32_t line, uint32_t col);
GM_API uint64_t gm_safe_cap_new(uintptr_t lo, size_t size, uint32_t flags, uint64_t extra);
GM_API void gm_safe_cap_revoke(uint64_t h);
GM_API uint64_t gm_safe_stack_push(gm_safe_frame_cap *node, void *addr, size_t size);
GM_API void gm_safe_stack_pop(gm_safe_frame_cap *mark);
GM_API uint64_t gm_safe_reg_tls(void *addr, size_t size);
GM_API uint64_t *gm_safe_alloc_aux(gm_cap *c);
GM_API void gm_safe_clear_aux(uint64_t *aux, size_t off, size_t len);
GM_API void gm_safe_init_statics(const gm_safe_static_desc *descs, size_t n);
GM_API void gm_safe_init_aux_table(const gm_safe_aux_desc *descs, size_t n);
GM_API void gm_safe_load_sb(gm_sptr src, uint8_t *dst_b, uint64_t *dst_c, size_t size, size_t nwords,
                            const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_store_sb(gm_sptr dst, const uint8_t *src_b, const uint64_t *src_c, size_t size, size_t nwords,
                             const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_memmove(gm_sptr dst, gm_sptr src, size_t len, bool pointers, const char *file, uint32_t line, uint32_t col);
GM_API uintptr_t gm_safe_cstr_len(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_atomic_load_ptr(gm_sptr p, int ord, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_atomic_store_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_atomic_swap_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col);
GM_API bool gm_safe_atomic_cas_ptr(gm_sptr p, gm_sptr *exp, gm_sptr des, int ok_ord, int fail_ord,
                                   const char *file, uint32_t line, uint32_t col);
GM_API void *gm_safe_to_c(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API void *gm_safe_to_c_fn(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_expose(uint64_t h);
GM_API gm_sptr gm_safe_from_c(void *raw, const gm_sptr *args, size_t nargs);
GM_API void gm_safe_ffi_begin(gm_safe_ffi_frame *f, const gm_sptr *args, const size_t *effect, size_t nargs);
GM_API void gm_safe_ffi_sync(gm_cap *c, size_t off, size_t len);
GM_API void gm_safe_ffi_stored(gm_cap *c, size_t off, size_t len);
GM_API void gm_safe_ffi_end(gm_safe_ffi_frame *f);
GM_API void gm_safe_refresh_out_ptr(gm_sptr out_p, const gm_sptr *args, size_t nargs);
GM_API gm_sptr gm_safe_static_view(const void *p, size_t size);
GM_API uint64_t gm_safe_local_begin(gm_safe_frame_cap *node);
GM_API void gm_safe_local_end(gm_safe_frame_cap *node);
/* Around a system call that is given the memory at `args`, which it may use for as long as
 * it blocks. */
GM_API void gm_safe_write(void (*write)(const uint8_t *, size_t), gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_sys_begin(const gm_sptr *args, size_t nargs);
GM_API void gm_safe_sys_end(const gm_sptr *args, size_t nargs);
/* Around Gamma code that C calls: a callback or an exported function. */
GM_API int gm_safe_enter(void);
GM_API void gm_safe_leave(int state);
GM_API void gm_safe_check_str_slice(gm_sptr s, size_t count, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_heap_alloc(size_t size, size_t align);
GM_API void gm_safe_heap_free(gm_sptr p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_heap_part(gm_sptr p, size_t size, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_heap_part_end(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_heap_parts_end(gm_sptr whole, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align);

static inline gm_sptr gm_safe_ptr_add(gm_sptr p, uintptr_t n) { return (gm_sptr){p.ptr + n, p.cap}; }
static inline gm_sptr gm_safe_ptr_tag(gm_sptr p) { return (gm_sptr){gm_fn_tag(p.ptr), p.cap}; }
static inline gm_sptr gm_safe_ptr_untag(gm_sptr p) { return (gm_sptr){gm_fn_untag(p.ptr), p.cap}; }
static inline bool gm_safe_ptr_tagged(gm_sptr p) { return gm_fn_tagged(p.ptr); }
static inline gm_sptr gm_safe_int_to_ptr(uintptr_t n) { return (gm_sptr){n, 0}; }

#ifdef GM_SAFE_THREADS
/* What the runtime knows of a thread that runs Gamma code. */
typedef struct gm_safe_thread gm_safe_thread;
typedef struct gm_safe_batch gm_safe_batch;
struct gm_safe_thread {
    uint64_t epoch;                 /* the last epoch it has seen; 0 while it uses no memory */
    gm_safe_thread *next, *prev;    /* the registered threads (guarded by gm_rt_lock) */
    bool registered;
    gm_safe_idxs free, spare;               /* capabilities to reuse */
    gm_safe_batch *open;                    /* what it has freed since the last batch */
    gm_safe_batch *batches, *batches_end;   /* waiting for other threads, oldest first */
    size_t nbatches, batch_bytes;
};
GM_API_VAR GM_TLS gm_safe_thread gm_safe_me;
GM_API_VAR int gm_safe_waiting;     /* some freed memory waits for the threads to go on */
GM_API void gm_safe_quiesce(void);
/* At the head of every loop and function: the thread is in the middle of no access. */
#define GM_SAFE_POLL() do { if (__builtin_expect(GM_SAFE_LOAD(&gm_safe_waiting, __ATOMIC_RELAXED) != 0, 0)) gm_safe_quiesce(); } while (0)
GM_API void gm_safe_share(gm_cap *c, gm_sptr p, size_t len, bool write, const char *file, uint32_t line, uint32_t col);
/* Another thread's local: that thread must wait for this one before its frame goes. */
/* Whether the local (or thread-local) `c` is of another thread and not known to be shared. */
#define GM_SAFE_UNSHARED(c, gf) (((gf) & (GM_CAP_STACK | GM_CAP_TLS)) != 0 && ((gf) & GM_CAP_SHARED) == 0 && (c)->extra != (uint64_t)(uintptr_t)&gm_safe_me)
#define GM_SAFE_SHARE(c, gf, p, len, write, file, line, col) \
    do { if (__builtin_expect(((gf) & GM_CAP_SHARED) == 0 && (c)->extra != (uint64_t)(uintptr_t)&gm_safe_me, 0)) gm_safe_share(c, p, len, write, file, line, col); } while (0)
#else
#define GM_SAFE_POLL() ((void)0)
#define GM_SAFE_SHARE(c, gf, p, len, write, file, line, col) ((void)0)
#define GM_SAFE_UNSHARED(c, gf) false
#endif

#ifdef GM_FREESTANDING
/* Whether an access to memory of which some is a fiber's stack is to the rest of it. */
GM_API bool gm_safe_unlent(gm_cap *c, uintptr_t a, size_t len);
#define GM_SAFE_UNLENT(c, gf, p, len) (((gf) & GM_CAP_LENT) != 0 && gm_safe_unlent(c, (p).ptr, len))
#else
#define GM_SAFE_UNLENT(c, gf, p, len) false
#endif

/* The value of `x`, read from memory once: the compiler may reuse it or read it earlier, but
 * cannot read it again after it was checked. */
#define GM_SAFE_ONCE(x) ({ __typeof__(x) once_ = (x); __asm__("" : "+r"(once_)); once_; })

/* n elements of `size` bytes; the largest size, which no allocation has, if that overflows. */
static inline size_t gm_safe_bytes(uint64_t n, size_t size) {
    size_t r;
    return __builtin_mul_overflow(n, size, &r) ? SIZE_MAX : r;
}

/* Memory of C has no shadow: what a pointer there may access is found from its address. */
static inline bool gm_safe_is_foreign(gm_sptr p) { return p.cap == GM_SAFE_FOREIGN_CAP; }
/* Whether `c` is of memory of C: that one, or that of a block C has allocated. */
static inline bool gm_safe_is_c(const gm_cap *c) { return (c->gen_flags & GM_CAP_FOREIGN) != 0; }
/* While a foreign call that may be moving the pointers of `c` runs (we are in a callback). */
#define GM_SAFE_IN_C(c) __builtin_expect(((c)->gen_flags & GM_CAP_IN_C) != 0, 0)

/* The shadow of `c`, made if it has none; NULL for memory of C. */
static inline uint64_t *gm_safe_ensure_aux(gm_cap *c) {
    uint64_t *a = GM_SAFE_ONCE(c->aux);
    return __builtin_expect(a != NULL, 1) ? a : gm_safe_alloc_aux(c);
}

/* Every access goes through these. A compiler that is left to choose stops inlining them in
   a function with many accesses, and then nothing about the pointer stays in registers. */
#define GM_SAFE_ACCESS static inline __attribute__((always_inline))

/* (That the bounds of a freed object are empty is not enough: between the reading of the flags
   and of the bounds, another thread may give the record to a new object. An object that is not
   freed keeps its record until this thread is done.) */
GM_SAFE_ACCESS gm_cap *gm_safe_check_r(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = c->gen_flags;
    if (__builtin_expect(((gf ^ (h & GM_CAP_GEN_MASK)) & (GM_CAP_GEN_MASK | GM_CAP_STACK | GM_CAP_TLS | GM_CAP_FREED)) != 0, 0)) {
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, false, file, line, col);
        if ((gf & GM_CAP_FREED) != 0) gm_safe_trap_oob(p, c, len, false, file, line, col);
        GM_SAFE_SHARE(c, gf, p, len, false, file, line, col);
    }
    uintptr_t off = p.ptr - c->lo;
    size_t sz = c->r_size;
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & GM_CAP_FUNC) != 0), 0) && !GM_SAFE_UNLENT(c, gf, p, len))
        gm_safe_trap_oob(p, c, len, false, file, line, col);
    return c;
}

GM_SAFE_ACCESS gm_cap *gm_safe_check_w(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = c->gen_flags;
    if (__builtin_expect(((gf ^ (h & GM_CAP_GEN_MASK)) & (GM_CAP_GEN_MASK | GM_CAP_STACK | GM_CAP_TLS | GM_CAP_FREED)) != 0, 0)) {
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, true, file, line, col);
        if ((gf & GM_CAP_FREED) != 0) gm_safe_trap_oob(p, c, len, true, file, line, col);
        GM_SAFE_SHARE(c, gf, p, len, true, file, line, col);
    }
    uintptr_t off = p.ptr - c->lo;
    size_t sz = c->w_size;
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & (GM_CAP_FUNC | GM_CAP_READONLY)) != 0), 0) && !GM_SAFE_UNLENT(c, gf, p, len))
        gm_safe_trap_oob(p, c, len, true, file, line, col);
    return c;
}

/* Checks memory that something other than a store of the program is about to fill with bytes
 * that are no pointers. */
static inline void gm_safe_check_out(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(p, len, file, line, col);
    uint64_t *aux = GM_SAFE_ONCE(c->aux);
    if (aux != NULL) gm_safe_clear_aux(aux, (size_t)(p.ptr - c->lo), len);
}

static inline void *gm_safe_check_fn(gm_sptr p, uint64_t expected_sig, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_fn(p, "null or forged function pointer", file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = c->gen_flags;
    if (__builtin_expect(((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FUNC) == 0, 0))
        gm_safe_trap_fn(p, "pointer is not a function capability", file, line, col);
    uintptr_t addr = gm_fn_untag(p.ptr);
    if (__builtin_expect(addr != gm_fn_untag(c->lo), 0))
        gm_safe_trap_fn(p, "address does not match function entry point", file, line, col);
    if (__builtin_expect(expected_sig != 0 && c->extra != 0 && c->extra != expected_sig, 0))
        gm_safe_trap_fn(p, "function signature mismatch", file, line, col);
    return (void *)c->entry;
}

GM_SAFE_ACCESS gm_sptr gm_safe_load_ptr(gm_sptr src, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_r(src, sizeof(uintptr_t), file, line, col);
    uintptr_t v;
    size_t off = (size_t)(src.ptr - c->lo);
    if ((src.ptr & (sizeof(uintptr_t) - 1)) == 0) {
        v = GM_SAFE_ONCE(*(uintptr_t *)src.ptr);
    } else {
        memcpy(&v, (const void *)src.ptr, sizeof v);
    }
    uint64_t cap = 0;
    if (__builtin_expect((off & (sizeof(uintptr_t) - 1)) == 0, 1)) {
        if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
        uint64_t *aux = GM_SAFE_ONCE(c->aux);
        if (__builtin_expect(aux != NULL, 1)) cap = GM_SAFE_ONCE(aux[off / sizeof(uintptr_t)]);
    }
    if (__builtin_expect(gm_safe_is_c(c), 0)) return gm_safe_from_c((void *)v, NULL, 0);
    return (gm_sptr){v, cap};
}

static inline void gm_safe_store_ptr(gm_sptr dst, gm_sptr v, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(dst, sizeof(uintptr_t), file, line, col);
    if ((dst.ptr & (sizeof(uintptr_t) - 1)) == 0) {
        GM_SAFE_STORE((uintptr_t *)dst.ptr, v.ptr, __ATOMIC_RELAXED);
    } else {
        memcpy((void *)dst.ptr, &v.ptr, sizeof v.ptr);
    }
    size_t off = (size_t)(dst.ptr - c->lo);
    if (__builtin_expect((off & (sizeof(uintptr_t) - 1)) == 0, 1)) {
        if (v.cap != 0) {
            uint64_t *aux = gm_safe_ensure_aux(c);
            if (__builtin_expect(aux != NULL, 1)) GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], v.cap, __ATOMIC_RELAXED);
            else gm_safe_expose(v.cap);
        } else {
            uint64_t *aux = GM_SAFE_ONCE(c->aux);
            if (aux != NULL) GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], 0ULL, __ATOMIC_RELAXED);
        }
    } else {
        uint64_t *aux = GM_SAFE_ONCE(c->aux);
        if (aux != NULL) gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
    }
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, sizeof(uintptr_t));
}

GM_SAFE_ACCESS void gm_safe_load_bytes(gm_sptr src, void *dst, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    (void)gm_safe_check_r(src, len, file, line, col);
    memcpy(dst, (const void *)src.ptr, len);
}

GM_SAFE_ACCESS void gm_safe_store_bytes(gm_sptr dst, const void *src, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *c = gm_safe_check_w(dst, len, file, line, col);
    memcpy((void *)dst.ptr, src, len);
    uint64_t *aux = GM_SAFE_ONCE(c->aux);
    if (__builtin_expect(aux != NULL, 0)) gm_safe_clear_aux(aux, (size_t)(dst.ptr - c->lo), len);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, (size_t)(dst.ptr - c->lo), len);
}

static inline void gm_safe_memset(gm_sptr dst, int val, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *c = gm_safe_check_w(dst, len, file, line, col);
    memset((void *)dst.ptr, val, len);
    uint64_t *aux = GM_SAFE_ONCE(c->aux);
    if (__builtin_expect(aux != NULL, 0)) gm_safe_clear_aux(aux, (size_t)(dst.ptr - c->lo), len);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, (size_t)(dst.ptr - c->lo), len);
}

/* ---- views ----
 * What the accesses of a stretch of code to one object need of its record, read once. The
 * compiler uses views only where nothing between two accesses can free an object or let its
 * memory be used again (cgen/safe_views.gm), so what a view says stays true: another thread may
 * free the object meanwhile, but its memory waits for this thread. An access through a view
 * compares the handle and the bounds; if either does not fit, or the object is one of the
 * unusual kinds, which have no view, the whole check decides. */
typedef struct {
    uint64_t cap;
    uintptr_t lo;
    size_t r, w;        /* the bytes that can be read and written */
    gm_cap *c;
    uintptr_t at;       /* the start of a variable in the object, */
    size_t r_at, w_at;  /* and the bytes that can be read and written from there on */
} gm_safe_view;
#define gm_safe_null ((gm_sptr){0, 0})

/* The rare way out of an access, which must not cost the usual way its registers. */
#if defined(__clang__) && (defined(__x86_64__) || defined(__aarch64__)) && !defined(_WIN32)
#define GM_SAFE_COLD __attribute__((noinline, cold, preserve_most))
#else
#define GM_SAFE_COLD __attribute__((noinline, cold))
#endif

GM_API GM_SAFE_COLD void gm_safe_slow_r(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col);
GM_API GM_SAFE_COLD void gm_safe_slow_store(gm_sptr p, const void *src, size_t len, const char *file, uint32_t line, uint32_t col);
GM_API GM_SAFE_COLD gm_sptr gm_safe_slow_load_ptr(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API GM_SAFE_COLD void gm_safe_slow_store_ptr(gm_sptr p, gm_sptr v, const char *file, uint32_t line, uint32_t col);

/* A local ended: the views say nothing about it any more. */
#define GM_SAFE_FORGET(v) ((v) = (gm_safe_view){0})

#define GM_CAP_NO_VIEW (GM_CAP_FREED | GM_CAP_FOREIGN | GM_CAP_IN_C | GM_CAP_LENT)

GM_SAFE_ACCESS void gm_safe_open(gm_safe_view *v, uint64_t h) {
    if (h == v->cap) return;
    gm_cap *c = GM_CAP_AT((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = c->gen_flags;
    bool ok = true;
    if (__builtin_expect(((gf ^ (h & GM_CAP_GEN_MASK)) & (GM_CAP_GEN_MASK | GM_CAP_STACK | GM_CAP_TLS | GM_CAP_NO_VIEW)) != 0, 0)) {
        ok = ((gf ^ h) & GM_CAP_GEN_MASK) == 0 && (gf & GM_CAP_NO_VIEW) == 0 && !GM_SAFE_UNSHARED(c, gf);
    }
    v->cap = h;
    v->lo = c->lo;
    v->r = ok ? c->r_size : 0;
    v->w = ok ? c->w_size : 0;
    v->c = c;
    v->at = 0;
    v->r_at = v->w_at = 0;
}

/* Whether the `len` (not 0) bytes at `p` can be read (or written) as the view says; it is
 * opened for them. If `size` is not 0 they are part of the variable of `size` bytes at `base`:
 * then the check is of the whole variable, and the next access to a part of it, whichever,
 * asks the same again, which the C compiler sees. */
GM_SAFE_ACCESS bool gm_safe_in_view(gm_safe_view *v, gm_sptr base, size_t size, gm_sptr p, size_t len, bool write) {
    gm_safe_open(v, p.cap);
    if (size != 0) {
        if (base.ptr != v->at) {
            size_t off = (size_t)(base.ptr - v->lo);
            v->at = base.ptr;
            v->r_at = off <= v->r ? v->r - off : 0;
            v->w_at = off <= v->w ? v->w - off : 0;
        }
        if (__builtin_expect(size <= (write ? v->w_at : v->r_at), 1)) return true;
    }
    size_t all = write ? v->w : v->r;
    return __builtin_expect(len <= all && p.ptr - v->lo <= all - len, 1);
}
#define GM_SAFE_WORD_AT(v, p) ((((p).ptr | ((p).ptr - (v)->lo)) & (sizeof(uintptr_t) - 1)) == 0)

GM_SAFE_ACCESS void gm_safe_view_load_bytes(gm_safe_view *v, gm_sptr base, size_t whole, gm_sptr p, void *dst, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    if (!gm_safe_in_view(v, base, whole, p, len, false)) gm_safe_slow_r(p, len, file, line, col);
    memcpy(dst, (const void *)p.ptr, len);
}

GM_SAFE_ACCESS void gm_safe_view_store_bytes(gm_safe_view *v, gm_sptr base, size_t whole, gm_sptr p, const void *src, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    if (!gm_safe_in_view(v, base, whole, p, len, true)) {
        gm_safe_slow_store(p, src, len, file, line, col);
        return;
    }
    memcpy((void *)p.ptr, src, len);
    uint64_t *aux = GM_SAFE_ONCE(v->c->aux);
    if (__builtin_expect(aux != NULL, 0)) {
        size_t off = (size_t)(p.ptr - v->lo);
        if (len == sizeof(uintptr_t) && off % sizeof(uintptr_t) == 0) GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], 0ULL, __ATOMIC_RELAXED);
        else gm_safe_clear_aux(aux, off, len);
    }
}

GM_SAFE_ACCESS gm_sptr gm_safe_view_load_ptr(gm_safe_view *v, gm_sptr base, size_t whole, gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    if (!gm_safe_in_view(v, base, whole, p, sizeof(uintptr_t), false) || !GM_SAFE_WORD_AT(v, p)) return gm_safe_slow_load_ptr(p, file, line, col);
    uintptr_t a = GM_SAFE_ONCE(*(uintptr_t *)p.ptr);
    uint64_t *aux = GM_SAFE_ONCE(v->c->aux);
    return (gm_sptr){a, aux != NULL ? GM_SAFE_ONCE(aux[(p.ptr - v->lo) / sizeof(uintptr_t)]) : 0};
}

GM_SAFE_ACCESS void gm_safe_view_store_ptr(gm_safe_view *v, gm_sptr base, size_t whole, gm_sptr p, gm_sptr x, const char *file, uint32_t line, uint32_t col) {
    uint64_t *aux = NULL;
    if (gm_safe_in_view(v, base, whole, p, sizeof(uintptr_t), true) && GM_SAFE_WORD_AT(v, p)) aux = GM_SAFE_ONCE(v->c->aux);
    if (__builtin_expect(aux == NULL, 0)) {
        gm_safe_slow_store_ptr(p, x, file, line, col);
        return;
    }
    GM_SAFE_STORE((uintptr_t *)p.ptr, x.ptr, __ATOMIC_RELAXED);
    GM_SAFE_STORE(&aux[(p.ptr - v->lo) / sizeof(uintptr_t)], x.cap, __ATOMIC_RELAXED);
}

/* Small values that hold pointers, most of them slices. */
GM_SAFE_ACCESS void gm_safe_view_load_sb(gm_safe_view *v, gm_sptr base, size_t whole, gm_sptr p, uint8_t *b, uint64_t *caps, size_t size, size_t nwords,
                                         const char *file, uint32_t line, uint32_t col) {
    if (size <= 4 * sizeof(uintptr_t) && size == nwords * sizeof(uintptr_t)) {
        if (gm_safe_in_view(v, base, whole, p, size, false) && GM_SAFE_WORD_AT(v, p)) {
            uint64_t *aux = GM_SAFE_ONCE(v->c->aux);
            size_t w = (p.ptr - v->lo) / sizeof(uintptr_t);
            for (size_t k = 0; k < nwords; k++) {
                uintptr_t a = GM_SAFE_ONCE(((uintptr_t *)p.ptr)[k]);
                memcpy(b + k * sizeof a, &a, sizeof a);
                caps[k] = aux != NULL ? GM_SAFE_ONCE(aux[w + k]) : 0;
            }
            return;
        }
    }
    gm_safe_load_sb(p, b, caps, size, nwords, file, line, col);
}

GM_SAFE_ACCESS void gm_safe_view_store_sb(gm_safe_view *v, gm_sptr base, size_t whole, gm_sptr p, const uint8_t *b, const uint64_t *caps, size_t size, size_t nwords,
                                          const char *file, uint32_t line, uint32_t col) {
    if (size <= 4 * sizeof(uintptr_t) && size == nwords * sizeof(uintptr_t)) {
        uint64_t *aux = NULL;
        if (gm_safe_in_view(v, base, whole, p, size, true) && GM_SAFE_WORD_AT(v, p)) aux = GM_SAFE_ONCE(v->c->aux);
        if (__builtin_expect(aux != NULL, 1)) {
            size_t w = (p.ptr - v->lo) / sizeof(uintptr_t);
            for (size_t k = 0; k < nwords; k++) {
                uintptr_t a;
                memcpy(&a, b + k * sizeof a, sizeof a);
                GM_SAFE_STORE((uintptr_t *)p.ptr + k, a, __ATOMIC_RELAXED);
                GM_SAFE_STORE(&aux[w + k], caps[k], __ATOMIC_RELAXED);
            }
            return;
        }
    }
    gm_safe_store_sb(p, b, caps, size, nwords, file, line, col);
}

/* Clears shadow capabilities overlapping [off, off + len) in an in-flight gm_sb value. */
static inline void gm_safe_val_clear_caps(uint64_t *c, size_t c_len, size_t off, size_t len) {
    if (c == NULL || len == 0) return;
    size_t pb = sizeof(uintptr_t);
    size_t w0 = off / pb;
    size_t w1 = (off + len - 1) / pb;
    for (size_t w = w0; w <= w1 && w < c_len; w++) c[w] = 0;
}

static inline gm_sptr gm_safe_val_load_ptr(const uint8_t *b, const uint64_t *c, size_t c_len, size_t off) {
    uintptr_t v;
    memcpy(&v, b + off, sizeof v);
    uint64_t cap = (c != NULL && (off & (sizeof(uintptr_t) - 1)) == 0 && (off / sizeof(uintptr_t)) < c_len)
                 ? c[off / sizeof(uintptr_t)] : 0;
    return (gm_sptr){v, cap};
}

static inline void gm_safe_val_store_ptr(uint8_t *b, uint64_t *c, size_t c_len, size_t off, gm_sptr v) {
    memcpy(b + off, &v.ptr, sizeof v.ptr);
    if (c == NULL) return;
    if ((off & (sizeof(uintptr_t) - 1)) == 0 && (off / sizeof(uintptr_t)) < c_len) {
        c[off / sizeof(uintptr_t)] = v.cap;
    } else {
        gm_safe_val_clear_caps(c, c_len, off, sizeof(uintptr_t));
    }
}

static inline void gm_safe_val_load_sb(const uint8_t *src_b, const uint64_t *src_c, size_t src_clen, size_t off,
                                       uint8_t *dst_b, uint64_t *dst_c, size_t size, size_t dst_clen) {
    memcpy(dst_b, src_b + off, size);
    if (src_c != NULL && (off & (sizeof(uintptr_t) - 1)) == 0) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < dst_clen; k++) dst_c[k] = (k < full && w0 + k < src_clen) ? src_c[w0 + k] : 0;
    } else {
        memset(dst_c, 0, dst_clen * sizeof(uint64_t));
    }
}

static inline void gm_safe_val_store_sb(uint8_t *dst_b, uint64_t *dst_c, size_t dst_clen, size_t off,
                                        const uint8_t *src_b, const uint64_t *src_c, size_t size, size_t src_clen) {
    memcpy(dst_b + off, src_b, size);
    if (dst_c == NULL) return;
    if ((off & (sizeof(uintptr_t) - 1)) == 0) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && w0 + k < dst_clen; k++) {
            dst_c[w0 + k] = (src_c != NULL && k < src_clen) ? src_c[k] : 0;
        }
        if ((size & (sizeof(uintptr_t) - 1)) != 0 && w0 + full < dst_clen) dst_c[w0 + full] = 0;
    } else {
        gm_safe_val_clear_caps(dst_c, dst_clen, off, size);
    }
}

static inline gm_sview gm_safe_mem_view(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return (gm_sview){(const uint8_t *)p.ptr, NULL, 0};
    gm_cap *c = gm_safe_check_r(p, len, file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, len);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t tot = c->orig_size / sizeof(uintptr_t);
        return (gm_sview){(const uint8_t *)p.ptr, aux + w0, tot > w0 ? tot - w0 : 0};
    }
    return (gm_sview){(const uint8_t *)p.ptr, NULL, 0};
}

static inline gm_sview gm_sview_at(gm_sview v, size_t off) {
    if (v.c != NULL && (off & (sizeof(uintptr_t) - 1)) == 0) {
        size_t w = off / sizeof(uintptr_t);
        if (w < v.c_len) return (gm_sview){v.p + off, v.c + w, v.c_len - w};
    }
    return (gm_sview){v.p + off, NULL, 0};
}

#endif /* GM_SAFE */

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

/* A placeholder's format spec (§21.6.1). align: 0 auto, 1 left, 2 right, 3 center; kind:
 * 0 display, 1 x, 2 X, 3 o, 4 b, 5 e; precision -1 when absent. */
typedef struct {
    uint8_t fill, align, plus, alt, zero, kind;
    uint32_t width;
    int32_t precision;
} gm_spec;

#define GM_VIEW_SCRATCH 48
#ifdef GM_SAFE
GM_API void gm_format(gm_buf *out, const gm_type *t, gm_sview v, bool top);
/* Also sets *cap to the capability of *data if it is the program's own memory, else to 0. */
GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, gm_sview v, const void **data, uint64_t *cap);
GM_API _Noreturn void gm_trap_unwrap(const gm_type *t, gm_sview v, const char *file, uint32_t line, uint32_t col);
GM_API void gm_format_spec(gm_buf *out, const gm_type *t, gm_sview v, const gm_spec *s);
#else
/* Appends the display form of the value of type t at address v (§21.6.1). `top` is true for
 * the argument itself: a []u8 / []const u8 slice is then written raw, otherwise quoted. */
GM_API void gm_format(gm_buf *out, const gm_type *t, const void *v, bool top);
/* The display form of the value of type t at address v, as `gm_format` with `top` gives
 * it, where it already is or can cheaply be put: a string's own bytes, the digits of an
 * integer in `scratch` (GM_VIEW_SCRATCH bytes); any other value is formatted into `b`
 * (empty on entry, to be freed if it has data). Sets *data and returns the length. */
GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, const void *v, const void **data);
/* Traps: "unwrap of error value <v>", the error `v` of type `t`. */
GM_API _Noreturn void gm_trap_unwrap(const gm_type *t, const void *v, const char *file, uint32_t line, uint32_t col);
/* Appends the value of type t at address v as a placeholder with the spec s. */
GM_API void gm_format_spec(gm_buf *out, const gm_type *t, const void *v, const gm_spec *s);
#endif

/* A template known when the write runs (the one body that the instances of a generic
 * function share whatever their templates, §21.6.1): its n placeholders, the n + 1 pieces
 * of text around them, and for each placeholder the argument it writes and its spec (fmt,
 * NULL for the default). The tables are static data of the generated code. The field names
 * are words the runtime uses already: an exported Gamma function may not take a name that
 * the runtime uses (§19.4). */
typedef struct {
    const uint8_t *ptr;
    size_t len;
#ifdef GM_SAFE
    uint64_t *cap;
#endif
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
#ifdef GM_SAFE
GM_API gm_sptr gm_args(size_t *count);
GM_API bool gm_env_var(const uint8_t *name, size_t len, gm_sptr *value, size_t *value_len);
#else
GM_API const void *gm_args(size_t *count);
/* Looks up an environment variable; returns false if unset. */
GM_API bool gm_env_var(const uint8_t *name, size_t len, const uint8_t **value, size_t *value_len);
#endif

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
#ifdef GM_SAFE
GM_API int64_t gm_thread_spawn(gm_sptr f, gm_sptr arg);   /* a handle, or an error code */
#else
GM_API int64_t gm_thread_spawn(void *f, void *arg);   /* a handle, or an error code */
#endif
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
#ifdef GM_SAFE
typedef struct { gm_sptr code; void *env; gm_node *cx; } gm_closure;
#else
typedef struct { void *code; void *env; gm_node *cx; } gm_closure;
#endif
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
 * often the one, is looked at inline. */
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

/* The smallest fiber stack (`@min_stack`), and the bytes at its bottom kept for reporting an
   overflow: the compiler's MIN_STACK and STACK_RESERVE (compiler/sema/frame.gm), which a test
   compares with these. */
#define GM_MIN_STACK 16384
#define GM_STACK_RESERVE 8192

typedef struct gm_fiber gm_fiber;
/* Whether the program is built with AddressSanitizer (gcc defines the first, Clang has the
   feature test). */
#if defined(__SANITIZE_ADDRESS__)
#define GM_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define GM_ASAN 1
#endif
#endif
/* A continuation: the suspended fiber and its epoch. The layout of `cont(R)`. */
#ifdef GM_SAFE
/* The fiber's number, from which its record is found: a program may make up a value of a
 * continuation, or keep one for longer than the fiber's thread runs. */
typedef struct { uintptr_t fiber; uintptr_t epoch; } gm_cont;
#else
typedef struct { gm_fiber *fiber; uintptr_t epoch; } gm_cont;
#endif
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
    void *frame, *env, *arg;
#ifdef GM_SAFE
    gm_sptr fn;
    gm_safe_frame_cap *safe_caps;
    uintptr_t safe_id;          /* its number, from 1 (gm_cont) */
    uint8_t *safe_stack;        /* the memory it runs on, which the program cannot reach */
    size_t safe_stack_len;
    uint64_t safe_lent;         /* or (freestanding) the program's memory that it runs on */
#else
    void *fn;
#endif
    gm_node *cx, *inst;
#ifdef GM_ASAN
    /* For AddressSanitizer: the fiber's stack, and the stack of the code that ran it last,
       to which it switches back. */
    const void *stack_lo, *from_lo;
    size_t stack_len, from_len;
#endif
};

enum { GM_FB_NEW, GM_FB_RUNNING, GM_FB_SUSPENDED, GM_FB_DONE };

/* Creates a fiber of `w` on the memory [stack, stack + len), which will run start(fiber).
 * `arg_size` bytes at the top of the stack are reserved for fiber->arg. Traps if the stack
 * is smaller than GM_MIN_STACK (checked). */
#ifdef GM_SAFE
GM_API gm_fiber *gm_fiber_new(gm_with *w, gm_sptr stack, size_t len, void (*start)(gm_fiber *), size_t arg_size,
                              const char *file, uint32_t line, uint32_t col);
#else
GM_API gm_fiber *gm_fiber_new(gm_with *w, uint8_t *stack, size_t len, void (*start)(gm_fiber *), size_t arg_size,
                              const char *file, uint32_t line, uint32_t col);
#endif
/* Registers a new fiber as suspended on `w` (made by @fiber) and returns its continuation. */
GM_API gm_cont gm_fiber_cont(gm_with *w, gm_fiber *fb);
/* Checked builds compare each frame's address with the lowest address the running stack
   may use: the fiber's limit, or the thread's (§14.1, §18). */
#if defined(GM_ASAN)
/* AddressSanitizer may place frames on a separate "fake stack", so frame addresses say
   nothing about the stack's depth; ASan reports overflows itself. */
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
/* The position of the caller on the running stack: its frame address. Not the address of a
   local, which AddressSanitizer's use-after-return checks move to a fake stack. */
GM_API uintptr_t gm_stack_position(void);
/* How many times their usual size the program's stack frames are: AddressSanitizer puts
   guard zones around locals. */
GM_API uint32_t gm_frame_scale(void);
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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0sf3pni3nd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2ik5bo8hkp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4933b0isai_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k94t53tm0ps_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgmh5kmlumn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgmuvj46cmf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kno6is0hluv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kptpc7q7hc4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks4ac8kcd11_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; unsigned __int128 f1; } gm_tou0girmhri5g;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t15hmfia7l7vj f0; } gm_t9qn66h8f0ski;
typedef struct { gm_tkaapcii86udk f0; uint8_t f1; uint8_t pe[7]; } gm_tab260m0n3sqj;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
_Static_assert(sizeof(gm_tou0girmhri5g) == 32 && _Alignof(gm_tou0girmhri5g) == 16 && offsetof(gm_tou0girmhri5g, f0) == 0 && offsetof(gm_tou0girmhri5g, f1) == 16, "layout of `([]u8, u128)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9qn66h8f0ski) == 12 && _Alignof(gm_t9qn66h8f0ski) == 4 && offsetof(gm_t9qn66h8f0ski, f0) == 0, "layout of `(Builtin,)`");
_Static_assert(sizeof(gm_tab260m0n3sqj) == 32 && _Alignof(gm_tab260m0n3sqj) == 8 && offsetof(gm_tab260m0n3sqj, f0) == 0 && offsetof(gm_tab260m0n3sqj, f1) == 24, "layout of `?Place`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
typedef struct { void * f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_t2i13nq5toap9;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_thf8as07kj3uj;
typedef struct { gm_t6evimt84lndq f0; uint8_t f1; uint8_t pe[15]; } gm_tjoi8o798ne9k;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
_Static_assert(sizeof(gm_t2i13nq5toap9) == 64 && _Alignof(gm_t2i13nq5toap9) == 16 && offsetof(gm_t2i13nq5toap9, f0) == 0 && offsetof(gm_t2i13nq5toap9, f1) == 16, "layout of `(frame: ^Frame, value: Value)`");
typedef struct { gm_t5sshbe29di0m f0; uint8_t f1; uint8_t pe[7]; } gm_t4i3pu9sf6271;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; gm_tjoi8o798ne9k f2; } gm_ta160mkacvukc;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_tjoi8o798ne9k f1; } gm_tbnj1edh31eaa;
_Static_assert(sizeof(gm_thf8as07kj3uj) == 64 && _Alignof(gm_thf8as07kj3uj) == 16 && offsetof(gm_thf8as07kj3uj, f0) == 0 && offsetof(gm_thf8as07kj3uj, f1) == 16, "layout of `(usize, Value)`");
_Static_assert(sizeof(gm_tjoi8o798ne9k) == 64 && _Alignof(gm_tjoi8o798ne9k) == 16 && offsetof(gm_tjoi8o798ne9k, f0) == 0 && offsetof(gm_tjoi8o798ne9k, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_ta160mkacvukc v0; gm_tbl8il92l97ut v1; gm_t2i13nq5toap9 v2; gm_tbnj1edh31eaa v3; void * v4; gm_tbgd14esf0jvi v5; } f1; } gm_t39uai1ajk3qv;
_Static_assert(sizeof(gm_t4i3pu9sf6271) == 104 && _Alignof(gm_t4i3pu9sf6271) == 8 && offsetof(gm_t4i3pu9sf6271, f0) == 0 && offsetof(gm_t4i3pu9sf6271, f1) == 96, "layout of `?Rat`");
_Static_assert(sizeof(gm_ta160mkacvukc) == 80 && _Alignof(gm_ta160mkacvukc) == 16 && offsetof(gm_ta160mkacvukc, f0) == 0 && offsetof(gm_ta160mkacvukc, f1) == 8 && offsetof(gm_ta160mkacvukc, f2) == 16, "layout of `(frame: ^Frame, label: u32, value: ?Value)`");
_Static_assert(sizeof(gm_tbnj1edh31eaa) == 80 && _Alignof(gm_tbnj1edh31eaa) == 16 && offsetof(gm_tbnj1edh31eaa, f0) == 0 && offsetof(gm_tbnj1edh31eaa, f1) == 16, "layout of `(with_id: u32, value: ?Value)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; double v1; } f1; } gm_t26jhpkpc0sda;
_Static_assert(sizeof(gm_t39uai1ajk3qv) == 96 && _Alignof(gm_t39uai1ajk3qv) == 16 && offsetof(gm_t39uai1ajk3qv, f0) == 0 && offsetof(gm_t39uai1ajk3qv, f1) == 16, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_tkaapcii86udk v1; } f1; } gm_t5kq49rr2n9f8;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_b16_8 v1; } f1; } gm_t65n7r6ql4pgd;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; unsigned __int128 v1; } f1; } gm_t8carr7mku484;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; } f1; } gm_t9j082e6qvnjj;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_t6evimt84lndq v1; } f1; } gm_ttk92ufj2f6eh;
_Static_assert(sizeof(gm_t26jhpkpc0sda) == 112 && _Alignof(gm_t26jhpkpc0sda) == 16 && offsetof(gm_t26jhpkpc0sda, f0) == 0 && offsetof(gm_t26jhpkpc0sda, f1) == 16, "layout of `Flow!f64`");
_Static_assert(sizeof(gm_t5kq49rr2n9f8) == 112 && _Alignof(gm_t5kq49rr2n9f8) == 16 && offsetof(gm_t5kq49rr2n9f8, f0) == 0 && offsetof(gm_t5kq49rr2n9f8, f1) == 16, "layout of `Flow!Place`");
_Static_assert(sizeof(gm_t65n7r6ql4pgd) == 112 && _Alignof(gm_t65n7r6ql4pgd) == 16 && offsetof(gm_t65n7r6ql4pgd, f0) == 0 && offsetof(gm_t65n7r6ql4pgd, f1) == 16, "layout of `Flow![]Value`");
_Static_assert(sizeof(gm_t8carr7mku484) == 112 && _Alignof(gm_t8carr7mku484) == 16 && offsetof(gm_t8carr7mku484, f0) == 0 && offsetof(gm_t8carr7mku484, f1) == 16, "layout of `Flow!u128`");
_Static_assert(sizeof(gm_t9j082e6qvnjj) == 112 && _Alignof(gm_t9j082e6qvnjj) == 16 && offsetof(gm_t9j082e6qvnjj, f0) == 0 && offsetof(gm_t9j082e6qvnjj, f1) == 16, "layout of `Flow!()`");
_Static_assert(sizeof(gm_ttk92ufj2f6eh) == 112 && _Alignof(gm_ttk92ufj2f6eh) == 16 && offsetof(gm_ttk92ufj2f6eh, f0) == 0 && offsetof(gm_ttk92ufj2f6eh, f1) == 16, "layout of `Flow!Value`");
struct gm_fr_abs_4us7vu2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_abs_v7cf214 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_add_420lj6o {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_add_rukn8ev {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_append_sajo2rq {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_big_float_jmiufgl {
    gm_frame h;
    gm_tbil905j7kv47 l1; /* i */
    double ret;
};
struct gm_fr_big_of_1cq0qao {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_bit_4j6pkur {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_builtin_psq6ql3 {
    gm_frame h;
    void * l0; /* m */
    gm_t15hmfia7l7vj l1; /* op */
    gm_b16_8 l2; /* args */
    void * l3; /* e */
    void * l4; /* tys */
    gm_tl874t2atnlh3 l5; /* span */
    uint8_t l6; /* ok */
    gm_t6evimt84lndq l7; /* msg */
    gm_b16_8 l8; /* text */
    gm_b16_8 l9; /* vals */
    gm_t6evimt84lndq l10; /* x */
    gm_t88rcucg1b7uk l11; /* at */
    unsigned __int128 l12; /* bits */
    uint8_t l13; /* b */
    double l14; /* f */
    uint32_t l15; /* i */
    gm_tbil905j7kv47 l16; /* tag */
    unsigned __int128 l17; /* bits */
    double l18; /* f */
    gm_tbil905j7kv47 l19; /* i */
    unsigned __int128 l20; /* bits */
    gm_tbil905j7kv47 l21; /* v */
    gm_t5sshbe29di0m l22; /* r */
    gm_t88rcucg1b7uk l23; /* t */
    unsigned __int128 l24; /* bits */
    gm_tbil905j7kv47 l25; /* v */
    gm_t5sshbe29di0m l26; /* r */
    double l27; /* f */
    gm_t5sshbe29di0m l28; /* q */
    gm_t5sshbe29di0m l29; /* r */
    gm_t5sshbe29di0m l30; /* r */
    gm_tbil905j7kv47 l31; /* v */
    unsigned __int128 l32; /* bits */
    double l33; /* f */
    gm_t5sshbe29di0m l34; /* q */
    gm_t6evimt84lndq l35; /* y */
    unsigned __int128 l36; /* a */
    unsigned __int128 l37; /* b */
    int32_t l38; /* c */
    double l39; /* a */
    double l40; /* b */
    unsigned __int128 l41; /* v */
    unsigned __int128 l42; /* lo */
    unsigned __int128 l43; /* hi */
    gm_tbil905j7kv47 l44; /* a */
    unsigned __int128 l45; /* bits */
    gm_tbil905j7kv47 l46; /* v */
    gm_t5sshbe29di0m l47; /* r */
    gm_tbil905j7kv47 l48; /* a */
    double l49; /* f */
    unsigned __int128 l50; /* a */
    unsigned __int128 l51; /* b */
    gm_tbil905j7kv47 l52; /* d */
    gm_t9qkh0rsooc8d l53; /* flavor */
    unsigned __int128 l54; /* base */
    unsigned __int128 l55; /* n */
    gm_tbil905j7kv47 l56; /* exact */
    gm_t88rcucg1b7uk l57; /* t */
    gm_t5sshbe29di0m l58; /* r */
    uint8_t l59; /* fits */
    gm_b16_8 l60; /* text */
    double l61; /* f */
    double l62; /* f */
    double l63; /* f */
    double l64; /* f */
    uint32_t l65; /* i */
    gm_tbil905j7kv47 l66; /* tag */
    uint64_t l67; /* n */
    gm_tab260m0n3sqj l68; /* start */
    void * l69; /* a */
    gm_to6glrduves6o l70; /* sl */
    unsigned __int128 l71; /* bits */
    __int128 l72; /* i */
    uint64_t l73; /* k */
    gm_tkaapcii86udk l74; /* pl */
    gm_tkaapcii86udk l75; /* pl */
    gm_tkaapcii86udk l76; /* pl */
    void * l77; /* a */
    gm_t6evimt84lndq l78; /* v */
    gm_to6glrduves6o l79; /* d */
    gm_to6glrduves6o l80; /* s */
    gm_trqfvmjtt4sij l81; /* elems */
    uint64_t l82; /* <tmp> */
    uint64_t l83; /* <tmp> */
    uint64_t l84; /* k */
    gm_b16_8 l85; /* <tmp> */
    uint64_t l86; /* <tmp> */
    uint64_t l87; /* k */
    gm_t6evimt84lndq l88; /* v */
    unsigned __int128 l89; /* bits */
    gm_trqfvmjtt4sij l90; /* path */
    double l91; /* f */
    unsigned __int128 l92; /* raw */
    gm_ttovhfee8mf28 l93; /* info */
    uint32_t l94; /* n */
    unsigned __int128 l95; /* v */
    gm_closure l96; /* bit */
    unsigned __int128 l97; /* r */
    uint32_t l98; /* c */
    uint32_t l99; /* c */
    uint32_t l100; /* c */
    uint32_t l101; /* <tmp> */
    uint32_t l102; /* <tmp> */
    uint32_t l103; /* i */
    uint32_t l104; /* <tmp> */
    uint32_t l105; /* <tmp> */
    uint32_t l106; /* i */
    uint32_t l107; /* <tmp> */
    uint32_t l108; /* <tmp> */
    uint32_t l109; /* i */
    unsigned __int128 l110; /* amount_bits */
    gm_tbil905j7kv47 l111; /* amount */
    uint32_t l112; /* k */
    uint32_t l113; /* <tmp> */
    uint32_t l114; /* <tmp> */
    uint32_t l115; /* i */
    unsigned __int128 l116; /* seed */
    uint64_t l117; /* h */
    gm_t15hmfia7l7vj l118; /* other */
    gm_ttk92ufj2f6eh l119;
    gm_t6evimt84lndq l120;
    gm_ttk92ufj2f6eh l121;
    gm_th2lqbo77pvsc l122;
    gm_b16_8 l123;
    gm_t65n7r6ql4pgd l124;
    gm_ttk92ufj2f6eh l125;
    gm_ttk92ufj2f6eh l126;
    gm_ttk92ufj2f6eh l127;
    gm_tlehlk3mrhb8h l128;
    gm_t26jhpkpc0sda l129;
    unsigned __int128 l130;
    gm_t26jhpkpc0sda l131;
    gm_tttf9il9dihkp l132;
    gm_ttk92ufj2f6eh l133;
    gm_tlehlk3mrhb8h l134;
    gm_t26jhpkpc0sda l135;
    gm_tlehlk3mrhb8h l136;
    gm_t26jhpkpc0sda l137;
    gm_tttf9il9dihkp l138;
    gm_ttk92ufj2f6eh l139;
    uint8_t l140;
    gm_ttk92ufj2f6eh l141;
    gm_tlehlk3mrhb8h l142;
    gm_ttk92ufj2f6eh l143;
    uint8_t l144;
    gm_t4i3pu9sf6271 l145;
    uint8_t l146;
    gm_t4i3pu9sf6271 l147;
    gm_tbil905j7kv47 l148;
    gm_ttk92ufj2f6eh l149;
    gm_ttk92ufj2f6eh l150;
    gm_ttk92ufj2f6eh l151;
    gm_ttk92ufj2f6eh l152;
    gm_ttk92ufj2f6eh l153;
    gm_ttk92ufj2f6eh l154;
    gm_ttk92ufj2f6eh l155;
    gm_ttk92ufj2f6eh l156;
    gm_ttk92ufj2f6eh l157;
    gm_ttk92ufj2f6eh l158;
    gm_ttk92ufj2f6eh l159;
    double l160;
    uint8_t l161;
    uint8_t l162;
    gm_ttk92ufj2f6eh l163;
    gm_ttk92ufj2f6eh l164;
    gm_ttk92ufj2f6eh l165;
    gm_ttk92ufj2f6eh l166;
    uint8_t l167;
    gm_ttk92ufj2f6eh l168;
    gm_t8carr7mku484 l169;
    gm_ttk92ufj2f6eh l170;
    gm_ttk92ufj2f6eh l171;
    uint8_t l172;
    gm_ttk92ufj2f6eh l173;
    gm_ttk92ufj2f6eh l174;
    gm_ttk92ufj2f6eh l175;
    gm_tttf9il9dihkp l176;
    __int128 l177;
    uint8_t l178;
    gm_t5kq49rr2n9f8 l179;
    gm_t6evimt84lndq l180;
    gm_ttk92ufj2f6eh l181;
    gm_ttk92ufj2f6eh l182;
    gm_thf8as07kj3uj l183;
    gm_t9j082e6qvnjj l184;
    gm_ttk92ufj2f6eh l185;
    gm_ttk92ufj2f6eh l186;
    gm_t26jhpkpc0sda l187;
    gm_ttk92ufj2f6eh l188;
    uint64_t l189;
    gm_tf5srh4mp4b3i l190;
    gm_ttk92ufj2f6eh l191;
    gm_t9j082e6qvnjj l192;
    gm_ttk92ufj2f6eh ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    int32_t ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_copy_pmkg67r {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_div_floor_u3mfihk {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* q */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_0sujqbp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o6d0gj1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u0vfg08 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ven7kt5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_i128_1n0s49q {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_from_u128_gl5fk0t {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_from_u128_pgnduj3 {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* z */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_6b0rbab {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_ud13q5v {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_is_integer_ab2ohk2 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_is_negative_k87pp3n {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_negative_rb46l9j {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_0202sdh_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_pow_mhlb5fr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* base */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_push_0pgacsj_2 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rem_ib4l1vl {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_sign_ifheigi {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    int32_t ret;
};
struct gm_fr_sub_njblicf {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_sub_pktm5cr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_u128_6mpj0l5 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_to_u64_m01t1da {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_to_u64_r5ea3is {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_unit_value_evae6mr {
    gm_frame h;
    gm_t6evimt84lndq ret;
};
struct gm_fr_unsupported_2seq49l {
    gm_frame h;
    gm_t39uai1ajk3qv ret;
};
struct gm_fr_wrap_bt8r149 {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
GM_NOINLINE int gm_c_builtin_psq6ql3_1424(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_210(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_283(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_570(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_1424(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_210(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_283(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_570(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_args_6f16vj1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_args_6f16vj1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_bit_4j6pkur(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_copy_nk4jid6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_copy_nk4jid6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hv2i2f(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hv2i2f_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_ttovhfee8mf28 gm_f_int_info_2r9qb5n(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __int128 gm_f_int_value_6hmh8tj(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_rb46l9j(const void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_nf7o5kl(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_mask_gbhl4hp(uint32_t a0);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_70le0lp(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_70le0lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void gm_f_no_address_pa23074(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_no_address_pa23074_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_offset_nkn711s(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_offset_nkn711s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_place_9889dgp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_place_9889dgp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pow_ae3hesl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pow_ae3hesl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_reinterpret_jmr6jts(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_reinterpret_jmr6jts_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_round_float_saju9fu(void *gm_out, void * a0, double a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0);
__attribute__((aligned(4))) void gm_f_store_kejn5q1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_store_kejn5q1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
__attribute__((aligned(4))) void gm_f_trap_jftbss6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_trap_jftbss6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_variant_tag_4pbamin(void *gm_out, void * a0, gm_csguankko4lmhd a1, uint32_t a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_k0sf3pni3nd_t gm_k0sf3pni3nd[1] __attribute__((aligned(8)));
extern const gm_k2ik5bo8hkp_t gm_k2ik5bo8hkp[1] __attribute__((aligned(8)));
extern const gm_k4933b0isai_t gm_k4933b0isai[1] __attribute__((aligned(8)));
extern const gm_k94t53tm0ps_t gm_k94t53tm0ps[1] __attribute__((aligned(8)));
extern const gm_kgmh5kmlumn_t gm_kgmh5kmlumn[1] __attribute__((aligned(8)));
extern const gm_kgmuvj46cmf_t gm_kgmuvj46cmf[1] __attribute__((aligned(8)));
extern const gm_kno6is0hluv_t gm_kno6is0hluv[1] __attribute__((aligned(8)));
extern const gm_kptpc7q7hc4_t gm_kptpc7q7hc4[1] __attribute__((aligned(8)));
extern const gm_ks4ac8kcd11_t gm_ks4ac8kcd11[1] __attribute__((aligned(8)));
extern const uint8_t gm_s13hosdv3k3g6[21];
extern const uint8_t gm_s2kubr08sqj72[15];
extern const uint8_t gm_s3hk0qho201np[110];
extern const uint8_t gm_s9o2c36nosv54[41];
extern const uint8_t gm_sciu02cqahje3[52];
extern const uint8_t gm_sckeklr60tlq3[34];
extern const uint8_t gm_sd3b7a2bnmpef[25];
extern const uint8_t gm_sdpkj0pb6qtc0[33];
extern const uint8_t gm_seg4idqqmijmd[34];
extern const uint8_t gm_sjn4krvshoajd[26];
extern const uint8_t gm_sjrfhni982v07[32];
extern const uint8_t gm_smqhtg33814q9[23];
extern const uint8_t gm_smr3su985na96[16];
extern const uint8_t gm_spi8n2atkg603[17];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcicq0s9qknrke[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srffcdgl461h6[15];
extern const uint8_t gm_su1oqg46rlg2d[10];
extern const uint8_t gm_sv7lsha1e0i8r[13];
extern const uint8_t gm_svpofgjtij7vj[4];
extern const gm_tmpl gm_tpl0j5bgvjcbn0u;
extern const gm_tmpl gm_tpl15v8rvh46nek;
extern const gm_tmpl gm_tpl4isjs1bg9fhg;
extern const gm_tmpl gm_tpl598lk1ciiqvp;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_abs_4us7vu2 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t2), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_abs_4us7vu2(t3);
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
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_abs_4us7vu2(t3);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_add_rukn8ev((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_add_rukn8ev_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_add_rukn8ev F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t3, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_append_sajo2rq F;
    gm_b16_8 gm_l0; /* path */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    uint64_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_append_sajo2rq F;
    gm_b16_8 gm_l0; /* path */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_extend_ll5819n_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    uint64_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_bit_4j6pkur(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_bit_4j6pkur F;
    uint32_t gm_l0; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = GM_LD(unsigned __int128, ((uint8_t *)&((struct gm_fr_builtin_psq6ql3 *)((&F.h)->up))->l95));
    uint32_t t3 = gm_l0;
    unsigned __int128 t4 = (unsigned __int128)t3;
    unsigned __int128 n5 = (unsigned __int128)t4;
    if (n5 >= 128) gm_trap_shift((uint64_t)n5, "u128", gm_srcicq0s9qknrke, 248, 43);
    unsigned __int128 t6 = (unsigned __int128)(t2 >> (int)n5);
    unsigned __int128 t7 = (unsigned __int128)(t6 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
    uint8_t t8 = ((t7 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits128_jigkui4 F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 t2 = gm_f_wrap_u128_tai5qlf(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_lr3of4i F;
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bit_len_d9k8v6t(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_i1knrgu F;
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_compare_uncu8t8 F;
    int32_t gm_l2; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l3;
    int32_t gm_l4;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t5) {
            gm_l3 = ((int32_t)-1LL);
        } else {
            gm_l3 = ((int32_t)1LL);
        }
        int32_t t6 = gm_l3;
        F.ret = t6;
        goto gm_fret;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    int32_t t11 = gm_f_mag_cmp_4n5ua3o(t8, t10);
    gm_l2 = t11;
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t12) {
        int32_t t13 = gm_l2;
        if (t13 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 174, 22);
        int32_t t14 = (int32_t)((uint32_t)0 - (uint32_t)t13);
        gm_l4 = t14;
    } else {
        int32_t t15 = gm_l2;
        gm_l4 = t15;
    }
    int32_t t16 = gm_l4;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_3k4dvai F;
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
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_bmj0um5 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_f_deinit_v2ik7pl(t3);
    void * t4 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t4), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_v2ik7pl F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 24) + 8));
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 16));
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 24));
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = t11;
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_84b0b46();
    GM_ST(gm_b16_8, ((uint8_t *)t20), t21);
    void * t22 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t22) + 16), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_floor_u3mfihk F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_mod_floor_eqv1ila((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_floor_u3mfihk F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_mod_floor_eqv1ila_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_84b0b46 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)16ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 96, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t13, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        uint64_t t19 = gm_l2;
        uint64_t t20 = gm_l2;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 100, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    GM_ST(gm_b16_8, ((uint8_t *)t28), t37);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 96, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        uint64_t t19 = gm_l2;
        uint64_t t20 = gm_l2;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 100, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    GM_ST(gm_b16_8, ((uint8_t *)t28), t37);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sujqbp F;
    gm_tou0girmhri5g gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sckeklr60tlq3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_6hv2i2f((void *)NULL, cx, NULL, &(*(gm_tou0girmhri5g *)((uint8_t *)a0)), ((void *)&gm_tpl0j5bgvjcbn0u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sujqbp F;
    gm_tou0girmhri5g gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sckeklr60tlq3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_6hv2i2f_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tou0girmhri5g *)((uint8_t *)a0)), ((void *)&gm_tpl0j5bgvjcbn0u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0) {
    struct gm_fr_format_o6d0gj1 F;
    gm_t9qn66h8f0ski gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qn66h8f0ski t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdpkj0pb6qtc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_hmhrs8a((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl598lk1ciiqvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0) {
    struct gm_fr_format_o6d0gj1 F;
    gm_t9qn66h8f0ski gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qn66h8f0ski t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdpkj0pb6qtc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_hmhrs8a_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl598lk1ciiqvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u0vfg08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13hosdv3k3g6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4isjs1bg9fhg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u0vfg08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13hosdv3k3g6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4isjs1bg9fhg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ven7kt5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sciu02cqahje3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl15v8rvh46nek), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ven7kt5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sciu02cqahje3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl15v8rvh46nek), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_ab2ohk2 F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_negative_k87pp3n F;
    GM_STACK_CHECK_SHALLOW(&F, 7u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_sign_ifheigi(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint8_t t3 = (t2 < ((int32_t)0LL));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_rb46l9j(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_negative_rb46l9j F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
    F.ret = t2;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 161, 54);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t5 * 56), 56);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_pow_ae3hesl((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_pow_ae3hesl_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_7o6oubd F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_84b0b46();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hvk9f35 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sign_ifheigi F;
    GM_STACK_CHECK_SHALLOW(&F, 26u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l1;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = ((int32_t)0LL);
        goto gm_fret;
    }
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t4) {
        gm_l1 = ((int32_t)-1LL);
    } else {
        gm_l1 = ((int32_t)1LL);
    }
    int32_t t5 = gm_l1;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u128_6mpj0l5 F;
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t2) {
        memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_low128_j3ssqrq((void *)&(*(gm_t9p38b040grms *)gm_out), &t3);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_m01t1da F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf5srh4mp4b3i t2 = gm_f_to_u64_r5ea3is(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_r5ea3is F;
    unsigned __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_u128_6mpj0l5((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    unsigned __int128 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7;
    uint64_t t8 = (uint64_t)t6;
    gm_tf5srh4mp4b3i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_tf5srh4mp4b3i t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_unit_value_evae6mr F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    void * t4 = gm_f_new_lcff781((void *)NULL, cx, NULL, t3, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4933b0isai)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6evimt84lndq *)gm_out), 0, sizeof (*(gm_t6evimt84lndq *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 16), t4);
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
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_unit_value_evae6mr F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    void * t4 = gm_f_new_lcff781_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k4933b0isai)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6evimt84lndq *)gm_out), 0, sizeof (*(gm_t6evimt84lndq *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 16), t4);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unsupported_2seq49l F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    gm_tbgd14esf0jvi t4;
    GM_ST(uint32_t, (uint8_t *)&t4 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t4 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 16), t3);
    memset(&(*(gm_t39uai1ajk3qv *)gm_out), 0, sizeof (*(gm_t39uai1ajk3qv *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 0), ((uint8_t)5ULL));
    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 16), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wrap_bt8r149 F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_ttovhfee8mf28 gm_l3;
    unsigned __int128 t2 = gm_l1;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_ttovhfee8mf28 t5 = gm_f_int_info_2r9qb5n(t3, GM_CONV(gm_csguankko4lmhd, t4));
    gm_l3 = t5;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
    unsigned __int128 t7 = gm_f_mask_gbhl4hp(t6);
    unsigned __int128 t8 = (unsigned __int128)(t2 & t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
GM_NOINLINE int gm_c_builtin_psq6ql3_1424(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t1425 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t1426 = (uint8_t)(t1425 == ((uint8_t)66ULL));
        if (!t1426) {
            goto gm_lb205;
        }
        {
            {
                void * t1427 = GM_LD(void *, ((uint8_t *)&F.l9));
                uint64_t t1428 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1428)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1428, gm_srcicq0s9qknrke, 290, 26);
                uint8_t t1429 = GM_LD(uint8_t, ((((uint8_t *)t1427) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                uint8_t t1430 = (uint8_t)(t1429 == ((uint8_t)0ULL));
                if (!t1430) {
                    goto gm_lb207;
                }
                unsigned __int128 t1431 = GM_LD(unsigned __int128, ((((uint8_t *)t1427) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                F.l116 = t1431;
                unsigned __int128 t1432 = F.l116;
                uint64_t t1433 = (uint64_t)t1432;
                uint64_t t1434 = (uint64_t)(((uint64_t)14695981039346656037ULL) ^ t1433);
                F.l117 = t1434;
                {
                    void * t1435 = F.l0;
                    gm_t88rcucg1b7uk t1436 = F.l11;
                    void * t1437 = (void *)((uint8_t *)&F.l117);
                    gm_tl874t2atnlh3 t1438 = F.l5;
                    gm_t6evimt84lndq t1439 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                    gm_f_hash_value_j2e3sqh((void *)&F.l192, (void *)NULL, cx, NULL, t1435, &t1439, t1436, t1437, t1438);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t1440 = (uint8_t)!((((uint8_t *)&F.l192))[0] != 0);
                if (t1440) {
                } else {
                    gm_t39uai1ajk3qv t1441 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l192) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1441);
                    return 2;
                }
                {
                    uint64_t t1442 = F.l117;
                    unsigned __int128 t1443 = (unsigned __int128)t1442;
                    gm_t6evimt84lndq t1444;
                    GM_ST(uint8_t, (uint8_t *)&t1444 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1444 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1444 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1444 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1444 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1444 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1444 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t1444 + 16), t1443);
                    memset(&F.l191, 0, sizeof F.l191);
                    ((uint8_t *)&F.l191)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l191 + 16), t1444);
                }
                goto gm_lb206;
            }
gm_lb207:;
            {
                void * t1445 = F.l0;
                gm_tl874t2atnlh3 t1446 = F.l5;
                gm_b16_8 t1447;
                GM_ST(void *, (uint8_t *)&t1447, (void *)(gm_srffcdgl461h6));
                GM_ST(uintptr_t, (uint8_t *)&t1447 + 8, (uintptr_t)(14));
                gm_t39uai1ajk3qv t1448;
                gm_f_unsupported_2seq49l((void *)&t1448, t1445, GM_CONV(gm_cseahvg8v7p0vs, t1446), t1447);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1448);
                return 2;
            }
            F.l191 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb206:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l191), 112);
        return 3;
    }
gm_lb205:;
    {
        gm_t15hmfia7l7vj t1449 = F.l1;
        F.l118 = t1449;
        {
            void * t1450 = F.l0;
            gm_tl874t2atnlh3 t1451 = F.l5;
            gm_t15hmfia7l7vj t1452 = F.l118;
            gm_t9qn66h8f0ski t1453;
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1453 + 0), t1452);
            gm_b16_8 t1454 = gm_f_format_o6d0gj1((void *)NULL, cx, NULL, t1453);
            if (gm_unw.kind) {
                return 1;
            }
            gm_b16_8 t1455 = GM_LD(gm_b16_8, ((uint8_t *)&t1454));
            gm_t39uai1ajk3qv t1456;
            gm_f_unsupported_2seq49l((void *)&t1456, t1450, GM_CONV(gm_cseahvg8v7p0vs, t1451), t1455);
            GM_ST(uint8_t, (uint8_t *)&F.l125 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l125 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l125 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l125 + 8, 0);
            ((uint8_t *)&F.l125)[0] = 1;
            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l125 + 16), t1456);
        }
        return 3;
    }
gm_lb208:;
    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 24, 5);
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_210(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    void * t211 = F.l0;
    void * t212 = GM_LD(void *, ((uint8_t *)t211));
    void * t213 = (void *)(((uint8_t *)t212) + 8);
    F.l4 = t213;
    void * t214 = F.l3;
    gm_tl874t2atnlh3 t215 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t214) + 72));
    F.l5 = t215;
    {
        {
            uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t217 = (uint8_t)(t216 == ((uint8_t)67ULL));
            if (!t217) {
                goto gm_lb2;
            }
            {
                void * t218 = F.l0;
                gm_tl874t2atnlh3 t219 = F.l5;
                gm_b16_8 t220;
                GM_ST(void *, (uint8_t *)&t220, (void *)(gm_sd3b7a2bnmpef));
                GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(24));
                gm_t39uai1ajk3qv t221;
                gm_f_trap_jftbss6((void *)&t221, (void *)NULL, cx, NULL, t218, t219, t220);
                if (gm_unw.kind) {
                    return 1;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t221);
                return 2;
            }
        }
gm_lb2:;
        {
            uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)65ULL));
            if (!t223) {
                goto gm_lb3;
            }
            {
                {
                    {
                        void * t224 = F.l0;
                        void * t225 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t226, gm_srcicq0s9qknrke, 13, 38);
                        void * t227 = (void *)(((uint8_t *)t225) + (uintptr_t)((uint64_t)0ULL) * 88);
                        gm_f_eval_2vbtp1v((void *)&F.l119, (void *)NULL, cx, NULL, t224, t227);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t228 = (uint8_t)!((((uint8_t *)&F.l119))[0] != 0);
                    if (t228) {
                    } else {
                        gm_t39uai1ajk3qv t229 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l119) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t229);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l120), (((uint8_t *)&F.l119) + 16), 48);
                    }
                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&F.l120) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)2ULL));
                    if (!t231) {
                        goto gm_lb5;
                    }
                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&F.l120) + 16));
                    F.l6 = t232;
                    {
                        void * t233 = F.l0;
                        void * t234 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t235, gm_srcicq0s9qknrke, 14, 32);
                        void * t236 = (void *)(((uint8_t *)t234) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_f_eval_2vbtp1v((void *)&F.l121, (void *)NULL, cx, NULL, t233, t236);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t237 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                    if (t237) {
                    } else {
                        gm_t39uai1ajk3qv t238 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l121) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t238);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l121) + 16), 48);
                    }
                    uint8_t t239 = F.l6;
                    if (t239) {
                        gm_t6evimt84lndq t240;
                        gm_f_unit_value_evae6mr((void *)&t240, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t240);
                        return 2;
                    }
                    {
                        void * t241 = F.l0;
                        gm_t6evimt84lndq t242 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l7));
                        gm_f_string_of_plna4gu((void *)&F.l122, (void *)NULL, cx, NULL, t241, &t242);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t243 = (uint8_t)((((uint8_t *)&F.l122))[16] != 0);
                    if (t243) {
                        gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&F.l122));
                        F.l8 = t244;
                    } else {
                        void * t245 = F.l0;
                        gm_tl874t2atnlh3 t246 = F.l5;
                        gm_b16_8 t247;
                        GM_ST(void *, (uint8_t *)&t247, (void *)(gm_smqhtg33814q9));
                        GM_ST(uintptr_t, (uint8_t *)&t247 + 8, (uintptr_t)(22));
                        gm_t39uai1ajk3qv t248;
                        gm_f_unsupported_2seq49l((void *)&t248, t245, GM_CONV(gm_cseahvg8v7p0vs, t246), t247);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t248);
                        return 2;
                    }
                    {
                        void * t249 = F.l0;
                        gm_tl874t2atnlh3 t250 = F.l5;
                        gm_b16_8 t251 = F.l8;
                        gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                        gm_b16_8 t253;
                        GM_ST(void *, (uint8_t *)&t253, (void *)(gm_spi8n2atkg603));
                        GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(16));
                        uint8_t t254 = (gm_eq0iqiubfm7e(((uint8_t *)&t252), ((uint8_t *)&t253)));
                        if (t254) {
                            gm_b16_8 t255 = F.l8;
                            gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&t255));
                            F.l123 = t256;
                        } else {
                            gm_b16_8 t257 = F.l8;
                            gm_tnpifv20irnph t258;
                            GM_ST(gm_b16_8, ((uint8_t *)&t258 + 0), t257);
                            gm_b16_8 t259 = gm_f_format_u0vfg08((void *)NULL, cx, NULL, t258);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
                            F.l123 = t260;
                        }
                        gm_b16_8 t261 = F.l123;
                        gm_t39uai1ajk3qv t262;
                        gm_f_trap_jftbss6((void *)&t262, (void *)NULL, cx, NULL, t249, t250, t261);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t262);
                        return 2;
                    }
                }
gm_lb5:;
                {
                    void * t263 = F.l0;
                    gm_tl874t2atnlh3 t264 = F.l5;
                    gm_b16_8 t265;
                    GM_ST(void *, (uint8_t *)&t265, (void *)(gm_s2kubr08sqj72));
                    GM_ST(uintptr_t, (uint8_t *)&t265 + 8, (uintptr_t)(14));
                    gm_t39uai1ajk3qv t266;
                    gm_f_unsupported_2seq49l((void *)&t266, t263, GM_CONV(gm_cseahvg8v7p0vs, t264), t265);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t266);
                    return 2;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 10, 5);
    }
gm_lb1:;
    void * t267 = F.l0;
    gm_b16_8 t268 = F.l2;
    gm_f_args_6f16vj1((void *)&F.l124, (void *)NULL, cx, NULL, t267, t268);
    if (gm_unw.kind) {
        return 1;
    }
    uint8_t t269 = (uint8_t)!((((uint8_t *)&F.l124))[0] != 0);
    if (t269) {
    } else {
        gm_t39uai1ajk3qv t270 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l124) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t270);
        return 2;
    }
    gm_b16_8 t271 = GM_LD(gm_b16_8, (((uint8_t *)&F.l124) + 16));
    F.l9 = t271;
    uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
    uint8_t t273 = (t272 > ((uint64_t)0ULL));
    if (t273) {
        void * t274 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        memmove(((uint8_t *)&F.l10), (((uint8_t *)t274) + (uintptr_t)((uint64_t)0ULL) * 48), 48);
    } else {
        memset(&F.l10, 0, sizeof F.l10);
        GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)6ULL));
    }
    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t277 = (t276 > ((uint64_t)0ULL));
    if (t277) {
        void * t278 = GM_LD(void *, ((uint8_t *)&F.l2));
        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_t88rcucg1b7uk t280 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t278) + (uintptr_t)((uint64_t)0ULL) * 88));
        F.l11 = t280;
    } else {
        void * t281 = F.l3;
        gm_t88rcucg1b7uk t282 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t281));
        F.l11 = t282;
    }
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_283(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t284 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t285 = (uint8_t)(t284 == ((uint8_t)0ULL));
        if (!t285) {
            goto gm_lb8;
        }
        {
            {
                uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t287 = (uint8_t)(t286 == ((uint8_t)0ULL));
                if (!t287) {
                    goto gm_lb10;
                }
                unsigned __int128 t288 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l12 = t288;
                {
                    void * t289 = F.l4;
                    void * t290 = F.l3;
                    gm_t88rcucg1b7uk t291 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t290));
                    gm_f_kind_jcnt4hm((void *)&F.l128, t289, GM_CONV(gm_csguankko4lmhd, t291));
                }
                {
                    {
                        uint8_t t292 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                        uint8_t t293 = (uint8_t)(t292 == ((uint8_t)3ULL));
                        if (!t293) {
                            goto gm_lb12;
                        }
                        {
                            void * t294 = F.l0;
                            void * t295 = F.l0;
                            void * t296 = F.l0;
                            unsigned __int128 t297 = F.l12;
                            gm_t88rcucg1b7uk t298 = F.l11;
                            gm_tbil905j7kv47 t299;
                            gm_f_big_of_1cq0qao((void *)&t299, (void *)NULL, cx, NULL, t296, t297, t298);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t300 = gm_f_big_float_jmiufgl((void *)NULL, cx, NULL, t295, &t299);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t301 = F.l3;
                            gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t301));
                            gm_f_round_float_saju9fu((void *)&F.l129, t294, t300, GM_CONV(gm_csguankko4lmhd, t302));
                        }
                        uint8_t t303 = (uint8_t)!((((uint8_t *)&F.l129))[0] != 0);
                        if (t303) {
                        } else {
                            gm_t39uai1ajk3qv t304 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l129) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t304);
                            return 2;
                        }
                        {
                            double t305 = GM_LD(double, (((uint8_t *)&F.l129) + 16));
                            gm_t6evimt84lndq t306;
                            memset(&t306, 0, sizeof t306);
                            GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t306 + 16), t305);
                            memset(&F.l127, 0, sizeof F.l127);
                            ((uint8_t *)&F.l127)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t306);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        {
                            {
                                uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                                uint8_t t308 = (uint8_t)(t307 == ((uint8_t)0ULL));
                                if (!t308) {
                                    goto gm_lb15;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                                uint8_t t310 = (uint8_t)(t309 == ((uint8_t)1ULL));
                                if (!t310) {
                                    goto gm_lb16;
                                }
                                goto gm_lb14;
                            }
gm_lb16:;
                            {
                                uint8_t t311 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                                uint8_t t312 = (uint8_t)(t311 == ((uint8_t)2ULL));
                                if (!t312) {
                                    goto gm_lb17;
                                }
                                goto gm_lb14;
                            }
gm_lb17:;
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            void * t313 = F.l0;
                            void * t314 = F.l0;
                            unsigned __int128 t315 = F.l12;
                            gm_t88rcucg1b7uk t316 = F.l11;
                            __int128 t317 = gm_f_int_value_6hmh8tj(t314, t315, GM_CONV(gm_csguankko4lmhd, t316));
                            unsigned __int128 t318;
                            memset(&t318, 0, sizeof t318); memcpy(&t318, ((uint8_t *)&t317), sizeof t318 < 16 ? sizeof t318 : 16);
                            void * t319 = F.l3;
                            gm_t88rcucg1b7uk t320 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t319));
                            unsigned __int128 t321 = gm_f_wrap_bt8r149(t313, t318, GM_CONV(gm_csguankko4lmhd, t320));
                            gm_t6evimt84lndq t322;
                            GM_ST(uint8_t, (uint8_t *)&t322 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t322 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t322 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t322 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t322 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t322 + 16), t321);
                            memset(&F.l127, 0, sizeof F.l127);
                            ((uint8_t *)&F.l127)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t322);
                        }
                        goto gm_lb11;
                    }
gm_lb13:;
                    {
                        {
                            void * t323 = F.l0;
                            gm_tl874t2atnlh3 t324 = F.l5;
                            gm_b16_8 t325;
                            GM_ST(void *, (uint8_t *)&t325, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t325 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t326;
                            gm_f_unsupported_2seq49l((void *)&t326, t323, GM_CONV(gm_cseahvg8v7p0vs, t324), t325);
                            GM_ST(uint8_t, (uint8_t *)&F.l127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l127 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l127 + 8, 0);
                            ((uint8_t *)&F.l127)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l127 + 16), t326);
                        }
                        goto gm_lb11;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 26, 27);
                }
gm_lb11:;
                {
                    memmove(((uint8_t *)&F.l126), ((uint8_t *)&F.l127), 112);
                }
                goto gm_lb9;
            }
gm_lb10:;
            {
                uint8_t t327 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t328 = (uint8_t)(t327 == ((uint8_t)2ULL));
                if (!t328) {
                    goto gm_lb19;
                }
                uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 16));
                F.l13 = t329;
                uint8_t t330 = F.l13;
                if (t330) {
                    F.l130 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                } else {
                    F.l130 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                }
                {
                    unsigned __int128 t331 = F.l130;
                    gm_t6evimt84lndq t332;
                    GM_ST(uint8_t, (uint8_t *)&t332 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t332 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t332 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t332 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t332 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t332 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t332 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t332 + 16), t331);
                    memset(&F.l126, 0, sizeof F.l126);
                    ((uint8_t *)&F.l126)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l126 + 16), t332);
                }
                goto gm_lb9;
            }
gm_lb19:;
            {
                uint8_t t333 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t334 = (uint8_t)(t333 == ((uint8_t)1ULL));
                if (!t334) {
                    goto gm_lb20;
                }
                double t335 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l14 = t335;
                {
                    void * t336 = F.l0;
                    double t337 = F.l14;
                    void * t338 = F.l3;
                    gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t338));
                    gm_f_round_float_saju9fu((void *)&F.l131, t336, t337, GM_CONV(gm_csguankko4lmhd, t339));
                }
                uint8_t t340 = (uint8_t)!((((uint8_t *)&F.l131))[0] != 0);
                if (t340) {
                } else {
                    gm_t39uai1ajk3qv t341 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l131) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t341);
                    return 2;
                }
                {
                    double t342 = GM_LD(double, (((uint8_t *)&F.l131) + 16));
                    gm_t6evimt84lndq t343;
                    memset(&t343, 0, sizeof t343);
                    GM_ST(uint8_t, ((uint8_t *)&t343 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t343 + 16), t342);
                    memset(&F.l126, 0, sizeof F.l126);
                    ((uint8_t *)&F.l126)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l126 + 16), t343);
                }
                goto gm_lb9;
            }
gm_lb20:;
            {
                uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t345 = (uint8_t)(t344 == ((uint8_t)10ULL));
                if (!t345) {
                    goto gm_lb21;
                }
                uint32_t t346 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                F.l15 = t346;
                {
                    void * t347 = F.l0;
                    gm_t88rcucg1b7uk t348 = F.l11;
                    uint32_t t349 = F.l15;
                    gm_f_variant_tag_4pbamin((void *)&F.l132, t347, GM_CONV(gm_csguankko4lmhd, t348), t349);
                }
                uint8_t t350 = (uint8_t)((((uint8_t *)&F.l132))[48] != 0);
                if (t350) {
                    memmove(((uint8_t *)&F.l16), ((uint8_t *)&F.l132), 48);
                } else {
                    void * t351 = F.l0;
                    gm_tl874t2atnlh3 t352 = F.l5;
                    gm_b16_8 t353;
                    GM_ST(void *, (uint8_t *)&t353, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t354;
                    gm_f_unsupported_2seq49l((void *)&t354, t351, GM_CONV(gm_cseahvg8v7p0vs, t352), t353);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t354);
                    return 2;
                }
                {
                    void * t355 = F.l0;
                    unsigned __int128 t356 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l16)));
                    void * t357 = F.l3;
                    gm_t88rcucg1b7uk t358 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t357));
                    unsigned __int128 t359 = gm_f_wrap_bt8r149(t355, t356, GM_CONV(gm_csguankko4lmhd, t358));
                    gm_t6evimt84lndq t360;
                    GM_ST(uint8_t, (uint8_t *)&t360 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t360 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t360 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t360 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t360 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t360 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t360 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t360 + 16), t359);
                    memset(&F.l126, 0, sizeof F.l126);
                    ((uint8_t *)&F.l126)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l126 + 16), t360);
                }
                goto gm_lb9;
            }
gm_lb21:;
            {
                {
                    void * t361 = F.l0;
                    gm_tl874t2atnlh3 t362 = F.l5;
                    gm_b16_8 t363;
                    GM_ST(void *, (uint8_t *)&t363, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t363 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t364;
                    gm_f_unsupported_2seq49l((void *)&t364, t361, GM_CONV(gm_cseahvg8v7p0vs, t362), t363);
                    GM_ST(uint8_t, (uint8_t *)&F.l126 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l126 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l126 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l126 + 8, 0);
                    ((uint8_t *)&F.l126)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l126 + 16), t364);
                }
                goto gm_lb9;
            }
gm_lb22:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 25, 21);
        }
gm_lb9:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l126), 112);
        return 3;
    }
gm_lb8:;
    {
        {
            {
                uint8_t t365 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t366 = (uint8_t)(t365 == ((uint8_t)1ULL));
                if (!t366) {
                    goto gm_lb25;
                }
                goto gm_lb24;
            }
gm_lb25:;
            {
                uint8_t t367 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t368 = (uint8_t)(t367 == ((uint8_t)3ULL));
                if (!t368) {
                    goto gm_lb26;
                }
                goto gm_lb24;
            }
gm_lb26:;
            {
                uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t370 = (uint8_t)(t369 == ((uint8_t)4ULL));
                if (!t370) {
                    goto gm_lb27;
                }
                goto gm_lb24;
            }
gm_lb27:;
            {
                uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t372 = (uint8_t)(t371 == ((uint8_t)5ULL));
                if (!t372) {
                    goto gm_lb28;
                }
                goto gm_lb24;
            }
gm_lb28:;
            goto gm_lb23;
        }
gm_lb24:;
        {
            {
                uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t374 = (uint8_t)(t373 == ((uint8_t)0ULL));
                if (!t374) {
                    goto gm_lb30;
                }
                unsigned __int128 t375 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l17 = t375;
                {
                    {
                        {
                            void * t376 = F.l4;
                            void * t377 = F.l3;
                            gm_t88rcucg1b7uk t378 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t377));
                            gm_f_kind_jcnt4hm((void *)&F.l134, t376, GM_CONV(gm_csguankko4lmhd, t378));
                        }
                        uint8_t t379 = GM_LD(uint8_t, (((uint8_t *)&F.l134) + 0));
                        uint8_t t380 = (uint8_t)(t379 == ((uint8_t)3ULL));
                        if (!t380) {
                            goto gm_lb32;
                        }
                        {
                            void * t381 = F.l0;
                            void * t382 = F.l0;
                            void * t383 = F.l0;
                            unsigned __int128 t384 = F.l17;
                            gm_t88rcucg1b7uk t385 = F.l11;
                            gm_tbil905j7kv47 t386;
                            gm_f_big_of_1cq0qao((void *)&t386, (void *)NULL, cx, NULL, t383, t384, t385);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t387 = gm_f_big_float_jmiufgl((void *)NULL, cx, NULL, t382, &t386);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t388 = F.l3;
                            gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t388));
                            gm_f_round_float_saju9fu((void *)&F.l135, t381, t387, GM_CONV(gm_csguankko4lmhd, t389));
                        }
                        uint8_t t390 = (uint8_t)!((((uint8_t *)&F.l135))[0] != 0);
                        if (t390) {
                        } else {
                            gm_t39uai1ajk3qv t391 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l135) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t391);
                            return 2;
                        }
                        {
                            double t392 = GM_LD(double, (((uint8_t *)&F.l135) + 16));
                            gm_t6evimt84lndq t393;
                            memset(&t393, 0, sizeof t393);
                            GM_ST(uint8_t, ((uint8_t *)&t393 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t393 + 16), t392);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t393);
                            return 2;
                        }
                    }
gm_lb32:;
                }
gm_lb31:;
                {
                    void * t394 = F.l0;
                    unsigned __int128 t395 = F.l17;
                    void * t396 = F.l3;
                    gm_t88rcucg1b7uk t397 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t396));
                    unsigned __int128 t398 = gm_f_wrap_bt8r149(t394, t395, GM_CONV(gm_csguankko4lmhd, t397));
                    gm_t6evimt84lndq t399;
                    GM_ST(uint8_t, (uint8_t *)&t399 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t399 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t399 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t399 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t399 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t399 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t399 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t399 + 16), t398);
                    memset(&F.l133, 0, sizeof F.l133);
                    ((uint8_t *)&F.l133)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t399);
                }
                goto gm_lb29;
            }
gm_lb30:;
            {
                uint8_t t400 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t401 = (uint8_t)(t400 == ((uint8_t)1ULL));
                if (!t401) {
                    goto gm_lb33;
                }
                double t402 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l18 = t402;
                {
                    {
                        {
                            void * t403 = F.l4;
                            void * t404 = F.l3;
                            gm_t88rcucg1b7uk t405 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t404));
                            gm_f_kind_jcnt4hm((void *)&F.l136, t403, GM_CONV(gm_csguankko4lmhd, t405));
                        }
                        uint8_t t406 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                        uint8_t t407 = (uint8_t)(t406 == ((uint8_t)3ULL));
                        if (!t407) {
                            goto gm_lb35;
                        }
                        {
                            void * t408 = F.l0;
                            double t409 = F.l18;
                            void * t410 = F.l3;
                            gm_t88rcucg1b7uk t411 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t410));
                            gm_f_round_float_saju9fu((void *)&F.l137, t408, t409, GM_CONV(gm_csguankko4lmhd, t411));
                        }
                        uint8_t t412 = (uint8_t)!((((uint8_t *)&F.l137))[0] != 0);
                        if (t412) {
                        } else {
                            gm_t39uai1ajk3qv t413 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l137) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t413);
                            return 2;
                        }
                        {
                            double t414 = GM_LD(double, (((uint8_t *)&F.l137) + 16));
                            gm_t6evimt84lndq t415;
                            memset(&t415, 0, sizeof t415);
                            GM_ST(uint8_t, ((uint8_t *)&t415 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t415 + 16), t414);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t415);
                            return 2;
                        }
                    }
gm_lb35:;
                }
gm_lb34:;
                {
                    void * t416 = F.l0;
                    double t417 = F.l18;
                    void * t418 = F.l3;
                    gm_t88rcucg1b7uk t419 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t418));
                    gm_t15hmfia7l7vj t420 = F.l1;
                    gm_f_float_to_int_sf4dap7((void *)&F.l138, (void *)NULL, cx, NULL, t416, t417, t419, t420);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t421 = (uint8_t)((((uint8_t *)&F.l138))[48] != 0);
                if (t421) {
                    memmove(((uint8_t *)&F.l19), ((uint8_t *)&F.l138), 48);
                } else {
                    void * t422 = F.l0;
                    gm_tl874t2atnlh3 t423 = F.l5;
                    gm_b16_8 t424;
                    GM_ST(void *, (uint8_t *)&t424, (void *)(gm_s9o2c36nosv54));
                    GM_ST(uintptr_t, (uint8_t *)&t424 + 8, (uintptr_t)(40));
                    gm_t39uai1ajk3qv t425;
                    gm_f_trap_jftbss6((void *)&t425, (void *)NULL, cx, NULL, t422, t423, t424);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t425);
                    return 2;
                }
                {
                    void * t426 = F.l0;
                    unsigned __int128 t427 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l19)));
                    void * t428 = F.l3;
                    gm_t88rcucg1b7uk t429 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t428));
                    unsigned __int128 t430 = gm_f_wrap_bt8r149(t426, t427, GM_CONV(gm_csguankko4lmhd, t429));
                    gm_t6evimt84lndq t431;
                    GM_ST(uint8_t, (uint8_t *)&t431 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t431 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t431 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t431 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t431 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t431 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t431 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t431 + 16), t430);
                    memset(&F.l133, 0, sizeof F.l133);
                    ((uint8_t *)&F.l133)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t431);
                }
                goto gm_lb29;
            }
gm_lb33:;
            {
                {
                    void * t432 = F.l0;
                    gm_tl874t2atnlh3 t433 = F.l5;
                    gm_b16_8 t434;
                    GM_ST(void *, (uint8_t *)&t434, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t434 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t435;
                    gm_f_unsupported_2seq49l((void *)&t435, t432, GM_CONV(gm_cseahvg8v7p0vs, t433), t434);
                    GM_ST(uint8_t, (uint8_t *)&F.l133 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l133 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l133 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l133 + 8, 0);
                    ((uint8_t *)&F.l133)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l133 + 16), t435);
                }
                goto gm_lb29;
            }
gm_lb36:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 39, 48);
        }
gm_lb29:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l133), 112);
        return 3;
    }
gm_lb23:;
    {
        uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t437 = (uint8_t)(t436 == ((uint8_t)2ULL));
        if (!t437) {
            goto gm_lb37;
        }
        {
            {
                uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t439 = (uint8_t)(t438 == ((uint8_t)0ULL));
                if (!t439) {
                    goto gm_lb39;
                }
                unsigned __int128 t440 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l20 = t440;
                {
                    void * t441 = F.l0;
                    unsigned __int128 t442 = F.l20;
                    gm_t88rcucg1b7uk t443 = F.l11;
                    gm_f_big_of_1cq0qao((void *)&F.l21, (void *)NULL, cx, NULL, t441, t442, t443);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t444 = F.l0;
                    void * t445 = F.l3;
                    gm_t88rcucg1b7uk t446 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t445));
                    gm_f_int_range_hue3vms((void *)&F.l22, (void *)NULL, cx, NULL, t444, t446);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t447 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                    uint8_t t448 = (t447 < ((int32_t)0LL));
                    if (t448) {
                        F.l140 = ((uint8_t)1);
                    } else {
                        int32_t t449 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l22) + 48)));
                        uint8_t t450 = (t449 > ((int32_t)0LL));
                        F.l140 = t450;
                    }
                }
                uint8_t t451 = F.l140;
                if (t451) {
                    void * t452 = F.l0;
                    gm_tl874t2atnlh3 t453 = F.l5;
                    gm_b16_8 t454;
                    GM_ST(void *, (uint8_t *)&t454, (void *)(gm_sjrfhni982v07));
                    GM_ST(uintptr_t, (uint8_t *)&t454 + 8, (uintptr_t)(31));
                    gm_t39uai1ajk3qv t455;
                    gm_f_trap_jftbss6((void *)&t455, (void *)NULL, cx, NULL, t452, t453, t454);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t455);
                    return 2;
                }
                {
                    void * t456 = F.l0;
                    unsigned __int128 t457 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                    void * t458 = F.l3;
                    gm_t88rcucg1b7uk t459 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t458));
                    unsigned __int128 t460 = gm_f_wrap_bt8r149(t456, t457, GM_CONV(gm_csguankko4lmhd, t459));
                    gm_t6evimt84lndq t461;
                    GM_ST(uint8_t, (uint8_t *)&t461 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t461 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t461 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t461 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t461 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t461 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t461 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t461 + 16), t460);
                    memset(&F.l139, 0, sizeof F.l139);
                    ((uint8_t *)&F.l139)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l139 + 16), t461);
                }
                goto gm_lb38;
            }
gm_lb39:;
            {
                {
                    void * t462 = F.l0;
                    gm_tl874t2atnlh3 t463 = F.l5;
                    gm_b16_8 t464;
                    GM_ST(void *, (uint8_t *)&t464, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t464 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t465;
                    gm_f_unsupported_2seq49l((void *)&t465, t462, GM_CONV(gm_cseahvg8v7p0vs, t463), t464);
                    GM_ST(uint8_t, (uint8_t *)&F.l139 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l139 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l139 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l139 + 8, 0);
                    ((uint8_t *)&F.l139)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l139 + 16), t465);
                }
                goto gm_lb38;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 51, 20);
        }
gm_lb38:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l139), 112);
        return 3;
    }
gm_lb37:;
    {
        uint8_t t466 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t467 = (uint8_t)(t466 == ((uint8_t)6ULL));
        if (!t467) {
            goto gm_lb41;
        }
        {
            {
                {
                    void * t468 = F.l4;
                    void * t469 = F.l3;
                    gm_t88rcucg1b7uk t470 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t469));
                    gm_f_kind_jcnt4hm((void *)&F.l142, t468, GM_CONV(gm_csguankko4lmhd, t470));
                }
                uint8_t t471 = GM_LD(uint8_t, (((uint8_t *)&F.l142) + 0));
                uint8_t t472 = (uint8_t)(t471 == ((uint8_t)13ULL));
                if (!t472) {
                    goto gm_lb43;
                }
                gm_t88rcucg1b7uk t473 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l142) + 8));
                F.l23 = t473;
                {
                    {
                        uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t475 = (uint8_t)(t474 == ((uint8_t)0ULL));
                        if (!t475) {
                            goto gm_lb45;
                        }
                        unsigned __int128 t476 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                        F.l24 = t476;
                        {
                            void * t477 = F.l0;
                            unsigned __int128 t478 = F.l24;
                            gm_t88rcucg1b7uk t479 = F.l11;
                            gm_f_big_of_1cq0qao((void *)&F.l25, (void *)NULL, cx, NULL, t477, t478, t479);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t480 = F.l0;
                            gm_t88rcucg1b7uk t481 = F.l23;
                            gm_f_int_range_hue3vms((void *)&F.l26, (void *)NULL, cx, NULL, t480, t481);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t482 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)));
                            uint8_t t483 = (t482 < ((int32_t)0LL));
                            if (t483) {
                                F.l144 = ((uint8_t)1);
                            } else {
                                int32_t t484 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l26) + 48)));
                                uint8_t t485 = (t484 > ((int32_t)0LL));
                                F.l144 = t485;
                            }
                        }
                        uint8_t t486 = F.l144;
                        if (t486) {
                            gm_t6evimt84lndq t487;
                            memset(&t487, 0, sizeof t487);
                            GM_ST(uint8_t, ((uint8_t *)&t487 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t487);
                            return 2;
                        }
                        {
                            void * t488 = F.l0;
                            unsigned __int128 t489 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)));
                            gm_t88rcucg1b7uk t490 = F.l23;
                            unsigned __int128 t491 = gm_f_wrap_bt8r149(t488, t489, GM_CONV(gm_csguankko4lmhd, t490));
                            gm_t6evimt84lndq t492;
                            GM_ST(uint8_t, (uint8_t *)&t492 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t492 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t492 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t492 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t492 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t492 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t492 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t492 + 16), t491);
                            void * t493 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t492, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ik5bo8hkp)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t494;
                            memset(&t494, 0, sizeof t494);
                            GM_ST(uint8_t, ((uint8_t *)&t494 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t494 + 16), t493);
                            memset(&F.l143, 0, sizeof F.l143);
                            ((uint8_t *)&F.l143)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l143 + 16), t494);
                        }
                        goto gm_lb44;
                    }
gm_lb45:;
                    {
                        uint8_t t495 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t496 = (uint8_t)(t495 == ((uint8_t)1ULL));
                        if (!t496) {
                            goto gm_lb46;
                        }
                        double t497 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                        F.l27 = t497;
                        {
                            double t498 = F.l27;
                            gm_f_float_exact_1g17c6c((void *)&F.l145, (void *)NULL, cx, NULL, t498);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t499 = (uint8_t)((((uint8_t *)&F.l145))[96] != 0);
                        if (t499) {
                            memmove(((uint8_t *)&F.l28), ((uint8_t *)&F.l145), 96);
                        } else {
                            gm_t6evimt84lndq t500;
                            memset(&t500, 0, sizeof t500);
                            GM_ST(uint8_t, ((uint8_t *)&t500 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t500);
                            return 2;
                        }
                        {
                            uint8_t t501 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l28)));
                            uint8_t t502 = (uint8_t)!t501;
                            if (t502) {
                                gm_t6evimt84lndq t503;
                                memset(&t503, 0, sizeof t503);
                                GM_ST(uint8_t, ((uint8_t *)&t503 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t503);
                                return 2;
                            }
                        }
                        {
                            void * t504 = F.l0;
                            gm_t88rcucg1b7uk t505 = F.l23;
                            gm_f_int_range_hue3vms((void *)&F.l29, (void *)NULL, cx, NULL, t504, t505);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t506 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l29)));
                            uint8_t t507 = (t506 < ((int32_t)0LL));
                            if (t507) {
                                F.l146 = ((uint8_t)1);
                            } else {
                                int32_t t508 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l29) + 48)));
                                uint8_t t509 = (t508 > ((int32_t)0LL));
                                F.l146 = t509;
                            }
                        }
                        uint8_t t510 = F.l146;
                        if (t510) {
                            gm_t6evimt84lndq t511;
                            memset(&t511, 0, sizeof t511);
                            GM_ST(uint8_t, ((uint8_t *)&t511 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t511);
                            return 2;
                        }
                        {
                            void * t512 = F.l0;
                            unsigned __int128 t513 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)));
                            gm_t88rcucg1b7uk t514 = F.l23;
                            unsigned __int128 t515 = gm_f_wrap_bt8r149(t512, t513, GM_CONV(gm_csguankko4lmhd, t514));
                            gm_t6evimt84lndq t516;
                            GM_ST(uint8_t, (uint8_t *)&t516 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t516 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t516 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t516 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t516 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t516 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t516 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t516 + 16), t515);
                            void * t517 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t516, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ks4ac8kcd11)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t518;
                            memset(&t518, 0, sizeof t518);
                            GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t518 + 16), t517);
                            memset(&F.l143, 0, sizeof F.l143);
                            ((uint8_t *)&F.l143)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l143 + 16), t518);
                        }
                        goto gm_lb44;
                    }
gm_lb46:;
                    {
                        {
                            void * t519 = F.l0;
                            gm_tl874t2atnlh3 t520 = F.l5;
                            gm_b16_8 t521;
                            GM_ST(void *, (uint8_t *)&t521, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t521 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t522;
                            gm_f_unsupported_2seq49l((void *)&t522, t519, GM_CONV(gm_cseahvg8v7p0vs, t520), t521);
                            GM_ST(uint8_t, (uint8_t *)&F.l143 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l143 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l143 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l143 + 8, 0);
                            ((uint8_t *)&F.l143)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l143 + 16), t522);
                        }
                        goto gm_lb44;
                    }
gm_lb47:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 62, 13);
                }
gm_lb44:;
                {
                    memmove(((uint8_t *)&F.l141), ((uint8_t *)&F.l143), 112);
                }
                goto gm_lb42;
            }
gm_lb43:;
            {
                void * t523 = F.l0;
                gm_tl874t2atnlh3 t524 = F.l5;
                gm_b16_8 t525;
                GM_ST(void *, (uint8_t *)&t525, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t525 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t526;
                gm_f_unsupported_2seq49l((void *)&t526, t523, GM_CONV(gm_cseahvg8v7p0vs, t524), t525);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t526);
                return 2;
            }
            F.l141 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb42:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l141), 112);
        return 3;
    }
gm_lb41:;
    {
        uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t528 = (uint8_t)(t527 == ((uint8_t)7ULL));
        if (!t528) {
            goto gm_lb48;
        }
        {
            void * t529 = F.l0;
            void * t530 = F.l3;
            gm_t88rcucg1b7uk t531 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t530));
            gm_f_int_range_hue3vms((void *)&F.l30, (void *)NULL, cx, NULL, t529, t531);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            gm_f_zero_s25l990((void *)&F.l31, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            {
                uint8_t t532 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t533 = (uint8_t)(t532 == ((uint8_t)0ULL));
                if (!t533) {
                    goto gm_lb50;
                }
                unsigned __int128 t534 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l32 = t534;
                void * t535 = F.l0;
                unsigned __int128 t536 = F.l32;
                gm_t88rcucg1b7uk t537 = F.l11;
                gm_f_big_of_1cq0qao((void *)&F.l31, (void *)NULL, cx, NULL, t535, t536, t537);
                if (gm_unw.kind) {
                    return 1;
                }
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t538 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t539 = (uint8_t)(t538 == ((uint8_t)1ULL));
                if (!t539) {
                    goto gm_lb51;
                }
                double t540 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l33 = t540;
                double t541 = F.l33;
                double t542 = F.l33;
                uint8_t t543 = (!(t541 == t542));
                if (t543) {
                    gm_t6evimt84lndq t544;
                    GM_ST(uint8_t, (uint8_t *)&t544 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t544 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t544 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t544 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t544 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t544 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t544 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t544 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t544);
                    return 2;
                }
                {
                    {
                        {
                            double t545 = F.l33;
                            gm_f_float_exact_1g17c6c((void *)&F.l147, (void *)NULL, cx, NULL, t545);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t546 = (uint8_t)((((uint8_t *)&F.l147))[96] != 0);
                        if (!t546) {
                            goto gm_lb53;
                        }
                        {
                            memmove(((uint8_t *)&F.l34), ((uint8_t *)&F.l147), 96);
                        }
                        {
                            gm_tbil905j7kv47 t547 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l34));
                            gm_tbil905j7kv47 t548 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l34) + 48));
                            gm_f_div_floor_u3mfihk((void *)&F.l31, (void *)NULL, cx, NULL, &t547, &t548);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                {
                                    uint8_t t549 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    if (!t549) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    uint8_t t550 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    uint8_t t551 = (uint8_t)!t550;
                                    if (!t551) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    gm_tbil905j7kv47 t552 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l31));
                                    gm_tbil905j7kv47 t553;
                                    gm_f_one_08qg1op((void *)&t553, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_f_add_420lj6o((void *)&F.l31, (void *)NULL, cx, NULL, &t552, &t553);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                goto gm_lb54;
                            }
gm_lb55:;
                        }
gm_lb54:;
                        goto gm_lb52;
                    }
gm_lb53:;
                    double t554 = F.l33;
                    uint8_t t555 = (t554 < ((double)0e0));
                    if (t555) {
                        memmove(((uint8_t *)&F.l148), ((uint8_t *)&F.l30), 48);
                    } else {
                        memmove(((uint8_t *)&F.l148), (((uint8_t *)&F.l30) + 48), 48);
                    }
                    memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l148), 48);
                }
gm_lb52:;
                goto gm_lb49;
            }
gm_lb51:;
            {
                void * t556 = F.l0;
                gm_tl874t2atnlh3 t557 = F.l5;
                gm_b16_8 t558;
                GM_ST(void *, (uint8_t *)&t558, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t558 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t559;
                gm_f_unsupported_2seq49l((void *)&t559, t556, GM_CONV(gm_cseahvg8v7p0vs, t557), t558);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t559);
                return 2;
            }
gm_lb56:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 82, 13);
        }
gm_lb49:;
        {
            int32_t t560 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)));
            uint8_t t561 = (t560 < ((int32_t)0LL));
            if (t561) {
                memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l30), 48);
            }
        }
        {
            int32_t t562 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l30) + 48)));
            uint8_t t563 = (t562 > ((int32_t)0LL));
            if (t563) {
                memmove(((uint8_t *)&F.l31), (((uint8_t *)&F.l30) + 48), 48);
            }
        }
        {
            void * t564 = F.l0;
            unsigned __int128 t565 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)));
            void * t566 = F.l3;
            gm_t88rcucg1b7uk t567 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t566));
            unsigned __int128 t568 = gm_f_wrap_bt8r149(t564, t565, GM_CONV(gm_csguankko4lmhd, t567));
            gm_t6evimt84lndq t569;
            GM_ST(uint8_t, (uint8_t *)&t569 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t569 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t569 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t569 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t569 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t569 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t569 + 16), t568);
            memset(&F.l125, 0, sizeof F.l125);
            ((uint8_t *)&F.l125)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t569);
        }
        return 3;
    }
gm_lb48:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_570(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        {
            {
                uint8_t t571 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t572 = (uint8_t)(t571 == ((uint8_t)17ULL));
                if (!t572) {
                    goto gm_lb59;
                }
                goto gm_lb58;
            }
gm_lb59:;
            {
                uint8_t t573 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t574 = (uint8_t)(t573 == ((uint8_t)18ULL));
                if (!t574) {
                    goto gm_lb60;
                }
                goto gm_lb58;
            }
gm_lb60:;
            goto gm_lb57;
        }
gm_lb58:;
        {
            void * t575 = GM_LD(void *, ((uint8_t *)&F.l9));
            uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t576)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t576, gm_srcicq0s9qknrke, 100, 18);
            memmove(((uint8_t *)&F.l35), (((uint8_t *)t575) + (uintptr_t)((uint64_t)1ULL) * 48), 48);
        }
        {
            {
                uint8_t t577 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t578 = (uint8_t)(t577 == ((uint8_t)0ULL));
                if (!t578) {
                    goto gm_lb62;
                }
                unsigned __int128 t579 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l36 = t579;
                {
                    {
                        uint8_t t580 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t581 = (uint8_t)(t580 == ((uint8_t)0ULL));
                        if (!t581) {
                            goto gm_lb64;
                        }
                        unsigned __int128 t582 = GM_LD(unsigned __int128, (((uint8_t *)&F.l35) + 16));
                        F.l37 = t582;
                        {
                            void * t583 = F.l0;
                            unsigned __int128 t584 = F.l36;
                            gm_t88rcucg1b7uk t585 = F.l11;
                            gm_tbil905j7kv47 t586;
                            gm_f_big_of_1cq0qao((void *)&t586, (void *)NULL, cx, NULL, t583, t584, t585);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t587 = F.l0;
                            unsigned __int128 t588 = F.l37;
                            void * t589 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t590 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t590)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t590, gm_srcicq0s9qknrke, 104, 58);
                            gm_t88rcucg1b7uk t591 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t589) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t592;
                            gm_f_big_of_1cq0qao((void *)&t592, (void *)NULL, cx, NULL, t587, t588, t591);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            int32_t t593 = gm_f_cmp_i1knrgu(&t586, &t592);
                            F.l38 = t593;
                        }
                        int32_t t594 = F.l38;
                        uint8_t t595 = (t594 <= ((int32_t)0LL));
                        gm_t15hmfia7l7vj t596 = F.l1;
                        uint8_t t597 = GM_LD(uint8_t, (((uint8_t *)&t596) + 0));
                        uint8_t t598 = (uint8_t)((t597 == ((uint8_t)17ULL)));
                        uint8_t t599 = ((t595 == t598));
                        gm_t15hmfia7l7vj t600;
                        GM_ST(uint8_t, (uint8_t *)&t600 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t600 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t600 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t600 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t600 + 0), ((uint8_t)17ULL));
                        if (t599) {
                            gm_t6evimt84lndq t601 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t601);
                        } else {
                            gm_t6evimt84lndq t602 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t602);
                        }
                        {
                            memmove(((uint8_t *)&F.l150), ((uint8_t *)&F.l151), 112);
                        }
                        goto gm_lb63;
                    }
gm_lb64:;
                    {
                        void * t603 = F.l0;
                        gm_tl874t2atnlh3 t604 = F.l5;
                        gm_b16_8 t605;
                        GM_ST(void *, (uint8_t *)&t605, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t605 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t606;
                        gm_f_unsupported_2seq49l((void *)&t606, t603, GM_CONV(gm_cseahvg8v7p0vs, t604), t605);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t606);
                        return 2;
                    }
                    F.l150 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb63:;
                memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l150), 112);
                goto gm_lb61;
            }
gm_lb62:;
            {
                uint8_t t607 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t608 = (uint8_t)(t607 == ((uint8_t)1ULL));
                if (!t608) {
                    goto gm_lb65;
                }
                double t609 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l39 = t609;
                {
                    {
                        uint8_t t610 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t611 = (uint8_t)(t610 == ((uint8_t)1ULL));
                        if (!t611) {
                            goto gm_lb67;
                        }
                        double t612 = GM_LD(double, (((uint8_t *)&F.l35) + 16));
                        F.l40 = t612;
                        double t613 = F.l39;
                        double t614 = F.l39;
                        uint8_t t615 = (!(t613 == t614));
                        if (t615) {
                            gm_t6evimt84lndq t616 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t616);
                            return 2;
                        }
                        double t617 = F.l40;
                        double t618 = F.l40;
                        uint8_t t619 = (!(t617 == t618));
                        if (t619) {
                            gm_t6evimt84lndq t620 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t620);
                            return 2;
                        }
                        {
                            {
                                double t621 = F.l39;
                                uint8_t t622 = ((t621 == ((double)0e0)));
                                if (!t622) {
                                    goto gm_lb69;
                                }
                                double t623 = F.l40;
                                uint8_t t624 = ((t623 == ((double)0e0)));
                                if (!t624) {
                                    goto gm_lb69;
                                }
                                gm_t15hmfia7l7vj t625 = F.l1;
                                uint8_t t626 = GM_LD(uint8_t, (((uint8_t *)&t625) + 0));
                                uint8_t t627 = (uint8_t)((t626 == ((uint8_t)17ULL)));
                                gm_t15hmfia7l7vj t628;
                                GM_ST(uint8_t, (uint8_t *)&t628 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t628 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t628 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t628 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t628 + 0), ((uint8_t)17ULL));
                                if (t627) {
                                    double t629 = F.l39;
                                    uint8_t t630 = (uint8_t)(__builtin_signbit(t629) != 0);
                                    if (t630) {
                                        gm_t6evimt84lndq t631 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                        memset(&F.l153, 0, sizeof F.l153);
                                        ((uint8_t *)&F.l153)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l153 + 16), t631);
                                    } else {
                                        gm_t6evimt84lndq t632 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                        memset(&F.l153, 0, sizeof F.l153);
                                        ((uint8_t *)&F.l153)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l153 + 16), t632);
                                    }
                                    memmove(gm_out, ((uint8_t *)&F.l153), 112);
                                    return 2;
                                }
                                double t633 = F.l39;
                                uint8_t t634 = (uint8_t)(__builtin_signbit(t633) != 0);
                                if (t634) {
                                    gm_t6evimt84lndq t635 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                    memset(&F.l154, 0, sizeof F.l154);
                                    ((uint8_t *)&F.l154)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l154 + 16), t635);
                                } else {
                                    gm_t6evimt84lndq t636 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l154, 0, sizeof F.l154);
                                    ((uint8_t *)&F.l154)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l154 + 16), t636);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l154), 112);
                                return 2;
                            }
gm_lb69:;
                        }
gm_lb68:;
                        double t637 = F.l39;
                        double t638 = F.l40;
                        uint8_t t639 = (t637 < t638);
                        gm_t15hmfia7l7vj t640 = F.l1;
                        uint8_t t641 = GM_LD(uint8_t, (((uint8_t *)&t640) + 0));
                        uint8_t t642 = (uint8_t)((t641 == ((uint8_t)17ULL)));
                        uint8_t t643 = ((t639 == t642));
                        gm_t15hmfia7l7vj t644;
                        GM_ST(uint8_t, (uint8_t *)&t644 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t644 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t644 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t644 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t644 + 0), ((uint8_t)17ULL));
                        if (t643) {
                            gm_t6evimt84lndq t645 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l155, 0, sizeof F.l155);
                            ((uint8_t *)&F.l155)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l155 + 16), t645);
                        } else {
                            gm_t6evimt84lndq t646 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l155, 0, sizeof F.l155);
                            ((uint8_t *)&F.l155)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l155 + 16), t646);
                        }
                        memmove(((uint8_t *)&F.l152), ((uint8_t *)&F.l155), 112);
                        goto gm_lb66;
                    }
gm_lb67:;
                    {
                        void * t647 = F.l0;
                        gm_tl874t2atnlh3 t648 = F.l5;
                        gm_b16_8 t649;
                        GM_ST(void *, (uint8_t *)&t649, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t649 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t650;
                        gm_f_unsupported_2seq49l((void *)&t650, t647, GM_CONV(gm_cseahvg8v7p0vs, t648), t649);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t650);
                        return 2;
                    }
                    F.l152 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb66:;
                memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l152), 112);
                goto gm_lb61;
            }
gm_lb65:;
            {
                {
                    void * t651 = F.l0;
                    gm_tl874t2atnlh3 t652 = F.l5;
                    gm_b16_8 t653;
                    GM_ST(void *, (uint8_t *)&t653, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t653 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t654;
                    gm_f_unsupported_2seq49l((void *)&t654, t651, GM_CONV(gm_cseahvg8v7p0vs, t652), t653);
                    GM_ST(uint8_t, (uint8_t *)&F.l149 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l149 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l149 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l149 + 8, 0);
                    ((uint8_t *)&F.l149)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l149 + 16), t654);
                }
                goto gm_lb61;
            }
gm_lb70:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 101, 13);
        }
gm_lb61:;
        {
            memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l149), 112);
        }
        return 3;
    }
gm_lb57:;
    {
        uint8_t t655 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t656 = (uint8_t)(t655 == ((uint8_t)19ULL));
        if (!t656) {
            goto gm_lb71;
        }
        {
            {
                uint8_t t657 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t658 = (uint8_t)(t657 == ((uint8_t)0ULL));
                if (!t658) {
                    goto gm_lb73;
                }
                unsigned __int128 t659 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l41 = t659;
                {
                    {
                        void * t660 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t661 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t661)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t661, gm_srcicq0s9qknrke, 122, 24);
                        uint8_t t662 = GM_LD(uint8_t, ((((uint8_t *)t660) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t663 = (uint8_t)(t662 == ((uint8_t)0ULL));
                        if (!t663) {
                            goto gm_lb75;
                        }
                        unsigned __int128 t664 = GM_LD(unsigned __int128, ((((uint8_t *)t660) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l42 = t664;
                        {
                            {
                                void * t665 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t666 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t666)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t666, gm_srcicq0s9qknrke, 123, 24);
                                uint8_t t667 = GM_LD(uint8_t, ((((uint8_t *)t665) + (uintptr_t)((uint64_t)2ULL) * 48) + 0));
                                uint8_t t668 = (uint8_t)(t667 == ((uint8_t)0ULL));
                                if (!t668) {
                                    goto gm_lb77;
                                }
                                unsigned __int128 t669 = GM_LD(unsigned __int128, ((((uint8_t *)t665) + (uintptr_t)((uint64_t)2ULL) * 48) + 16));
                                F.l43 = t669;
                                {
                                    void * t670 = F.l0;
                                    unsigned __int128 t671 = F.l41;
                                    gm_t88rcucg1b7uk t672 = F.l11;
                                    gm_f_big_of_1cq0qao((void *)&F.l44, (void *)NULL, cx, NULL, t670, t671, t672);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                {
                                    void * t673 = F.l0;
                                    unsigned __int128 t674 = F.l42;
                                    gm_t88rcucg1b7uk t675 = F.l11;
                                    gm_tbil905j7kv47 t676 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t677;
                                    gm_f_big_of_1cq0qao((void *)&t677, (void *)NULL, cx, NULL, t673, t674, t675);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t678 = gm_f_cmp_i1knrgu(&t676, &t677);
                                    uint8_t t679 = (t678 < ((int32_t)0LL));
                                    if (t679) {
                                        void * t680 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t681 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t681)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t681, gm_srcicq0s9qknrke, 125, 53);
                                        gm_t6evimt84lndq t682 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t680) + (uintptr_t)((uint64_t)1ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t682);
                                        return 2;
                                    }
                                }
                                {
                                    void * t683 = F.l0;
                                    unsigned __int128 t684 = F.l43;
                                    gm_t88rcucg1b7uk t685 = F.l11;
                                    gm_tbil905j7kv47 t686 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t687;
                                    gm_f_big_of_1cq0qao((void *)&t687, (void *)NULL, cx, NULL, t683, t684, t685);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t688 = gm_f_cmp_i1knrgu(&t686, &t687);
                                    uint8_t t689 = (t688 > ((int32_t)0LL));
                                    if (t689) {
                                        void * t690 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t691 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t691)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t691, gm_srcicq0s9qknrke, 126, 53);
                                        gm_t6evimt84lndq t692 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t690) + (uintptr_t)((uint64_t)2ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t692);
                                        return 2;
                                    }
                                }
                                {
                                    gm_t6evimt84lndq t693 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l158, 0, sizeof F.l158);
                                    ((uint8_t *)&F.l158)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l158 + 16), t693);
                                }
                                goto gm_lb76;
                            }
gm_lb77:;
                            {
                                void * t694 = F.l0;
                                gm_tl874t2atnlh3 t695 = F.l5;
                                gm_b16_8 t696;
                                GM_ST(void *, (uint8_t *)&t696, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t696 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t697;
                                gm_f_unsupported_2seq49l((void *)&t697, t694, GM_CONV(gm_cseahvg8v7p0vs, t695), t696);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t697);
                                return 2;
                            }
                            F.l158 = GM_ZERO(gm_ttk92ufj2f6eh);
                        }
gm_lb76:;
                        memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l158), 112);
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t698 = F.l0;
                        gm_tl874t2atnlh3 t699 = F.l5;
                        gm_b16_8 t700;
                        GM_ST(void *, (uint8_t *)&t700, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t700 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t701;
                        gm_f_unsupported_2seq49l((void *)&t701, t698, GM_CONV(gm_cseahvg8v7p0vs, t699), t700);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t701);
                        return 2;
                    }
                    F.l157 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb74:;
                memmove(((uint8_t *)&F.l156), ((uint8_t *)&F.l157), 112);
                goto gm_lb72;
            }
gm_lb73:;
            {
                void * t702 = F.l0;
                gm_tl874t2atnlh3 t703 = F.l5;
                gm_b16_8 t704;
                GM_ST(void *, (uint8_t *)&t704, (void *)(gm_seg4idqqmijmd));
                GM_ST(uintptr_t, (uint8_t *)&t704 + 8, (uintptr_t)(33));
                gm_t39uai1ajk3qv t705;
                gm_f_unsupported_2seq49l((void *)&t705, t702, GM_CONV(gm_cseahvg8v7p0vs, t703), t704);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t705);
                return 2;
            }
            F.l156 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb72:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l156), 112);
        return 3;
    }
gm_lb71:;
    {
        uint8_t t706 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t707 = (uint8_t)(t706 == ((uint8_t)20ULL));
        if (!t707) {
            goto gm_lb78;
        }
        {
            {
                uint8_t t708 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t709 = (uint8_t)(t708 == ((uint8_t)0ULL));
                if (!t709) {
                    goto gm_lb80;
                }
                unsigned __int128 t710 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l45 = t710;
                {
                    void * t711 = F.l0;
                    unsigned __int128 t712 = F.l45;
                    gm_t88rcucg1b7uk t713 = F.l11;
                    gm_f_big_of_1cq0qao((void *)&F.l46, (void *)NULL, cx, NULL, t711, t712, t713);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t714 = F.l0;
                    void * t715 = F.l3;
                    gm_t88rcucg1b7uk t716 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t715));
                    gm_f_int_range_hue3vms((void *)&F.l47, (void *)NULL, cx, NULL, t714, t716);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    gm_tbil905j7kv47 t717 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                    gm_f_abs_v7cf214((void *)&F.l48, (void *)NULL, cx, NULL, &t717);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t718 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l47) + 48)));
                    uint8_t t719 = (t718 > ((int32_t)0LL));
                    if (t719) {
                        void * t720 = F.l0;
                        gm_tl874t2atnlh3 t721 = F.l5;
                        gm_b16_8 t722;
                        GM_ST(void *, (uint8_t *)&t722, (void *)(gm_sjn4krvshoajd));
                        GM_ST(uintptr_t, (uint8_t *)&t722 + 8, (uintptr_t)(25));
                        gm_t39uai1ajk3qv t723;
                        gm_f_trap_jftbss6((void *)&t723, (void *)NULL, cx, NULL, t720, t721, t722);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t723);
                        return 2;
                    }
                }
                {
                    void * t724 = F.l0;
                    unsigned __int128 t725 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)));
                    void * t726 = F.l3;
                    gm_t88rcucg1b7uk t727 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t726));
                    unsigned __int128 t728 = gm_f_wrap_bt8r149(t724, t725, GM_CONV(gm_csguankko4lmhd, t727));
                    gm_t6evimt84lndq t729;
                    GM_ST(uint8_t, (uint8_t *)&t729 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t729 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t729 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t729 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t729 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t729 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t729 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t729 + 16), t728);
                    memset(&F.l159, 0, sizeof F.l159);
                    ((uint8_t *)&F.l159)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t729);
                }
                goto gm_lb79;
            }
gm_lb80:;
            {
                uint8_t t730 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t731 = (uint8_t)(t730 == ((uint8_t)1ULL));
                if (!t731) {
                    goto gm_lb81;
                }
                double t732 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l49 = t732;
                double t733 = F.l49;
                uint8_t t734 = (t733 < ((double)0e0));
                if (t734) {
                    F.l161 = ((uint8_t)1);
                } else {
                    double t735 = F.l49;
                    uint8_t t736 = ((t735 == ((double)0e0)));
                    if (t736) {
                        double t737 = F.l49;
                        uint64_t t738;
                        memset(&t738, 0, sizeof t738); memcpy(&t738, ((uint8_t *)&t737), sizeof t738 < 8 ? sizeof t738 : 8);
                        unsigned __int128 n739 = (unsigned __int128)((uint64_t)63ULL);
                        if (n739 >= 64) gm_trap_shift((uint64_t)n739, "u64", gm_srcicq0s9qknrke, 137, 61);
                        uint64_t t740 = (uint64_t)(t738 >> (int)n739);
                        uint8_t t741 = ((t740 == ((uint64_t)1ULL)));
                        F.l162 = t741;
                    } else {
                        F.l162 = ((uint8_t)0);
                    }
                    uint8_t t742 = F.l162;
                    F.l161 = t742;
                }
                uint8_t t743 = F.l161;
                if (t743) {
                    double t744 = F.l49;
                    double t745 = -t744;
                    F.l160 = t745;
                } else {
                    double t746 = F.l49;
                    F.l160 = t746;
                }
                {
                    double t747 = F.l160;
                    gm_t6evimt84lndq t748;
                    memset(&t748, 0, sizeof t748);
                    GM_ST(uint8_t, ((uint8_t *)&t748 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t748 + 16), t747);
                    memset(&F.l159, 0, sizeof F.l159);
                    ((uint8_t *)&F.l159)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t748);
                }
                goto gm_lb79;
            }
gm_lb81:;
            {
                {
                    void * t749 = F.l0;
                    gm_tl874t2atnlh3 t750 = F.l5;
                    gm_b16_8 t751;
                    GM_ST(void *, (uint8_t *)&t751, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t751 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t752;
                    gm_f_unsupported_2seq49l((void *)&t752, t749, GM_CONV(gm_cseahvg8v7p0vs, t750), t751);
                    GM_ST(uint8_t, (uint8_t *)&F.l159 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l159 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l159 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l159 + 8, 0);
                    ((uint8_t *)&F.l159)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l159 + 16), t752);
                }
                goto gm_lb79;
            }
gm_lb82:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 129, 17);
        }
gm_lb79:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l159), 112);
        return 3;
    }
gm_lb78:;
    {
        uint8_t t753 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t754 = (uint8_t)(t753 == ((uint8_t)21ULL));
        if (!t754) {
            goto gm_lb83;
        }
        {
            {
                uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t756 = (uint8_t)(t755 == ((uint8_t)0ULL));
                if (!t756) {
                    goto gm_lb85;
                }
                unsigned __int128 t757 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l50 = t757;
                {
                    {
                        void * t758 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t759 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t759)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t759, gm_srcicq0s9qknrke, 142, 23);
                        uint8_t t760 = GM_LD(uint8_t, ((((uint8_t *)t758) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t761 = (uint8_t)(t760 == ((uint8_t)0ULL));
                        if (!t761) {
                            goto gm_lb87;
                        }
                        unsigned __int128 t762 = GM_LD(unsigned __int128, ((((uint8_t *)t758) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l51 = t762;
                        {
                            void * t763 = F.l0;
                            unsigned __int128 t764 = F.l50;
                            gm_t88rcucg1b7uk t765 = F.l11;
                            gm_tbil905j7kv47 t766;
                            gm_f_big_of_1cq0qao((void *)&t766, (void *)NULL, cx, NULL, t763, t764, t765);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t767 = F.l0;
                            unsigned __int128 t768 = F.l51;
                            void * t769 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t770 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t770)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t770, gm_srcicq0s9qknrke, 143, 50);
                            gm_t88rcucg1b7uk t771 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t769) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t772;
                            gm_f_big_of_1cq0qao((void *)&t772, (void *)NULL, cx, NULL, t767, t768, t771);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_tbil905j7kv47 t773;
                            gm_f_sub_pktm5cr((void *)&t773, (void *)NULL, cx, NULL, &t766, &t772);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_f_abs_v7cf214((void *)&F.l52, (void *)NULL, cx, NULL, &t773);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t774 = F.l0;
                            unsigned __int128 t775 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l52)));
                            void * t776 = F.l3;
                            gm_t88rcucg1b7uk t777 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t776));
                            unsigned __int128 t778 = gm_f_wrap_bt8r149(t774, t775, GM_CONV(gm_csguankko4lmhd, t777));
                            gm_t6evimt84lndq t779;
                            GM_ST(uint8_t, (uint8_t *)&t779 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t779 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t779 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t779 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t779 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t779 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t779 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t779 + 16), t778);
                            memset(&F.l164, 0, sizeof F.l164);
                            ((uint8_t *)&F.l164)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l164 + 16), t779);
                        }
                        goto gm_lb86;
                    }
gm_lb87:;
                    {
                        void * t780 = F.l0;
                        gm_tl874t2atnlh3 t781 = F.l5;
                        gm_b16_8 t782;
                        GM_ST(void *, (uint8_t *)&t782, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t782 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t783;
                        gm_f_unsupported_2seq49l((void *)&t783, t780, GM_CONV(gm_cseahvg8v7p0vs, t781), t782);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t783);
                        return 2;
                    }
                    F.l164 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb86:;
                memmove(((uint8_t *)&F.l163), ((uint8_t *)&F.l164), 112);
                goto gm_lb84;
            }
gm_lb85:;
            {
                void * t784 = F.l0;
                gm_tl874t2atnlh3 t785 = F.l5;
                gm_b16_8 t786;
                GM_ST(void *, (uint8_t *)&t786, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t786 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t787;
                gm_f_unsupported_2seq49l((void *)&t787, t784, GM_CONV(gm_cseahvg8v7p0vs, t785), t786);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t787);
                return 2;
            }
            F.l163 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb84:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l163), 112);
        return 3;
    }
gm_lb83:;
    {
        uint8_t t788 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t789 = (uint8_t)(t788 == ((uint8_t)22ULL));
        if (!t789) {
            goto gm_lb88;
        }
        gm_t9qkh0rsooc8d t790 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 4));
        F.l53 = t790;
        {
            {
                uint8_t t791 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t792 = (uint8_t)(t791 == ((uint8_t)0ULL));
                if (!t792) {
                    goto gm_lb90;
                }
                unsigned __int128 t793 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l54 = t793;
                {
                    {
                        void * t794 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t795 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t795)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t795, gm_srcicq0s9qknrke, 148, 23);
                        uint8_t t796 = GM_LD(uint8_t, ((((uint8_t *)t794) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t797 = (uint8_t)(t796 == ((uint8_t)0ULL));
                        if (!t797) {
                            goto gm_lb92;
                        }
                        unsigned __int128 t798 = GM_LD(unsigned __int128, ((((uint8_t *)t794) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l55 = t798;
                        {
                            void * t799 = F.l0;
                            unsigned __int128 t800 = F.l54;
                            gm_t88rcucg1b7uk t801 = F.l11;
                            gm_tbil905j7kv47 t802;
                            gm_f_big_of_1cq0qao((void *)&t802, (void *)NULL, cx, NULL, t799, t800, t801);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            unsigned __int128 t803 = F.l55;
                            uint32_t t804 = (uint32_t)t803;
                            gm_f_pow_mhlb5fr((void *)&F.l56, (void *)NULL, cx, NULL, &t802, t804);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        gm_t88rcucg1b7uk t805 = F.l11;
                        F.l57 = t805;
                        {
                            void * t806 = F.l0;
                            gm_t88rcucg1b7uk t807 = F.l57;
                            gm_f_int_range_hue3vms((void *)&F.l58, (void *)NULL, cx, NULL, t806, t807);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t808 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)));
                            uint8_t t809 = (t808 >= ((int32_t)0LL));
                            if (t809) {
                                int32_t t810 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l58) + 48)));
                                uint8_t t811 = (t810 <= ((int32_t)0LL));
                                F.l167 = t811;
                            } else {
                                F.l167 = ((uint8_t)0);
                            }
                        }
                        uint8_t t812 = F.l167;
                        F.l59 = t812;
                        {
                            {
                                uint8_t t813 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t814 = (uint8_t)(t813 == ((uint8_t)3ULL));
                                if (!t814) {
                                    goto gm_lb94;
                                }
                                uint8_t t815 = F.l59;
                                if (t815) {
                                    void * t816 = F.l0;
                                    unsigned __int128 t817 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)));
                                    gm_t88rcucg1b7uk t818 = F.l57;
                                    unsigned __int128 t819 = gm_f_wrap_bt8r149(t816, t817, GM_CONV(gm_csguankko4lmhd, t818));
                                    gm_t6evimt84lndq t820;
                                    GM_ST(uint8_t, (uint8_t *)&t820 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t820 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t820 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t820 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t820 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t820 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t820 + 0), ((uint8_t)0ULL));
                                    GM_ST(unsigned __int128, ((uint8_t *)&t820 + 16), t819);
                                    void * t821 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t820, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k94t53tm0ps)));
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_t6evimt84lndq t822;
                                    memset(&t822, 0, sizeof t822);
                                    GM_ST(uint8_t, ((uint8_t *)&t822 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t822 + 16), t821);
                                    memset(&F.l168, 0, sizeof F.l168);
                                    ((uint8_t *)&F.l168)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l168 + 16), t822);
                                } else {
                                    gm_t6evimt84lndq t823;
                                    memset(&t823, 0, sizeof t823);
                                    GM_ST(uint8_t, ((uint8_t *)&t823 + 0), ((uint8_t)6ULL));
                                    memset(&F.l168, 0, sizeof F.l168);
                                    ((uint8_t *)&F.l168)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l168 + 16), t823);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l168), 112);
                                return 2;
                            }
gm_lb94:;
                            {
                                uint8_t t824 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t825 = (uint8_t)(t824 == ((uint8_t)0ULL));
                                if (!t825) {
                                    goto gm_lb95;
                                }
                                uint8_t t826 = F.l59;
                                uint8_t t827 = (uint8_t)!t826;
                                if (t827) {
                                    {
                                        void * t828 = F.l0;
                                        unsigned __int128 t829 = F.l54;
                                        gm_t88rcucg1b7uk t830 = F.l11;
                                        gm_tbil905j7kv47 t831;
                                        gm_f_big_of_1cq0qao((void *)&t831, (void *)NULL, cx, NULL, t828, t829, t830);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t832 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &t831);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        F.l60 = t832;
                                    }
                                    {
                                        void * t833 = F.l0;
                                        gm_tl874t2atnlh3 t834 = F.l5;
                                        gm_b16_8 t835 = F.l60;
                                        unsigned __int128 t836 = F.l55;
                                        gm_tou0girmhri5g t837;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t837 + 0), t835);
                                        GM_ST(unsigned __int128, ((uint8_t *)&t837 + 16), t836);
                                        gm_b16_8 t838 = gm_f_format_0sujqbp((void *)NULL, cx, NULL, &t837);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t839 = GM_LD(gm_b16_8, ((uint8_t *)&t838));
                                        gm_t39uai1ajk3qv t840;
                                        gm_f_trap_jftbss6((void *)&t840, (void *)NULL, cx, NULL, t833, t834, t839);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t840);
                                        return 2;
                                    }
                                }
                                goto gm_lb93;
                            }
gm_lb95:;
                            {
                                goto gm_lb93;
                            }
gm_lb96:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 153, 13);
                        }
gm_lb93:;
                        {
                            void * t841 = F.l0;
                            gm_t9qkh0rsooc8d t842 = F.l53;
                            gm_t88rcucg1b7uk t843 = F.l57;
                            gm_b16_8 t844;
                            GM_ST(void *, (uint8_t *)&t844, (void *)(gm_svpofgjtij7vj));
                            GM_ST(uintptr_t, (uint8_t *)&t844 + 8, (uintptr_t)(3));
                            gm_tl874t2atnlh3 t845 = F.l5;
                            gm_tbil905j7kv47 t846 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l56));
                            gm_f_fit_8hvi4bv((void *)&F.l169, (void *)NULL, cx, NULL, t841, &t846, t842, t843, t844, t845);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t847 = (uint8_t)!((((uint8_t *)&F.l169))[0] != 0);
                        if (t847) {
                        } else {
                            gm_t39uai1ajk3qv t848 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l169) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t848);
                            return 2;
                        }
                        {
                            unsigned __int128 t849 = GM_LD(unsigned __int128, (((uint8_t *)&F.l169) + 16));
                            gm_t6evimt84lndq t850;
                            GM_ST(uint8_t, (uint8_t *)&t850 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t850 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t850 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t850 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t850 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t850 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t850 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t850 + 16), t849);
                            memset(&F.l166, 0, sizeof F.l166);
                            ((uint8_t *)&F.l166)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l166 + 16), t850);
                        }
                        goto gm_lb91;
                    }
gm_lb92:;
                    {
                        void * t851 = F.l0;
                        gm_tl874t2atnlh3 t852 = F.l5;
                        gm_b16_8 t853;
                        GM_ST(void *, (uint8_t *)&t853, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t853 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t854;
                        gm_f_unsupported_2seq49l((void *)&t854, t851, GM_CONV(gm_cseahvg8v7p0vs, t852), t853);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t854);
                        return 2;
                    }
                    F.l166 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb91:;
                memmove(((uint8_t *)&F.l165), ((uint8_t *)&F.l166), 112);
                goto gm_lb89;
            }
gm_lb90:;
            {
                void * t855 = F.l0;
                gm_tl874t2atnlh3 t856 = F.l5;
                gm_b16_8 t857;
                GM_ST(void *, (uint8_t *)&t857, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t857 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t858;
                gm_f_unsupported_2seq49l((void *)&t858, t855, GM_CONV(gm_cseahvg8v7p0vs, t856), t857);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t858);
                return 2;
            }
            F.l165 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb89:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l165), 112);
        return 3;
    }
gm_lb88:;
    {
        uint8_t t859 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t860 = (uint8_t)(t859 == ((uint8_t)23ULL));
        if (!t860) {
            goto gm_lb97;
        }
        {
            {
                uint8_t t861 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t862 = (uint8_t)(t861 == ((uint8_t)1ULL));
                if (!t862) {
                    goto gm_lb99;
                }
                double t863 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l61 = t863;
                {
                    double t864 = F.l61;
                    double t865 = F.l61;
                    uint8_t t866 = (!(t864 == t865));
                    gm_t6evimt84lndq t867;
                    memset(&t867, 0, sizeof t867);
                    GM_ST(uint8_t, ((uint8_t *)&t867 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t867 + 16), t866);
                    memset(&F.l170, 0, sizeof F.l170);
                    ((uint8_t *)&F.l170)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l170 + 16), t867);
                }
                goto gm_lb98;
            }
gm_lb99:;
            {
                void * t868 = F.l0;
                gm_tl874t2atnlh3 t869 = F.l5;
                gm_b16_8 t870;
                GM_ST(void *, (uint8_t *)&t870, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t870 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t871;
                gm_f_unsupported_2seq49l((void *)&t871, t868, GM_CONV(gm_cseahvg8v7p0vs, t869), t870);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t871);
                return 2;
            }
            F.l170 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb98:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l170), 112);
        return 3;
    }
gm_lb97:;
    {
        uint8_t t872 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t873 = (uint8_t)(t872 == ((uint8_t)24ULL));
        if (!t873) {
            goto gm_lb100;
        }
        {
            {
                uint8_t t874 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t875 = (uint8_t)(t874 == ((uint8_t)1ULL));
                if (!t875) {
                    goto gm_lb102;
                }
                double t876 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l62 = t876;
                double t877 = F.l62;
                double t878 = F.l62;
                uint8_t t879 = ((t877 == t878));
                if (t879) {
                    double t880 = F.l62;
                    double t881 = F.l62;
                    double t882 = (t880 - t881);
                    uint8_t t883 = (!(t882 == ((double)0e0)));
                    F.l172 = t883;
                } else {
                    F.l172 = ((uint8_t)0);
                }
                {
                    uint8_t t884 = F.l172;
                    gm_t6evimt84lndq t885;
                    memset(&t885, 0, sizeof t885);
                    GM_ST(uint8_t, ((uint8_t *)&t885 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t885 + 16), t884);
                    memset(&F.l171, 0, sizeof F.l171);
                    ((uint8_t *)&F.l171)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l171 + 16), t885);
                }
                goto gm_lb101;
            }
gm_lb102:;
            {
                void * t886 = F.l0;
                gm_tl874t2atnlh3 t887 = F.l5;
                gm_b16_8 t888;
                GM_ST(void *, (uint8_t *)&t888, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t888 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t889;
                gm_f_unsupported_2seq49l((void *)&t889, t886, GM_CONV(gm_cseahvg8v7p0vs, t887), t888);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t889);
                return 2;
            }
            F.l171 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb101:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l171), 112);
        return 3;
    }
gm_lb100:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_1424(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t1425 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t1426 = (uint8_t)(t1425 == ((uint8_t)66ULL));
        if (!t1426) {
            goto gm_lb205;
        }
        {
            {
                void * t1427 = GM_LD(void *, ((uint8_t *)&F.l9));
                uint64_t t1428 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1428)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1428, gm_srcicq0s9qknrke, 290, 26);
                uint8_t t1429 = GM_LD(uint8_t, ((((uint8_t *)t1427) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                uint8_t t1430 = (uint8_t)(t1429 == ((uint8_t)0ULL));
                if (!t1430) {
                    goto gm_lb207;
                }
                unsigned __int128 t1431 = GM_LD(unsigned __int128, ((((uint8_t *)t1427) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                F.l116 = t1431;
                unsigned __int128 t1432 = F.l116;
                uint64_t t1433 = (uint64_t)t1432;
                uint64_t t1434 = (uint64_t)(((uint64_t)14695981039346656037ULL) ^ t1433);
                F.l117 = t1434;
                {
                    void * t1435 = F.l0;
                    gm_t88rcucg1b7uk t1436 = F.l11;
                    void * t1437 = (void *)((uint8_t *)&F.l117);
                    gm_tl874t2atnlh3 t1438 = F.l5;
                    gm_t6evimt84lndq t1439 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                    gm_f_hash_value_j2e3sqh_sso7d0d((void *)&F.l192, (void *)NULL, cx, NULL, t1435, &t1439, t1436, t1437, t1438);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t1440 = (uint8_t)!((((uint8_t *)&F.l192))[0] != 0);
                if (t1440) {
                } else {
                    gm_t39uai1ajk3qv t1441 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l192) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1441);
                    return 2;
                }
                {
                    uint64_t t1442 = F.l117;
                    unsigned __int128 t1443 = (unsigned __int128)t1442;
                    gm_t6evimt84lndq t1444;
                    GM_ST(uint8_t, (uint8_t *)&t1444 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1444 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1444 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1444 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1444 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t1444 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1444 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t1444 + 16), t1443);
                    memset(&F.l191, 0, sizeof F.l191);
                    ((uint8_t *)&F.l191)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l191 + 16), t1444);
                }
                goto gm_lb206;
            }
gm_lb207:;
            {
                void * t1445 = F.l0;
                gm_tl874t2atnlh3 t1446 = F.l5;
                gm_b16_8 t1447;
                GM_ST(void *, (uint8_t *)&t1447, (void *)(gm_srffcdgl461h6));
                GM_ST(uintptr_t, (uint8_t *)&t1447 + 8, (uintptr_t)(14));
                gm_t39uai1ajk3qv t1448;
                gm_f_unsupported_2seq49l((void *)&t1448, t1445, GM_CONV(gm_cseahvg8v7p0vs, t1446), t1447);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1448);
                return 2;
            }
            F.l191 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb206:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l191), 112);
        return 3;
    }
gm_lb205:;
    {
        gm_t15hmfia7l7vj t1449 = F.l1;
        F.l118 = t1449;
        {
            void * t1450 = F.l0;
            gm_tl874t2atnlh3 t1451 = F.l5;
            gm_t15hmfia7l7vj t1452 = F.l118;
            gm_t9qn66h8f0ski t1453;
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1453 + 0), t1452);
            gm_b16_8 t1454 = gm_f_format_o6d0gj1_sso7d0d((void *)NULL, cx, NULL, t1453);
            if (gm_unw.kind) {
                return 1;
            }
            gm_b16_8 t1455 = GM_LD(gm_b16_8, ((uint8_t *)&t1454));
            gm_t39uai1ajk3qv t1456;
            gm_f_unsupported_2seq49l((void *)&t1456, t1450, GM_CONV(gm_cseahvg8v7p0vs, t1451), t1455);
            GM_ST(uint8_t, (uint8_t *)&F.l125 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.l125 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.l125 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&F.l125 + 8, 0);
            ((uint8_t *)&F.l125)[0] = 1;
            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l125 + 16), t1456);
        }
        return 3;
    }
gm_lb208:;
    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 24, 5);
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_210(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    void * t211 = F.l0;
    void * t212 = GM_LD(void *, ((uint8_t *)t211));
    void * t213 = (void *)(((uint8_t *)t212) + 8);
    F.l4 = t213;
    void * t214 = F.l3;
    gm_tl874t2atnlh3 t215 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t214) + 72));
    F.l5 = t215;
    {
        {
            uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t217 = (uint8_t)(t216 == ((uint8_t)67ULL));
            if (!t217) {
                goto gm_lb2;
            }
            {
                void * t218 = F.l0;
                gm_tl874t2atnlh3 t219 = F.l5;
                gm_b16_8 t220;
                GM_ST(void *, (uint8_t *)&t220, (void *)(gm_sd3b7a2bnmpef));
                GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(24));
                gm_t39uai1ajk3qv t221;
                gm_f_trap_jftbss6_sso7d0d((void *)&t221, (void *)NULL, cx, NULL, t218, t219, t220);
                if (gm_unw.kind) {
                    return 1;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t221);
                return 2;
            }
        }
gm_lb2:;
        {
            uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t223 = (uint8_t)(t222 == ((uint8_t)65ULL));
            if (!t223) {
                goto gm_lb3;
            }
            {
                {
                    {
                        void * t224 = F.l0;
                        void * t225 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t226, gm_srcicq0s9qknrke, 13, 38);
                        void * t227 = (void *)(((uint8_t *)t225) + (uintptr_t)((uint64_t)0ULL) * 88);
                        gm_f_eval_2vbtp1v_sso7d0d((void *)&F.l119, (void *)NULL, cx, NULL, t224, t227);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t228 = (uint8_t)!((((uint8_t *)&F.l119))[0] != 0);
                    if (t228) {
                    } else {
                        gm_t39uai1ajk3qv t229 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l119) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t229);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l120), (((uint8_t *)&F.l119) + 16), 48);
                    }
                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&F.l120) + 0));
                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)2ULL));
                    if (!t231) {
                        goto gm_lb5;
                    }
                    uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&F.l120) + 16));
                    F.l6 = t232;
                    {
                        void * t233 = F.l0;
                        void * t234 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t235)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t235, gm_srcicq0s9qknrke, 14, 32);
                        void * t236 = (void *)(((uint8_t *)t234) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_f_eval_2vbtp1v_sso7d0d((void *)&F.l121, (void *)NULL, cx, NULL, t233, t236);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t237 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                    if (t237) {
                    } else {
                        gm_t39uai1ajk3qv t238 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l121) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t238);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l121) + 16), 48);
                    }
                    uint8_t t239 = F.l6;
                    if (t239) {
                        gm_t6evimt84lndq t240;
                        gm_f_unit_value_evae6mr_sso7d0d((void *)&t240, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t240);
                        return 2;
                    }
                    {
                        void * t241 = F.l0;
                        gm_t6evimt84lndq t242 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l7));
                        gm_f_string_of_plna4gu_sso7d0d((void *)&F.l122, (void *)NULL, cx, NULL, t241, &t242);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t243 = (uint8_t)((((uint8_t *)&F.l122))[16] != 0);
                    if (t243) {
                        gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&F.l122));
                        F.l8 = t244;
                    } else {
                        void * t245 = F.l0;
                        gm_tl874t2atnlh3 t246 = F.l5;
                        gm_b16_8 t247;
                        GM_ST(void *, (uint8_t *)&t247, (void *)(gm_smqhtg33814q9));
                        GM_ST(uintptr_t, (uint8_t *)&t247 + 8, (uintptr_t)(22));
                        gm_t39uai1ajk3qv t248;
                        gm_f_unsupported_2seq49l((void *)&t248, t245, GM_CONV(gm_cseahvg8v7p0vs, t246), t247);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t248);
                        return 2;
                    }
                    {
                        void * t249 = F.l0;
                        gm_tl874t2atnlh3 t250 = F.l5;
                        gm_b16_8 t251 = F.l8;
                        gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                        gm_b16_8 t253;
                        GM_ST(void *, (uint8_t *)&t253, (void *)(gm_spi8n2atkg603));
                        GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(16));
                        uint8_t t254 = (gm_eq0iqiubfm7e(((uint8_t *)&t252), ((uint8_t *)&t253)));
                        if (t254) {
                            gm_b16_8 t255 = F.l8;
                            gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&t255));
                            F.l123 = t256;
                        } else {
                            gm_b16_8 t257 = F.l8;
                            gm_tnpifv20irnph t258;
                            GM_ST(gm_b16_8, ((uint8_t *)&t258 + 0), t257);
                            gm_b16_8 t259 = gm_f_format_u0vfg08_sso7d0d((void *)NULL, cx, NULL, t258);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
                            F.l123 = t260;
                        }
                        gm_b16_8 t261 = F.l123;
                        gm_t39uai1ajk3qv t262;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t262, (void *)NULL, cx, NULL, t249, t250, t261);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t262);
                        return 2;
                    }
                }
gm_lb5:;
                {
                    void * t263 = F.l0;
                    gm_tl874t2atnlh3 t264 = F.l5;
                    gm_b16_8 t265;
                    GM_ST(void *, (uint8_t *)&t265, (void *)(gm_s2kubr08sqj72));
                    GM_ST(uintptr_t, (uint8_t *)&t265 + 8, (uintptr_t)(14));
                    gm_t39uai1ajk3qv t266;
                    gm_f_unsupported_2seq49l((void *)&t266, t263, GM_CONV(gm_cseahvg8v7p0vs, t264), t265);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t266);
                    return 2;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 10, 5);
    }
gm_lb1:;
    void * t267 = F.l0;
    gm_b16_8 t268 = F.l2;
    gm_f_args_6f16vj1_sso7d0d((void *)&F.l124, (void *)NULL, cx, NULL, t267, t268);
    if (gm_unw.kind) {
        return 1;
    }
    uint8_t t269 = (uint8_t)!((((uint8_t *)&F.l124))[0] != 0);
    if (t269) {
    } else {
        gm_t39uai1ajk3qv t270 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l124) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t270);
        return 2;
    }
    gm_b16_8 t271 = GM_LD(gm_b16_8, (((uint8_t *)&F.l124) + 16));
    F.l9 = t271;
    uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
    uint8_t t273 = (t272 > ((uint64_t)0ULL));
    if (t273) {
        void * t274 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        memmove(((uint8_t *)&F.l10), (((uint8_t *)t274) + (uintptr_t)((uint64_t)0ULL) * 48), 48);
    } else {
        memset(&F.l10, 0, sizeof F.l10);
        GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)6ULL));
    }
    uint64_t t276 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t277 = (t276 > ((uint64_t)0ULL));
    if (t277) {
        void * t278 = GM_LD(void *, ((uint8_t *)&F.l2));
        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_t88rcucg1b7uk t280 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t278) + (uintptr_t)((uint64_t)0ULL) * 88));
        F.l11 = t280;
    } else {
        void * t281 = F.l3;
        gm_t88rcucg1b7uk t282 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t281));
        F.l11 = t282;
    }
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_283(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t284 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t285 = (uint8_t)(t284 == ((uint8_t)0ULL));
        if (!t285) {
            goto gm_lb8;
        }
        {
            {
                uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t287 = (uint8_t)(t286 == ((uint8_t)0ULL));
                if (!t287) {
                    goto gm_lb10;
                }
                unsigned __int128 t288 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l12 = t288;
                {
                    void * t289 = F.l4;
                    void * t290 = F.l3;
                    gm_t88rcucg1b7uk t291 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t290));
                    gm_f_kind_jcnt4hm((void *)&F.l128, t289, GM_CONV(gm_csguankko4lmhd, t291));
                }
                {
                    {
                        uint8_t t292 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                        uint8_t t293 = (uint8_t)(t292 == ((uint8_t)3ULL));
                        if (!t293) {
                            goto gm_lb12;
                        }
                        {
                            void * t294 = F.l0;
                            void * t295 = F.l0;
                            void * t296 = F.l0;
                            unsigned __int128 t297 = F.l12;
                            gm_t88rcucg1b7uk t298 = F.l11;
                            gm_tbil905j7kv47 t299;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t299, (void *)NULL, cx, NULL, t296, t297, t298);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t300 = gm_f_big_float_jmiufgl_sso7d0d((void *)NULL, cx, NULL, t295, &t299);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t301 = F.l3;
                            gm_t88rcucg1b7uk t302 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t301));
                            gm_f_round_float_saju9fu((void *)&F.l129, t294, t300, GM_CONV(gm_csguankko4lmhd, t302));
                        }
                        uint8_t t303 = (uint8_t)!((((uint8_t *)&F.l129))[0] != 0);
                        if (t303) {
                        } else {
                            gm_t39uai1ajk3qv t304 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l129) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t304);
                            return 2;
                        }
                        {
                            double t305 = GM_LD(double, (((uint8_t *)&F.l129) + 16));
                            gm_t6evimt84lndq t306;
                            memset(&t306, 0, sizeof t306);
                            GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t306 + 16), t305);
                            memset(&F.l127, 0, sizeof F.l127);
                            ((uint8_t *)&F.l127)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t306);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        {
                            {
                                uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                                uint8_t t308 = (uint8_t)(t307 == ((uint8_t)0ULL));
                                if (!t308) {
                                    goto gm_lb15;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                                uint8_t t310 = (uint8_t)(t309 == ((uint8_t)1ULL));
                                if (!t310) {
                                    goto gm_lb16;
                                }
                                goto gm_lb14;
                            }
gm_lb16:;
                            {
                                uint8_t t311 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                                uint8_t t312 = (uint8_t)(t311 == ((uint8_t)2ULL));
                                if (!t312) {
                                    goto gm_lb17;
                                }
                                goto gm_lb14;
                            }
gm_lb17:;
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            void * t313 = F.l0;
                            void * t314 = F.l0;
                            unsigned __int128 t315 = F.l12;
                            gm_t88rcucg1b7uk t316 = F.l11;
                            __int128 t317 = gm_f_int_value_6hmh8tj(t314, t315, GM_CONV(gm_csguankko4lmhd, t316));
                            unsigned __int128 t318;
                            memset(&t318, 0, sizeof t318); memcpy(&t318, ((uint8_t *)&t317), sizeof t318 < 16 ? sizeof t318 : 16);
                            void * t319 = F.l3;
                            gm_t88rcucg1b7uk t320 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t319));
                            unsigned __int128 t321 = gm_f_wrap_bt8r149(t313, t318, GM_CONV(gm_csguankko4lmhd, t320));
                            gm_t6evimt84lndq t322;
                            GM_ST(uint8_t, (uint8_t *)&t322 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t322 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t322 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t322 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t322 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t322 + 16), t321);
                            memset(&F.l127, 0, sizeof F.l127);
                            ((uint8_t *)&F.l127)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l127 + 16), t322);
                        }
                        goto gm_lb11;
                    }
gm_lb13:;
                    {
                        {
                            void * t323 = F.l0;
                            gm_tl874t2atnlh3 t324 = F.l5;
                            gm_b16_8 t325;
                            GM_ST(void *, (uint8_t *)&t325, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t325 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t326;
                            gm_f_unsupported_2seq49l((void *)&t326, t323, GM_CONV(gm_cseahvg8v7p0vs, t324), t325);
                            GM_ST(uint8_t, (uint8_t *)&F.l127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l127 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l127 + 8, 0);
                            ((uint8_t *)&F.l127)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l127 + 16), t326);
                        }
                        goto gm_lb11;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 26, 27);
                }
gm_lb11:;
                {
                    memmove(((uint8_t *)&F.l126), ((uint8_t *)&F.l127), 112);
                }
                goto gm_lb9;
            }
gm_lb10:;
            {
                uint8_t t327 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t328 = (uint8_t)(t327 == ((uint8_t)2ULL));
                if (!t328) {
                    goto gm_lb19;
                }
                uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 16));
                F.l13 = t329;
                uint8_t t330 = F.l13;
                if (t330) {
                    F.l130 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                } else {
                    F.l130 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                }
                {
                    unsigned __int128 t331 = F.l130;
                    gm_t6evimt84lndq t332;
                    GM_ST(uint8_t, (uint8_t *)&t332 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t332 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t332 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t332 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t332 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t332 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t332 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t332 + 16), t331);
                    memset(&F.l126, 0, sizeof F.l126);
                    ((uint8_t *)&F.l126)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l126 + 16), t332);
                }
                goto gm_lb9;
            }
gm_lb19:;
            {
                uint8_t t333 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t334 = (uint8_t)(t333 == ((uint8_t)1ULL));
                if (!t334) {
                    goto gm_lb20;
                }
                double t335 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l14 = t335;
                {
                    void * t336 = F.l0;
                    double t337 = F.l14;
                    void * t338 = F.l3;
                    gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t338));
                    gm_f_round_float_saju9fu((void *)&F.l131, t336, t337, GM_CONV(gm_csguankko4lmhd, t339));
                }
                uint8_t t340 = (uint8_t)!((((uint8_t *)&F.l131))[0] != 0);
                if (t340) {
                } else {
                    gm_t39uai1ajk3qv t341 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l131) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t341);
                    return 2;
                }
                {
                    double t342 = GM_LD(double, (((uint8_t *)&F.l131) + 16));
                    gm_t6evimt84lndq t343;
                    memset(&t343, 0, sizeof t343);
                    GM_ST(uint8_t, ((uint8_t *)&t343 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t343 + 16), t342);
                    memset(&F.l126, 0, sizeof F.l126);
                    ((uint8_t *)&F.l126)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l126 + 16), t343);
                }
                goto gm_lb9;
            }
gm_lb20:;
            {
                uint8_t t344 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t345 = (uint8_t)(t344 == ((uint8_t)10ULL));
                if (!t345) {
                    goto gm_lb21;
                }
                uint32_t t346 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                F.l15 = t346;
                {
                    void * t347 = F.l0;
                    gm_t88rcucg1b7uk t348 = F.l11;
                    uint32_t t349 = F.l15;
                    gm_f_variant_tag_4pbamin((void *)&F.l132, t347, GM_CONV(gm_csguankko4lmhd, t348), t349);
                }
                uint8_t t350 = (uint8_t)((((uint8_t *)&F.l132))[48] != 0);
                if (t350) {
                    memmove(((uint8_t *)&F.l16), ((uint8_t *)&F.l132), 48);
                } else {
                    void * t351 = F.l0;
                    gm_tl874t2atnlh3 t352 = F.l5;
                    gm_b16_8 t353;
                    GM_ST(void *, (uint8_t *)&t353, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t353 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t354;
                    gm_f_unsupported_2seq49l((void *)&t354, t351, GM_CONV(gm_cseahvg8v7p0vs, t352), t353);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t354);
                    return 2;
                }
                {
                    void * t355 = F.l0;
                    unsigned __int128 t356 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l16)));
                    void * t357 = F.l3;
                    gm_t88rcucg1b7uk t358 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t357));
                    unsigned __int128 t359 = gm_f_wrap_bt8r149(t355, t356, GM_CONV(gm_csguankko4lmhd, t358));
                    gm_t6evimt84lndq t360;
                    GM_ST(uint8_t, (uint8_t *)&t360 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t360 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t360 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t360 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t360 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t360 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t360 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t360 + 16), t359);
                    memset(&F.l126, 0, sizeof F.l126);
                    ((uint8_t *)&F.l126)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l126 + 16), t360);
                }
                goto gm_lb9;
            }
gm_lb21:;
            {
                {
                    void * t361 = F.l0;
                    gm_tl874t2atnlh3 t362 = F.l5;
                    gm_b16_8 t363;
                    GM_ST(void *, (uint8_t *)&t363, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t363 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t364;
                    gm_f_unsupported_2seq49l((void *)&t364, t361, GM_CONV(gm_cseahvg8v7p0vs, t362), t363);
                    GM_ST(uint8_t, (uint8_t *)&F.l126 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l126 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l126 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l126 + 8, 0);
                    ((uint8_t *)&F.l126)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l126 + 16), t364);
                }
                goto gm_lb9;
            }
gm_lb22:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 25, 21);
        }
gm_lb9:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l126), 112);
        return 3;
    }
gm_lb8:;
    {
        {
            {
                uint8_t t365 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t366 = (uint8_t)(t365 == ((uint8_t)1ULL));
                if (!t366) {
                    goto gm_lb25;
                }
                goto gm_lb24;
            }
gm_lb25:;
            {
                uint8_t t367 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t368 = (uint8_t)(t367 == ((uint8_t)3ULL));
                if (!t368) {
                    goto gm_lb26;
                }
                goto gm_lb24;
            }
gm_lb26:;
            {
                uint8_t t369 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t370 = (uint8_t)(t369 == ((uint8_t)4ULL));
                if (!t370) {
                    goto gm_lb27;
                }
                goto gm_lb24;
            }
gm_lb27:;
            {
                uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t372 = (uint8_t)(t371 == ((uint8_t)5ULL));
                if (!t372) {
                    goto gm_lb28;
                }
                goto gm_lb24;
            }
gm_lb28:;
            goto gm_lb23;
        }
gm_lb24:;
        {
            {
                uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t374 = (uint8_t)(t373 == ((uint8_t)0ULL));
                if (!t374) {
                    goto gm_lb30;
                }
                unsigned __int128 t375 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l17 = t375;
                {
                    {
                        {
                            void * t376 = F.l4;
                            void * t377 = F.l3;
                            gm_t88rcucg1b7uk t378 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t377));
                            gm_f_kind_jcnt4hm((void *)&F.l134, t376, GM_CONV(gm_csguankko4lmhd, t378));
                        }
                        uint8_t t379 = GM_LD(uint8_t, (((uint8_t *)&F.l134) + 0));
                        uint8_t t380 = (uint8_t)(t379 == ((uint8_t)3ULL));
                        if (!t380) {
                            goto gm_lb32;
                        }
                        {
                            void * t381 = F.l0;
                            void * t382 = F.l0;
                            void * t383 = F.l0;
                            unsigned __int128 t384 = F.l17;
                            gm_t88rcucg1b7uk t385 = F.l11;
                            gm_tbil905j7kv47 t386;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t386, (void *)NULL, cx, NULL, t383, t384, t385);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t387 = gm_f_big_float_jmiufgl_sso7d0d((void *)NULL, cx, NULL, t382, &t386);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t388 = F.l3;
                            gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t388));
                            gm_f_round_float_saju9fu((void *)&F.l135, t381, t387, GM_CONV(gm_csguankko4lmhd, t389));
                        }
                        uint8_t t390 = (uint8_t)!((((uint8_t *)&F.l135))[0] != 0);
                        if (t390) {
                        } else {
                            gm_t39uai1ajk3qv t391 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l135) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t391);
                            return 2;
                        }
                        {
                            double t392 = GM_LD(double, (((uint8_t *)&F.l135) + 16));
                            gm_t6evimt84lndq t393;
                            memset(&t393, 0, sizeof t393);
                            GM_ST(uint8_t, ((uint8_t *)&t393 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t393 + 16), t392);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t393);
                            return 2;
                        }
                    }
gm_lb32:;
                }
gm_lb31:;
                {
                    void * t394 = F.l0;
                    unsigned __int128 t395 = F.l17;
                    void * t396 = F.l3;
                    gm_t88rcucg1b7uk t397 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t396));
                    unsigned __int128 t398 = gm_f_wrap_bt8r149(t394, t395, GM_CONV(gm_csguankko4lmhd, t397));
                    gm_t6evimt84lndq t399;
                    GM_ST(uint8_t, (uint8_t *)&t399 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t399 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t399 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t399 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t399 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t399 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t399 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t399 + 16), t398);
                    memset(&F.l133, 0, sizeof F.l133);
                    ((uint8_t *)&F.l133)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t399);
                }
                goto gm_lb29;
            }
gm_lb30:;
            {
                uint8_t t400 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t401 = (uint8_t)(t400 == ((uint8_t)1ULL));
                if (!t401) {
                    goto gm_lb33;
                }
                double t402 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l18 = t402;
                {
                    {
                        {
                            void * t403 = F.l4;
                            void * t404 = F.l3;
                            gm_t88rcucg1b7uk t405 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t404));
                            gm_f_kind_jcnt4hm((void *)&F.l136, t403, GM_CONV(gm_csguankko4lmhd, t405));
                        }
                        uint8_t t406 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                        uint8_t t407 = (uint8_t)(t406 == ((uint8_t)3ULL));
                        if (!t407) {
                            goto gm_lb35;
                        }
                        {
                            void * t408 = F.l0;
                            double t409 = F.l18;
                            void * t410 = F.l3;
                            gm_t88rcucg1b7uk t411 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t410));
                            gm_f_round_float_saju9fu((void *)&F.l137, t408, t409, GM_CONV(gm_csguankko4lmhd, t411));
                        }
                        uint8_t t412 = (uint8_t)!((((uint8_t *)&F.l137))[0] != 0);
                        if (t412) {
                        } else {
                            gm_t39uai1ajk3qv t413 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l137) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t413);
                            return 2;
                        }
                        {
                            double t414 = GM_LD(double, (((uint8_t *)&F.l137) + 16));
                            gm_t6evimt84lndq t415;
                            memset(&t415, 0, sizeof t415);
                            GM_ST(uint8_t, ((uint8_t *)&t415 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t415 + 16), t414);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t415);
                            return 2;
                        }
                    }
gm_lb35:;
                }
gm_lb34:;
                {
                    void * t416 = F.l0;
                    double t417 = F.l18;
                    void * t418 = F.l3;
                    gm_t88rcucg1b7uk t419 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t418));
                    gm_t15hmfia7l7vj t420 = F.l1;
                    gm_f_float_to_int_sf4dap7_sso7d0d((void *)&F.l138, (void *)NULL, cx, NULL, t416, t417, t419, t420);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t421 = (uint8_t)((((uint8_t *)&F.l138))[48] != 0);
                if (t421) {
                    memmove(((uint8_t *)&F.l19), ((uint8_t *)&F.l138), 48);
                } else {
                    void * t422 = F.l0;
                    gm_tl874t2atnlh3 t423 = F.l5;
                    gm_b16_8 t424;
                    GM_ST(void *, (uint8_t *)&t424, (void *)(gm_s9o2c36nosv54));
                    GM_ST(uintptr_t, (uint8_t *)&t424 + 8, (uintptr_t)(40));
                    gm_t39uai1ajk3qv t425;
                    gm_f_trap_jftbss6_sso7d0d((void *)&t425, (void *)NULL, cx, NULL, t422, t423, t424);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t425);
                    return 2;
                }
                {
                    void * t426 = F.l0;
                    unsigned __int128 t427 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l19)));
                    void * t428 = F.l3;
                    gm_t88rcucg1b7uk t429 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t428));
                    unsigned __int128 t430 = gm_f_wrap_bt8r149(t426, t427, GM_CONV(gm_csguankko4lmhd, t429));
                    gm_t6evimt84lndq t431;
                    GM_ST(uint8_t, (uint8_t *)&t431 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t431 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t431 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t431 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t431 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t431 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t431 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t431 + 16), t430);
                    memset(&F.l133, 0, sizeof F.l133);
                    ((uint8_t *)&F.l133)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t431);
                }
                goto gm_lb29;
            }
gm_lb33:;
            {
                {
                    void * t432 = F.l0;
                    gm_tl874t2atnlh3 t433 = F.l5;
                    gm_b16_8 t434;
                    GM_ST(void *, (uint8_t *)&t434, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t434 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t435;
                    gm_f_unsupported_2seq49l((void *)&t435, t432, GM_CONV(gm_cseahvg8v7p0vs, t433), t434);
                    GM_ST(uint8_t, (uint8_t *)&F.l133 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l133 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l133 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l133 + 8, 0);
                    ((uint8_t *)&F.l133)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l133 + 16), t435);
                }
                goto gm_lb29;
            }
gm_lb36:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 39, 48);
        }
gm_lb29:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l133), 112);
        return 3;
    }
gm_lb23:;
    {
        uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t437 = (uint8_t)(t436 == ((uint8_t)2ULL));
        if (!t437) {
            goto gm_lb37;
        }
        {
            {
                uint8_t t438 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t439 = (uint8_t)(t438 == ((uint8_t)0ULL));
                if (!t439) {
                    goto gm_lb39;
                }
                unsigned __int128 t440 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l20 = t440;
                {
                    void * t441 = F.l0;
                    unsigned __int128 t442 = F.l20;
                    gm_t88rcucg1b7uk t443 = F.l11;
                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l21, (void *)NULL, cx, NULL, t441, t442, t443);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t444 = F.l0;
                    void * t445 = F.l3;
                    gm_t88rcucg1b7uk t446 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t445));
                    gm_f_int_range_hue3vms_sso7d0d((void *)&F.l22, (void *)NULL, cx, NULL, t444, t446);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t447 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                    uint8_t t448 = (t447 < ((int32_t)0LL));
                    if (t448) {
                        F.l140 = ((uint8_t)1);
                    } else {
                        int32_t t449 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l22) + 48)));
                        uint8_t t450 = (t449 > ((int32_t)0LL));
                        F.l140 = t450;
                    }
                }
                uint8_t t451 = F.l140;
                if (t451) {
                    void * t452 = F.l0;
                    gm_tl874t2atnlh3 t453 = F.l5;
                    gm_b16_8 t454;
                    GM_ST(void *, (uint8_t *)&t454, (void *)(gm_sjrfhni982v07));
                    GM_ST(uintptr_t, (uint8_t *)&t454 + 8, (uintptr_t)(31));
                    gm_t39uai1ajk3qv t455;
                    gm_f_trap_jftbss6_sso7d0d((void *)&t455, (void *)NULL, cx, NULL, t452, t453, t454);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t455);
                    return 2;
                }
                {
                    void * t456 = F.l0;
                    unsigned __int128 t457 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                    void * t458 = F.l3;
                    gm_t88rcucg1b7uk t459 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t458));
                    unsigned __int128 t460 = gm_f_wrap_bt8r149(t456, t457, GM_CONV(gm_csguankko4lmhd, t459));
                    gm_t6evimt84lndq t461;
                    GM_ST(uint8_t, (uint8_t *)&t461 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t461 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t461 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t461 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t461 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t461 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t461 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t461 + 16), t460);
                    memset(&F.l139, 0, sizeof F.l139);
                    ((uint8_t *)&F.l139)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l139 + 16), t461);
                }
                goto gm_lb38;
            }
gm_lb39:;
            {
                {
                    void * t462 = F.l0;
                    gm_tl874t2atnlh3 t463 = F.l5;
                    gm_b16_8 t464;
                    GM_ST(void *, (uint8_t *)&t464, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t464 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t465;
                    gm_f_unsupported_2seq49l((void *)&t465, t462, GM_CONV(gm_cseahvg8v7p0vs, t463), t464);
                    GM_ST(uint8_t, (uint8_t *)&F.l139 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l139 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l139 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l139 + 8, 0);
                    ((uint8_t *)&F.l139)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l139 + 16), t465);
                }
                goto gm_lb38;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 51, 20);
        }
gm_lb38:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l139), 112);
        return 3;
    }
gm_lb37:;
    {
        uint8_t t466 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t467 = (uint8_t)(t466 == ((uint8_t)6ULL));
        if (!t467) {
            goto gm_lb41;
        }
        {
            {
                {
                    void * t468 = F.l4;
                    void * t469 = F.l3;
                    gm_t88rcucg1b7uk t470 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t469));
                    gm_f_kind_jcnt4hm((void *)&F.l142, t468, GM_CONV(gm_csguankko4lmhd, t470));
                }
                uint8_t t471 = GM_LD(uint8_t, (((uint8_t *)&F.l142) + 0));
                uint8_t t472 = (uint8_t)(t471 == ((uint8_t)13ULL));
                if (!t472) {
                    goto gm_lb43;
                }
                gm_t88rcucg1b7uk t473 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l142) + 8));
                F.l23 = t473;
                {
                    {
                        uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t475 = (uint8_t)(t474 == ((uint8_t)0ULL));
                        if (!t475) {
                            goto gm_lb45;
                        }
                        unsigned __int128 t476 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                        F.l24 = t476;
                        {
                            void * t477 = F.l0;
                            unsigned __int128 t478 = F.l24;
                            gm_t88rcucg1b7uk t479 = F.l11;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l25, (void *)NULL, cx, NULL, t477, t478, t479);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t480 = F.l0;
                            gm_t88rcucg1b7uk t481 = F.l23;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l26, (void *)NULL, cx, NULL, t480, t481);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t482 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)));
                            uint8_t t483 = (t482 < ((int32_t)0LL));
                            if (t483) {
                                F.l144 = ((uint8_t)1);
                            } else {
                                int32_t t484 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l26) + 48)));
                                uint8_t t485 = (t484 > ((int32_t)0LL));
                                F.l144 = t485;
                            }
                        }
                        uint8_t t486 = F.l144;
                        if (t486) {
                            gm_t6evimt84lndq t487;
                            memset(&t487, 0, sizeof t487);
                            GM_ST(uint8_t, ((uint8_t *)&t487 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t487);
                            return 2;
                        }
                        {
                            void * t488 = F.l0;
                            unsigned __int128 t489 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)));
                            gm_t88rcucg1b7uk t490 = F.l23;
                            unsigned __int128 t491 = gm_f_wrap_bt8r149(t488, t489, GM_CONV(gm_csguankko4lmhd, t490));
                            gm_t6evimt84lndq t492;
                            GM_ST(uint8_t, (uint8_t *)&t492 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t492 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t492 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t492 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t492 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t492 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t492 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t492 + 16), t491);
                            void * t493 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t492, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ik5bo8hkp)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t494;
                            memset(&t494, 0, sizeof t494);
                            GM_ST(uint8_t, ((uint8_t *)&t494 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t494 + 16), t493);
                            memset(&F.l143, 0, sizeof F.l143);
                            ((uint8_t *)&F.l143)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l143 + 16), t494);
                        }
                        goto gm_lb44;
                    }
gm_lb45:;
                    {
                        uint8_t t495 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t496 = (uint8_t)(t495 == ((uint8_t)1ULL));
                        if (!t496) {
                            goto gm_lb46;
                        }
                        double t497 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                        F.l27 = t497;
                        {
                            double t498 = F.l27;
                            gm_f_float_exact_1g17c6c_sso7d0d((void *)&F.l145, (void *)NULL, cx, NULL, t498);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t499 = (uint8_t)((((uint8_t *)&F.l145))[96] != 0);
                        if (t499) {
                            memmove(((uint8_t *)&F.l28), ((uint8_t *)&F.l145), 96);
                        } else {
                            gm_t6evimt84lndq t500;
                            memset(&t500, 0, sizeof t500);
                            GM_ST(uint8_t, ((uint8_t *)&t500 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t500);
                            return 2;
                        }
                        {
                            uint8_t t501 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l28)));
                            uint8_t t502 = (uint8_t)!t501;
                            if (t502) {
                                gm_t6evimt84lndq t503;
                                memset(&t503, 0, sizeof t503);
                                GM_ST(uint8_t, ((uint8_t *)&t503 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t503);
                                return 2;
                            }
                        }
                        {
                            void * t504 = F.l0;
                            gm_t88rcucg1b7uk t505 = F.l23;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l29, (void *)NULL, cx, NULL, t504, t505);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t506 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l29)));
                            uint8_t t507 = (t506 < ((int32_t)0LL));
                            if (t507) {
                                F.l146 = ((uint8_t)1);
                            } else {
                                int32_t t508 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l29) + 48)));
                                uint8_t t509 = (t508 > ((int32_t)0LL));
                                F.l146 = t509;
                            }
                        }
                        uint8_t t510 = F.l146;
                        if (t510) {
                            gm_t6evimt84lndq t511;
                            memset(&t511, 0, sizeof t511);
                            GM_ST(uint8_t, ((uint8_t *)&t511 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t511);
                            return 2;
                        }
                        {
                            void * t512 = F.l0;
                            unsigned __int128 t513 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)));
                            gm_t88rcucg1b7uk t514 = F.l23;
                            unsigned __int128 t515 = gm_f_wrap_bt8r149(t512, t513, GM_CONV(gm_csguankko4lmhd, t514));
                            gm_t6evimt84lndq t516;
                            GM_ST(uint8_t, (uint8_t *)&t516 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t516 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t516 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t516 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t516 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t516 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t516 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t516 + 16), t515);
                            void * t517 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t516, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ks4ac8kcd11)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t518;
                            memset(&t518, 0, sizeof t518);
                            GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t518 + 16), t517);
                            memset(&F.l143, 0, sizeof F.l143);
                            ((uint8_t *)&F.l143)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l143 + 16), t518);
                        }
                        goto gm_lb44;
                    }
gm_lb46:;
                    {
                        {
                            void * t519 = F.l0;
                            gm_tl874t2atnlh3 t520 = F.l5;
                            gm_b16_8 t521;
                            GM_ST(void *, (uint8_t *)&t521, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t521 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t522;
                            gm_f_unsupported_2seq49l((void *)&t522, t519, GM_CONV(gm_cseahvg8v7p0vs, t520), t521);
                            GM_ST(uint8_t, (uint8_t *)&F.l143 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l143 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l143 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l143 + 8, 0);
                            ((uint8_t *)&F.l143)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l143 + 16), t522);
                        }
                        goto gm_lb44;
                    }
gm_lb47:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 62, 13);
                }
gm_lb44:;
                {
                    memmove(((uint8_t *)&F.l141), ((uint8_t *)&F.l143), 112);
                }
                goto gm_lb42;
            }
gm_lb43:;
            {
                void * t523 = F.l0;
                gm_tl874t2atnlh3 t524 = F.l5;
                gm_b16_8 t525;
                GM_ST(void *, (uint8_t *)&t525, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t525 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t526;
                gm_f_unsupported_2seq49l((void *)&t526, t523, GM_CONV(gm_cseahvg8v7p0vs, t524), t525);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t526);
                return 2;
            }
            F.l141 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb42:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l141), 112);
        return 3;
    }
gm_lb41:;
    {
        uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t528 = (uint8_t)(t527 == ((uint8_t)7ULL));
        if (!t528) {
            goto gm_lb48;
        }
        {
            void * t529 = F.l0;
            void * t530 = F.l3;
            gm_t88rcucg1b7uk t531 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t530));
            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l30, (void *)NULL, cx, NULL, t529, t531);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            gm_f_zero_s25l990_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            {
                uint8_t t532 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t533 = (uint8_t)(t532 == ((uint8_t)0ULL));
                if (!t533) {
                    goto gm_lb50;
                }
                unsigned __int128 t534 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l32 = t534;
                void * t535 = F.l0;
                unsigned __int128 t536 = F.l32;
                gm_t88rcucg1b7uk t537 = F.l11;
                gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL, t535, t536, t537);
                if (gm_unw.kind) {
                    return 1;
                }
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t538 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t539 = (uint8_t)(t538 == ((uint8_t)1ULL));
                if (!t539) {
                    goto gm_lb51;
                }
                double t540 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l33 = t540;
                double t541 = F.l33;
                double t542 = F.l33;
                uint8_t t543 = (!(t541 == t542));
                if (t543) {
                    gm_t6evimt84lndq t544;
                    GM_ST(uint8_t, (uint8_t *)&t544 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t544 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t544 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t544 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t544 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t544 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t544 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t544 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t544);
                    return 2;
                }
                {
                    {
                        {
                            double t545 = F.l33;
                            gm_f_float_exact_1g17c6c_sso7d0d((void *)&F.l147, (void *)NULL, cx, NULL, t545);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t546 = (uint8_t)((((uint8_t *)&F.l147))[96] != 0);
                        if (!t546) {
                            goto gm_lb53;
                        }
                        {
                            memmove(((uint8_t *)&F.l34), ((uint8_t *)&F.l147), 96);
                        }
                        {
                            gm_tbil905j7kv47 t547 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l34));
                            gm_tbil905j7kv47 t548 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l34) + 48));
                            gm_f_div_floor_u3mfihk_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL, &t547, &t548);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                {
                                    uint8_t t549 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    if (!t549) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    uint8_t t550 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    uint8_t t551 = (uint8_t)!t550;
                                    if (!t551) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    gm_tbil905j7kv47 t552 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l31));
                                    gm_tbil905j7kv47 t553;
                                    gm_f_one_08qg1op_sso7d0d((void *)&t553, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_f_add_420lj6o_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL, &t552, &t553);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                goto gm_lb54;
                            }
gm_lb55:;
                        }
gm_lb54:;
                        goto gm_lb52;
                    }
gm_lb53:;
                    double t554 = F.l33;
                    uint8_t t555 = (t554 < ((double)0e0));
                    if (t555) {
                        memmove(((uint8_t *)&F.l148), ((uint8_t *)&F.l30), 48);
                    } else {
                        memmove(((uint8_t *)&F.l148), (((uint8_t *)&F.l30) + 48), 48);
                    }
                    memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l148), 48);
                }
gm_lb52:;
                goto gm_lb49;
            }
gm_lb51:;
            {
                void * t556 = F.l0;
                gm_tl874t2atnlh3 t557 = F.l5;
                gm_b16_8 t558;
                GM_ST(void *, (uint8_t *)&t558, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t558 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t559;
                gm_f_unsupported_2seq49l((void *)&t559, t556, GM_CONV(gm_cseahvg8v7p0vs, t557), t558);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t559);
                return 2;
            }
gm_lb56:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 82, 13);
        }
gm_lb49:;
        {
            int32_t t560 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)));
            uint8_t t561 = (t560 < ((int32_t)0LL));
            if (t561) {
                memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l30), 48);
            }
        }
        {
            int32_t t562 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l30) + 48)));
            uint8_t t563 = (t562 > ((int32_t)0LL));
            if (t563) {
                memmove(((uint8_t *)&F.l31), (((uint8_t *)&F.l30) + 48), 48);
            }
        }
        {
            void * t564 = F.l0;
            unsigned __int128 t565 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)));
            void * t566 = F.l3;
            gm_t88rcucg1b7uk t567 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t566));
            unsigned __int128 t568 = gm_f_wrap_bt8r149(t564, t565, GM_CONV(gm_csguankko4lmhd, t567));
            gm_t6evimt84lndq t569;
            GM_ST(uint8_t, (uint8_t *)&t569 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t569 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t569 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t569 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t569 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t569 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t569 + 16), t568);
            memset(&F.l125, 0, sizeof F.l125);
            ((uint8_t *)&F.l125)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t569);
        }
        return 3;
    }
gm_lb48:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_570(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        {
            {
                uint8_t t571 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t572 = (uint8_t)(t571 == ((uint8_t)17ULL));
                if (!t572) {
                    goto gm_lb59;
                }
                goto gm_lb58;
            }
gm_lb59:;
            {
                uint8_t t573 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t574 = (uint8_t)(t573 == ((uint8_t)18ULL));
                if (!t574) {
                    goto gm_lb60;
                }
                goto gm_lb58;
            }
gm_lb60:;
            goto gm_lb57;
        }
gm_lb58:;
        {
            void * t575 = GM_LD(void *, ((uint8_t *)&F.l9));
            uint64_t t576 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t576)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t576, gm_srcicq0s9qknrke, 100, 18);
            memmove(((uint8_t *)&F.l35), (((uint8_t *)t575) + (uintptr_t)((uint64_t)1ULL) * 48), 48);
        }
        {
            {
                uint8_t t577 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t578 = (uint8_t)(t577 == ((uint8_t)0ULL));
                if (!t578) {
                    goto gm_lb62;
                }
                unsigned __int128 t579 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l36 = t579;
                {
                    {
                        uint8_t t580 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t581 = (uint8_t)(t580 == ((uint8_t)0ULL));
                        if (!t581) {
                            goto gm_lb64;
                        }
                        unsigned __int128 t582 = GM_LD(unsigned __int128, (((uint8_t *)&F.l35) + 16));
                        F.l37 = t582;
                        {
                            void * t583 = F.l0;
                            unsigned __int128 t584 = F.l36;
                            gm_t88rcucg1b7uk t585 = F.l11;
                            gm_tbil905j7kv47 t586;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t586, (void *)NULL, cx, NULL, t583, t584, t585);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t587 = F.l0;
                            unsigned __int128 t588 = F.l37;
                            void * t589 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t590 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t590)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t590, gm_srcicq0s9qknrke, 104, 58);
                            gm_t88rcucg1b7uk t591 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t589) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t592;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t592, (void *)NULL, cx, NULL, t587, t588, t591);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            int32_t t593 = gm_f_cmp_i1knrgu(&t586, &t592);
                            F.l38 = t593;
                        }
                        int32_t t594 = F.l38;
                        uint8_t t595 = (t594 <= ((int32_t)0LL));
                        gm_t15hmfia7l7vj t596 = F.l1;
                        uint8_t t597 = GM_LD(uint8_t, (((uint8_t *)&t596) + 0));
                        uint8_t t598 = (uint8_t)((t597 == ((uint8_t)17ULL)));
                        uint8_t t599 = ((t595 == t598));
                        gm_t15hmfia7l7vj t600;
                        GM_ST(uint8_t, (uint8_t *)&t600 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t600 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t600 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t600 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t600 + 0), ((uint8_t)17ULL));
                        if (t599) {
                            gm_t6evimt84lndq t601 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t601);
                        } else {
                            gm_t6evimt84lndq t602 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t602);
                        }
                        {
                            memmove(((uint8_t *)&F.l150), ((uint8_t *)&F.l151), 112);
                        }
                        goto gm_lb63;
                    }
gm_lb64:;
                    {
                        void * t603 = F.l0;
                        gm_tl874t2atnlh3 t604 = F.l5;
                        gm_b16_8 t605;
                        GM_ST(void *, (uint8_t *)&t605, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t605 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t606;
                        gm_f_unsupported_2seq49l((void *)&t606, t603, GM_CONV(gm_cseahvg8v7p0vs, t604), t605);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t606);
                        return 2;
                    }
                    F.l150 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb63:;
                memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l150), 112);
                goto gm_lb61;
            }
gm_lb62:;
            {
                uint8_t t607 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t608 = (uint8_t)(t607 == ((uint8_t)1ULL));
                if (!t608) {
                    goto gm_lb65;
                }
                double t609 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l39 = t609;
                {
                    {
                        uint8_t t610 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t611 = (uint8_t)(t610 == ((uint8_t)1ULL));
                        if (!t611) {
                            goto gm_lb67;
                        }
                        double t612 = GM_LD(double, (((uint8_t *)&F.l35) + 16));
                        F.l40 = t612;
                        double t613 = F.l39;
                        double t614 = F.l39;
                        uint8_t t615 = (!(t613 == t614));
                        if (t615) {
                            gm_t6evimt84lndq t616 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t616);
                            return 2;
                        }
                        double t617 = F.l40;
                        double t618 = F.l40;
                        uint8_t t619 = (!(t617 == t618));
                        if (t619) {
                            gm_t6evimt84lndq t620 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t620);
                            return 2;
                        }
                        {
                            {
                                double t621 = F.l39;
                                uint8_t t622 = ((t621 == ((double)0e0)));
                                if (!t622) {
                                    goto gm_lb69;
                                }
                                double t623 = F.l40;
                                uint8_t t624 = ((t623 == ((double)0e0)));
                                if (!t624) {
                                    goto gm_lb69;
                                }
                                gm_t15hmfia7l7vj t625 = F.l1;
                                uint8_t t626 = GM_LD(uint8_t, (((uint8_t *)&t625) + 0));
                                uint8_t t627 = (uint8_t)((t626 == ((uint8_t)17ULL)));
                                gm_t15hmfia7l7vj t628;
                                GM_ST(uint8_t, (uint8_t *)&t628 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t628 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t628 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t628 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t628 + 0), ((uint8_t)17ULL));
                                if (t627) {
                                    double t629 = F.l39;
                                    uint8_t t630 = (uint8_t)(__builtin_signbit(t629) != 0);
                                    if (t630) {
                                        gm_t6evimt84lndq t631 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                        memset(&F.l153, 0, sizeof F.l153);
                                        ((uint8_t *)&F.l153)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l153 + 16), t631);
                                    } else {
                                        gm_t6evimt84lndq t632 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                        memset(&F.l153, 0, sizeof F.l153);
                                        ((uint8_t *)&F.l153)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l153 + 16), t632);
                                    }
                                    memmove(gm_out, ((uint8_t *)&F.l153), 112);
                                    return 2;
                                }
                                double t633 = F.l39;
                                uint8_t t634 = (uint8_t)(__builtin_signbit(t633) != 0);
                                if (t634) {
                                    gm_t6evimt84lndq t635 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                    memset(&F.l154, 0, sizeof F.l154);
                                    ((uint8_t *)&F.l154)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l154 + 16), t635);
                                } else {
                                    gm_t6evimt84lndq t636 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l154, 0, sizeof F.l154);
                                    ((uint8_t *)&F.l154)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l154 + 16), t636);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l154), 112);
                                return 2;
                            }
gm_lb69:;
                        }
gm_lb68:;
                        double t637 = F.l39;
                        double t638 = F.l40;
                        uint8_t t639 = (t637 < t638);
                        gm_t15hmfia7l7vj t640 = F.l1;
                        uint8_t t641 = GM_LD(uint8_t, (((uint8_t *)&t640) + 0));
                        uint8_t t642 = (uint8_t)((t641 == ((uint8_t)17ULL)));
                        uint8_t t643 = ((t639 == t642));
                        gm_t15hmfia7l7vj t644;
                        GM_ST(uint8_t, (uint8_t *)&t644 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t644 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t644 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t644 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t644 + 0), ((uint8_t)17ULL));
                        if (t643) {
                            gm_t6evimt84lndq t645 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l155, 0, sizeof F.l155);
                            ((uint8_t *)&F.l155)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l155 + 16), t645);
                        } else {
                            gm_t6evimt84lndq t646 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l155, 0, sizeof F.l155);
                            ((uint8_t *)&F.l155)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l155 + 16), t646);
                        }
                        memmove(((uint8_t *)&F.l152), ((uint8_t *)&F.l155), 112);
                        goto gm_lb66;
                    }
gm_lb67:;
                    {
                        void * t647 = F.l0;
                        gm_tl874t2atnlh3 t648 = F.l5;
                        gm_b16_8 t649;
                        GM_ST(void *, (uint8_t *)&t649, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t649 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t650;
                        gm_f_unsupported_2seq49l((void *)&t650, t647, GM_CONV(gm_cseahvg8v7p0vs, t648), t649);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t650);
                        return 2;
                    }
                    F.l152 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb66:;
                memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l152), 112);
                goto gm_lb61;
            }
gm_lb65:;
            {
                {
                    void * t651 = F.l0;
                    gm_tl874t2atnlh3 t652 = F.l5;
                    gm_b16_8 t653;
                    GM_ST(void *, (uint8_t *)&t653, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t653 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t654;
                    gm_f_unsupported_2seq49l((void *)&t654, t651, GM_CONV(gm_cseahvg8v7p0vs, t652), t653);
                    GM_ST(uint8_t, (uint8_t *)&F.l149 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l149 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l149 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l149 + 8, 0);
                    ((uint8_t *)&F.l149)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l149 + 16), t654);
                }
                goto gm_lb61;
            }
gm_lb70:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 101, 13);
        }
gm_lb61:;
        {
            memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l149), 112);
        }
        return 3;
    }
gm_lb57:;
    {
        uint8_t t655 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t656 = (uint8_t)(t655 == ((uint8_t)19ULL));
        if (!t656) {
            goto gm_lb71;
        }
        {
            {
                uint8_t t657 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t658 = (uint8_t)(t657 == ((uint8_t)0ULL));
                if (!t658) {
                    goto gm_lb73;
                }
                unsigned __int128 t659 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l41 = t659;
                {
                    {
                        void * t660 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t661 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t661)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t661, gm_srcicq0s9qknrke, 122, 24);
                        uint8_t t662 = GM_LD(uint8_t, ((((uint8_t *)t660) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t663 = (uint8_t)(t662 == ((uint8_t)0ULL));
                        if (!t663) {
                            goto gm_lb75;
                        }
                        unsigned __int128 t664 = GM_LD(unsigned __int128, ((((uint8_t *)t660) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l42 = t664;
                        {
                            {
                                void * t665 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t666 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t666)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t666, gm_srcicq0s9qknrke, 123, 24);
                                uint8_t t667 = GM_LD(uint8_t, ((((uint8_t *)t665) + (uintptr_t)((uint64_t)2ULL) * 48) + 0));
                                uint8_t t668 = (uint8_t)(t667 == ((uint8_t)0ULL));
                                if (!t668) {
                                    goto gm_lb77;
                                }
                                unsigned __int128 t669 = GM_LD(unsigned __int128, ((((uint8_t *)t665) + (uintptr_t)((uint64_t)2ULL) * 48) + 16));
                                F.l43 = t669;
                                {
                                    void * t670 = F.l0;
                                    unsigned __int128 t671 = F.l41;
                                    gm_t88rcucg1b7uk t672 = F.l11;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l44, (void *)NULL, cx, NULL, t670, t671, t672);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                {
                                    void * t673 = F.l0;
                                    unsigned __int128 t674 = F.l42;
                                    gm_t88rcucg1b7uk t675 = F.l11;
                                    gm_tbil905j7kv47 t676 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t677;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&t677, (void *)NULL, cx, NULL, t673, t674, t675);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t678 = gm_f_cmp_i1knrgu(&t676, &t677);
                                    uint8_t t679 = (t678 < ((int32_t)0LL));
                                    if (t679) {
                                        void * t680 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t681 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t681)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t681, gm_srcicq0s9qknrke, 125, 53);
                                        gm_t6evimt84lndq t682 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t680) + (uintptr_t)((uint64_t)1ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t682);
                                        return 2;
                                    }
                                }
                                {
                                    void * t683 = F.l0;
                                    unsigned __int128 t684 = F.l43;
                                    gm_t88rcucg1b7uk t685 = F.l11;
                                    gm_tbil905j7kv47 t686 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t687;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&t687, (void *)NULL, cx, NULL, t683, t684, t685);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t688 = gm_f_cmp_i1knrgu(&t686, &t687);
                                    uint8_t t689 = (t688 > ((int32_t)0LL));
                                    if (t689) {
                                        void * t690 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t691 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t691)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t691, gm_srcicq0s9qknrke, 126, 53);
                                        gm_t6evimt84lndq t692 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t690) + (uintptr_t)((uint64_t)2ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t692);
                                        return 2;
                                    }
                                }
                                {
                                    gm_t6evimt84lndq t693 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l158, 0, sizeof F.l158);
                                    ((uint8_t *)&F.l158)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l158 + 16), t693);
                                }
                                goto gm_lb76;
                            }
gm_lb77:;
                            {
                                void * t694 = F.l0;
                                gm_tl874t2atnlh3 t695 = F.l5;
                                gm_b16_8 t696;
                                GM_ST(void *, (uint8_t *)&t696, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t696 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t697;
                                gm_f_unsupported_2seq49l((void *)&t697, t694, GM_CONV(gm_cseahvg8v7p0vs, t695), t696);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t697);
                                return 2;
                            }
                            F.l158 = GM_ZERO(gm_ttk92ufj2f6eh);
                        }
gm_lb76:;
                        memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l158), 112);
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t698 = F.l0;
                        gm_tl874t2atnlh3 t699 = F.l5;
                        gm_b16_8 t700;
                        GM_ST(void *, (uint8_t *)&t700, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t700 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t701;
                        gm_f_unsupported_2seq49l((void *)&t701, t698, GM_CONV(gm_cseahvg8v7p0vs, t699), t700);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t701);
                        return 2;
                    }
                    F.l157 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb74:;
                memmove(((uint8_t *)&F.l156), ((uint8_t *)&F.l157), 112);
                goto gm_lb72;
            }
gm_lb73:;
            {
                void * t702 = F.l0;
                gm_tl874t2atnlh3 t703 = F.l5;
                gm_b16_8 t704;
                GM_ST(void *, (uint8_t *)&t704, (void *)(gm_seg4idqqmijmd));
                GM_ST(uintptr_t, (uint8_t *)&t704 + 8, (uintptr_t)(33));
                gm_t39uai1ajk3qv t705;
                gm_f_unsupported_2seq49l((void *)&t705, t702, GM_CONV(gm_cseahvg8v7p0vs, t703), t704);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t705);
                return 2;
            }
            F.l156 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb72:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l156), 112);
        return 3;
    }
gm_lb71:;
    {
        uint8_t t706 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t707 = (uint8_t)(t706 == ((uint8_t)20ULL));
        if (!t707) {
            goto gm_lb78;
        }
        {
            {
                uint8_t t708 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t709 = (uint8_t)(t708 == ((uint8_t)0ULL));
                if (!t709) {
                    goto gm_lb80;
                }
                unsigned __int128 t710 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l45 = t710;
                {
                    void * t711 = F.l0;
                    unsigned __int128 t712 = F.l45;
                    gm_t88rcucg1b7uk t713 = F.l11;
                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l46, (void *)NULL, cx, NULL, t711, t712, t713);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t714 = F.l0;
                    void * t715 = F.l3;
                    gm_t88rcucg1b7uk t716 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t715));
                    gm_f_int_range_hue3vms_sso7d0d((void *)&F.l47, (void *)NULL, cx, NULL, t714, t716);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    gm_tbil905j7kv47 t717 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                    gm_f_abs_v7cf214_sso7d0d((void *)&F.l48, (void *)NULL, cx, NULL, &t717);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t718 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l47) + 48)));
                    uint8_t t719 = (t718 > ((int32_t)0LL));
                    if (t719) {
                        void * t720 = F.l0;
                        gm_tl874t2atnlh3 t721 = F.l5;
                        gm_b16_8 t722;
                        GM_ST(void *, (uint8_t *)&t722, (void *)(gm_sjn4krvshoajd));
                        GM_ST(uintptr_t, (uint8_t *)&t722 + 8, (uintptr_t)(25));
                        gm_t39uai1ajk3qv t723;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t723, (void *)NULL, cx, NULL, t720, t721, t722);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t723);
                        return 2;
                    }
                }
                {
                    void * t724 = F.l0;
                    unsigned __int128 t725 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)));
                    void * t726 = F.l3;
                    gm_t88rcucg1b7uk t727 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t726));
                    unsigned __int128 t728 = gm_f_wrap_bt8r149(t724, t725, GM_CONV(gm_csguankko4lmhd, t727));
                    gm_t6evimt84lndq t729;
                    GM_ST(uint8_t, (uint8_t *)&t729 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t729 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t729 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t729 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t729 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t729 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t729 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t729 + 16), t728);
                    memset(&F.l159, 0, sizeof F.l159);
                    ((uint8_t *)&F.l159)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t729);
                }
                goto gm_lb79;
            }
gm_lb80:;
            {
                uint8_t t730 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t731 = (uint8_t)(t730 == ((uint8_t)1ULL));
                if (!t731) {
                    goto gm_lb81;
                }
                double t732 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l49 = t732;
                double t733 = F.l49;
                uint8_t t734 = (t733 < ((double)0e0));
                if (t734) {
                    F.l161 = ((uint8_t)1);
                } else {
                    double t735 = F.l49;
                    uint8_t t736 = ((t735 == ((double)0e0)));
                    if (t736) {
                        double t737 = F.l49;
                        uint64_t t738;
                        memset(&t738, 0, sizeof t738); memcpy(&t738, ((uint8_t *)&t737), sizeof t738 < 8 ? sizeof t738 : 8);
                        unsigned __int128 n739 = (unsigned __int128)((uint64_t)63ULL);
                        if (n739 >= 64) gm_trap_shift((uint64_t)n739, "u64", gm_srcicq0s9qknrke, 137, 61);
                        uint64_t t740 = (uint64_t)(t738 >> (int)n739);
                        uint8_t t741 = ((t740 == ((uint64_t)1ULL)));
                        F.l162 = t741;
                    } else {
                        F.l162 = ((uint8_t)0);
                    }
                    uint8_t t742 = F.l162;
                    F.l161 = t742;
                }
                uint8_t t743 = F.l161;
                if (t743) {
                    double t744 = F.l49;
                    double t745 = -t744;
                    F.l160 = t745;
                } else {
                    double t746 = F.l49;
                    F.l160 = t746;
                }
                {
                    double t747 = F.l160;
                    gm_t6evimt84lndq t748;
                    memset(&t748, 0, sizeof t748);
                    GM_ST(uint8_t, ((uint8_t *)&t748 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t748 + 16), t747);
                    memset(&F.l159, 0, sizeof F.l159);
                    ((uint8_t *)&F.l159)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t748);
                }
                goto gm_lb79;
            }
gm_lb81:;
            {
                {
                    void * t749 = F.l0;
                    gm_tl874t2atnlh3 t750 = F.l5;
                    gm_b16_8 t751;
                    GM_ST(void *, (uint8_t *)&t751, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t751 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t752;
                    gm_f_unsupported_2seq49l((void *)&t752, t749, GM_CONV(gm_cseahvg8v7p0vs, t750), t751);
                    GM_ST(uint8_t, (uint8_t *)&F.l159 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l159 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l159 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l159 + 8, 0);
                    ((uint8_t *)&F.l159)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l159 + 16), t752);
                }
                goto gm_lb79;
            }
gm_lb82:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 129, 17);
        }
gm_lb79:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l159), 112);
        return 3;
    }
gm_lb78:;
    {
        uint8_t t753 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t754 = (uint8_t)(t753 == ((uint8_t)21ULL));
        if (!t754) {
            goto gm_lb83;
        }
        {
            {
                uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t756 = (uint8_t)(t755 == ((uint8_t)0ULL));
                if (!t756) {
                    goto gm_lb85;
                }
                unsigned __int128 t757 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l50 = t757;
                {
                    {
                        void * t758 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t759 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t759)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t759, gm_srcicq0s9qknrke, 142, 23);
                        uint8_t t760 = GM_LD(uint8_t, ((((uint8_t *)t758) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t761 = (uint8_t)(t760 == ((uint8_t)0ULL));
                        if (!t761) {
                            goto gm_lb87;
                        }
                        unsigned __int128 t762 = GM_LD(unsigned __int128, ((((uint8_t *)t758) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l51 = t762;
                        {
                            void * t763 = F.l0;
                            unsigned __int128 t764 = F.l50;
                            gm_t88rcucg1b7uk t765 = F.l11;
                            gm_tbil905j7kv47 t766;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t766, (void *)NULL, cx, NULL, t763, t764, t765);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t767 = F.l0;
                            unsigned __int128 t768 = F.l51;
                            void * t769 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t770 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t770)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t770, gm_srcicq0s9qknrke, 143, 50);
                            gm_t88rcucg1b7uk t771 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t769) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t772;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t772, (void *)NULL, cx, NULL, t767, t768, t771);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_tbil905j7kv47 t773;
                            gm_f_sub_pktm5cr_sso7d0d((void *)&t773, (void *)NULL, cx, NULL, &t766, &t772);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_f_abs_v7cf214_sso7d0d((void *)&F.l52, (void *)NULL, cx, NULL, &t773);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t774 = F.l0;
                            unsigned __int128 t775 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l52)));
                            void * t776 = F.l3;
                            gm_t88rcucg1b7uk t777 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t776));
                            unsigned __int128 t778 = gm_f_wrap_bt8r149(t774, t775, GM_CONV(gm_csguankko4lmhd, t777));
                            gm_t6evimt84lndq t779;
                            GM_ST(uint8_t, (uint8_t *)&t779 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t779 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t779 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t779 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t779 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t779 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t779 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t779 + 16), t778);
                            memset(&F.l164, 0, sizeof F.l164);
                            ((uint8_t *)&F.l164)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l164 + 16), t779);
                        }
                        goto gm_lb86;
                    }
gm_lb87:;
                    {
                        void * t780 = F.l0;
                        gm_tl874t2atnlh3 t781 = F.l5;
                        gm_b16_8 t782;
                        GM_ST(void *, (uint8_t *)&t782, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t782 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t783;
                        gm_f_unsupported_2seq49l((void *)&t783, t780, GM_CONV(gm_cseahvg8v7p0vs, t781), t782);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t783);
                        return 2;
                    }
                    F.l164 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb86:;
                memmove(((uint8_t *)&F.l163), ((uint8_t *)&F.l164), 112);
                goto gm_lb84;
            }
gm_lb85:;
            {
                void * t784 = F.l0;
                gm_tl874t2atnlh3 t785 = F.l5;
                gm_b16_8 t786;
                GM_ST(void *, (uint8_t *)&t786, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t786 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t787;
                gm_f_unsupported_2seq49l((void *)&t787, t784, GM_CONV(gm_cseahvg8v7p0vs, t785), t786);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t787);
                return 2;
            }
            F.l163 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb84:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l163), 112);
        return 3;
    }
gm_lb83:;
    {
        uint8_t t788 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t789 = (uint8_t)(t788 == ((uint8_t)22ULL));
        if (!t789) {
            goto gm_lb88;
        }
        gm_t9qkh0rsooc8d t790 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 4));
        F.l53 = t790;
        {
            {
                uint8_t t791 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t792 = (uint8_t)(t791 == ((uint8_t)0ULL));
                if (!t792) {
                    goto gm_lb90;
                }
                unsigned __int128 t793 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l54 = t793;
                {
                    {
                        void * t794 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t795 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t795)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t795, gm_srcicq0s9qknrke, 148, 23);
                        uint8_t t796 = GM_LD(uint8_t, ((((uint8_t *)t794) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t797 = (uint8_t)(t796 == ((uint8_t)0ULL));
                        if (!t797) {
                            goto gm_lb92;
                        }
                        unsigned __int128 t798 = GM_LD(unsigned __int128, ((((uint8_t *)t794) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l55 = t798;
                        {
                            void * t799 = F.l0;
                            unsigned __int128 t800 = F.l54;
                            gm_t88rcucg1b7uk t801 = F.l11;
                            gm_tbil905j7kv47 t802;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t802, (void *)NULL, cx, NULL, t799, t800, t801);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            unsigned __int128 t803 = F.l55;
                            uint32_t t804 = (uint32_t)t803;
                            gm_f_pow_mhlb5fr_sso7d0d((void *)&F.l56, (void *)NULL, cx, NULL, &t802, t804);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        gm_t88rcucg1b7uk t805 = F.l11;
                        F.l57 = t805;
                        {
                            void * t806 = F.l0;
                            gm_t88rcucg1b7uk t807 = F.l57;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l58, (void *)NULL, cx, NULL, t806, t807);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t808 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)));
                            uint8_t t809 = (t808 >= ((int32_t)0LL));
                            if (t809) {
                                int32_t t810 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l58) + 48)));
                                uint8_t t811 = (t810 <= ((int32_t)0LL));
                                F.l167 = t811;
                            } else {
                                F.l167 = ((uint8_t)0);
                            }
                        }
                        uint8_t t812 = F.l167;
                        F.l59 = t812;
                        {
                            {
                                uint8_t t813 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t814 = (uint8_t)(t813 == ((uint8_t)3ULL));
                                if (!t814) {
                                    goto gm_lb94;
                                }
                                uint8_t t815 = F.l59;
                                if (t815) {
                                    void * t816 = F.l0;
                                    unsigned __int128 t817 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)));
                                    gm_t88rcucg1b7uk t818 = F.l57;
                                    unsigned __int128 t819 = gm_f_wrap_bt8r149(t816, t817, GM_CONV(gm_csguankko4lmhd, t818));
                                    gm_t6evimt84lndq t820;
                                    GM_ST(uint8_t, (uint8_t *)&t820 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t820 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t820 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t820 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t820 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t820 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t820 + 0), ((uint8_t)0ULL));
                                    GM_ST(unsigned __int128, ((uint8_t *)&t820 + 16), t819);
                                    void * t821 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t820, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k94t53tm0ps)));
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_t6evimt84lndq t822;
                                    memset(&t822, 0, sizeof t822);
                                    GM_ST(uint8_t, ((uint8_t *)&t822 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t822 + 16), t821);
                                    memset(&F.l168, 0, sizeof F.l168);
                                    ((uint8_t *)&F.l168)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l168 + 16), t822);
                                } else {
                                    gm_t6evimt84lndq t823;
                                    memset(&t823, 0, sizeof t823);
                                    GM_ST(uint8_t, ((uint8_t *)&t823 + 0), ((uint8_t)6ULL));
                                    memset(&F.l168, 0, sizeof F.l168);
                                    ((uint8_t *)&F.l168)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l168 + 16), t823);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l168), 112);
                                return 2;
                            }
gm_lb94:;
                            {
                                uint8_t t824 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t825 = (uint8_t)(t824 == ((uint8_t)0ULL));
                                if (!t825) {
                                    goto gm_lb95;
                                }
                                uint8_t t826 = F.l59;
                                uint8_t t827 = (uint8_t)!t826;
                                if (t827) {
                                    {
                                        void * t828 = F.l0;
                                        unsigned __int128 t829 = F.l54;
                                        gm_t88rcucg1b7uk t830 = F.l11;
                                        gm_tbil905j7kv47 t831;
                                        gm_f_big_of_1cq0qao_sso7d0d((void *)&t831, (void *)NULL, cx, NULL, t828, t829, t830);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t832 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &t831);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        F.l60 = t832;
                                    }
                                    {
                                        void * t833 = F.l0;
                                        gm_tl874t2atnlh3 t834 = F.l5;
                                        gm_b16_8 t835 = F.l60;
                                        unsigned __int128 t836 = F.l55;
                                        gm_tou0girmhri5g t837;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t837 + 0), t835);
                                        GM_ST(unsigned __int128, ((uint8_t *)&t837 + 16), t836);
                                        gm_b16_8 t838 = gm_f_format_0sujqbp_sso7d0d((void *)NULL, cx, NULL, &t837);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t839 = GM_LD(gm_b16_8, ((uint8_t *)&t838));
                                        gm_t39uai1ajk3qv t840;
                                        gm_f_trap_jftbss6_sso7d0d((void *)&t840, (void *)NULL, cx, NULL, t833, t834, t839);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t840);
                                        return 2;
                                    }
                                }
                                goto gm_lb93;
                            }
gm_lb95:;
                            {
                                goto gm_lb93;
                            }
gm_lb96:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 153, 13);
                        }
gm_lb93:;
                        {
                            void * t841 = F.l0;
                            gm_t9qkh0rsooc8d t842 = F.l53;
                            gm_t88rcucg1b7uk t843 = F.l57;
                            gm_b16_8 t844;
                            GM_ST(void *, (uint8_t *)&t844, (void *)(gm_svpofgjtij7vj));
                            GM_ST(uintptr_t, (uint8_t *)&t844 + 8, (uintptr_t)(3));
                            gm_tl874t2atnlh3 t845 = F.l5;
                            gm_tbil905j7kv47 t846 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l56));
                            gm_f_fit_8hvi4bv_sso7d0d((void *)&F.l169, (void *)NULL, cx, NULL, t841, &t846, t842, t843, t844, t845);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t847 = (uint8_t)!((((uint8_t *)&F.l169))[0] != 0);
                        if (t847) {
                        } else {
                            gm_t39uai1ajk3qv t848 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l169) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t848);
                            return 2;
                        }
                        {
                            unsigned __int128 t849 = GM_LD(unsigned __int128, (((uint8_t *)&F.l169) + 16));
                            gm_t6evimt84lndq t850;
                            GM_ST(uint8_t, (uint8_t *)&t850 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t850 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t850 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t850 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t850 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t850 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t850 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t850 + 16), t849);
                            memset(&F.l166, 0, sizeof F.l166);
                            ((uint8_t *)&F.l166)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l166 + 16), t850);
                        }
                        goto gm_lb91;
                    }
gm_lb92:;
                    {
                        void * t851 = F.l0;
                        gm_tl874t2atnlh3 t852 = F.l5;
                        gm_b16_8 t853;
                        GM_ST(void *, (uint8_t *)&t853, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t853 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t854;
                        gm_f_unsupported_2seq49l((void *)&t854, t851, GM_CONV(gm_cseahvg8v7p0vs, t852), t853);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t854);
                        return 2;
                    }
                    F.l166 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb91:;
                memmove(((uint8_t *)&F.l165), ((uint8_t *)&F.l166), 112);
                goto gm_lb89;
            }
gm_lb90:;
            {
                void * t855 = F.l0;
                gm_tl874t2atnlh3 t856 = F.l5;
                gm_b16_8 t857;
                GM_ST(void *, (uint8_t *)&t857, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t857 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t858;
                gm_f_unsupported_2seq49l((void *)&t858, t855, GM_CONV(gm_cseahvg8v7p0vs, t856), t857);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t858);
                return 2;
            }
            F.l165 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb89:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l165), 112);
        return 3;
    }
gm_lb88:;
    {
        uint8_t t859 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t860 = (uint8_t)(t859 == ((uint8_t)23ULL));
        if (!t860) {
            goto gm_lb97;
        }
        {
            {
                uint8_t t861 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t862 = (uint8_t)(t861 == ((uint8_t)1ULL));
                if (!t862) {
                    goto gm_lb99;
                }
                double t863 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l61 = t863;
                {
                    double t864 = F.l61;
                    double t865 = F.l61;
                    uint8_t t866 = (!(t864 == t865));
                    gm_t6evimt84lndq t867;
                    memset(&t867, 0, sizeof t867);
                    GM_ST(uint8_t, ((uint8_t *)&t867 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t867 + 16), t866);
                    memset(&F.l170, 0, sizeof F.l170);
                    ((uint8_t *)&F.l170)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l170 + 16), t867);
                }
                goto gm_lb98;
            }
gm_lb99:;
            {
                void * t868 = F.l0;
                gm_tl874t2atnlh3 t869 = F.l5;
                gm_b16_8 t870;
                GM_ST(void *, (uint8_t *)&t870, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t870 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t871;
                gm_f_unsupported_2seq49l((void *)&t871, t868, GM_CONV(gm_cseahvg8v7p0vs, t869), t870);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t871);
                return 2;
            }
            F.l170 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb98:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l170), 112);
        return 3;
    }
gm_lb97:;
    {
        uint8_t t872 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t873 = (uint8_t)(t872 == ((uint8_t)24ULL));
        if (!t873) {
            goto gm_lb100;
        }
        {
            {
                uint8_t t874 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t875 = (uint8_t)(t874 == ((uint8_t)1ULL));
                if (!t875) {
                    goto gm_lb102;
                }
                double t876 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l62 = t876;
                double t877 = F.l62;
                double t878 = F.l62;
                uint8_t t879 = ((t877 == t878));
                if (t879) {
                    double t880 = F.l62;
                    double t881 = F.l62;
                    double t882 = (t880 - t881);
                    uint8_t t883 = (!(t882 == ((double)0e0)));
                    F.l172 = t883;
                } else {
                    F.l172 = ((uint8_t)0);
                }
                {
                    uint8_t t884 = F.l172;
                    gm_t6evimt84lndq t885;
                    memset(&t885, 0, sizeof t885);
                    GM_ST(uint8_t, ((uint8_t *)&t885 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t885 + 16), t884);
                    memset(&F.l171, 0, sizeof F.l171);
                    ((uint8_t *)&F.l171)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l171 + 16), t885);
                }
                goto gm_lb101;
            }
gm_lb102:;
            {
                void * t886 = F.l0;
                gm_tl874t2atnlh3 t887 = F.l5;
                gm_b16_8 t888;
                GM_ST(void *, (uint8_t *)&t888, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t888 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t889;
                gm_f_unsupported_2seq49l((void *)&t889, t886, GM_CONV(gm_cseahvg8v7p0vs, t887), t888);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t889);
                return 2;
            }
            F.l171 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb101:;
        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l171), 112);
        return 3;
    }
gm_lb100:;
    return 0;
#undef F
}
extern __attribute__((aligned(4))) uint8_t gm_f_bit_4j6pkur(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_builtin_psq6ql3 F;
    GM_STACK_CHECK(&F, 17644u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    switch (gm_c_builtin_psq6ql3_210(&F, env, cx, inst, gm_out)) {
    case 1:
        goto gm_lad;
    case 2:
        goto gm_fdone;
    }
    {
        {
            switch (gm_c_builtin_psq6ql3_283(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            switch (gm_c_builtin_psq6ql3_570(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            {
                {
                    uint8_t t890 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t891 = (uint8_t)(t890 == ((uint8_t)25ULL));
                    if (!t891) {
                        goto gm_lb103;
                    }
                    {
                        {
                            uint8_t t892 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t893 = (uint8_t)(t892 == ((uint8_t)1ULL));
                            if (!t893) {
                                goto gm_lb105;
                            }
                            double t894 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l63 = t894;
                            {
                                double t895 = F.l63;
                                double t896 = F.l63;
                                double t897 = (t895 - t896);
                                uint8_t t898 = ((t897 == ((double)0e0)));
                                gm_t6evimt84lndq t899;
                                memset(&t899, 0, sizeof t899);
                                GM_ST(uint8_t, ((uint8_t *)&t899 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t899 + 16), t898);
                                memset(&F.l173, 0, sizeof F.l173);
                                ((uint8_t *)&F.l173)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l173 + 16), t899);
                            }
                            goto gm_lb104;
                        }
gm_lb105:;
                        {
                            void * t900 = F.l0;
                            gm_tl874t2atnlh3 t901 = F.l5;
                            gm_b16_8 t902;
                            GM_ST(void *, (uint8_t *)&t902, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t902 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t903;
                            gm_f_unsupported_2seq49l((void *)&t903, t900, GM_CONV(gm_cseahvg8v7p0vs, t901), t902);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t903);
                            goto gm_fdone;
                        }
                        F.l173 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb104:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l173), 112);
                    goto gm_lb7;
                }
gm_lb103:;
                {
                    uint8_t t904 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t905 = (uint8_t)(t904 == ((uint8_t)26ULL));
                    if (!t905) {
                        goto gm_lb106;
                    }
                    {
                        {
                            uint8_t t906 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t907 = (uint8_t)(t906 == ((uint8_t)1ULL));
                            if (!t907) {
                                goto gm_lb108;
                            }
                            double t908 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l64 = t908;
                            {
                                double t909 = F.l64;
                                uint64_t t910;
                                memset(&t910, 0, sizeof t910); memcpy(&t910, ((uint8_t *)&t909), sizeof t910 < 8 ? sizeof t910 : 8);
                                unsigned __int128 n911 = (unsigned __int128)((uint64_t)63ULL);
                                if (n911 >= 64) gm_trap_shift((uint64_t)n911, "u64", gm_srcicq0s9qknrke, 177, 19);
                                uint64_t t912 = (uint64_t)(t910 >> (int)n911);
                                uint8_t t913 = ((t912 == ((uint64_t)1ULL)));
                                gm_t6evimt84lndq t914;
                                memset(&t914, 0, sizeof t914);
                                GM_ST(uint8_t, ((uint8_t *)&t914 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t914 + 16), t913);
                                memset(&F.l174, 0, sizeof F.l174);
                                ((uint8_t *)&F.l174)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l174 + 16), t914);
                            }
                            goto gm_lb107;
                        }
gm_lb108:;
                        {
                            void * t915 = F.l0;
                            gm_tl874t2atnlh3 t916 = F.l5;
                            gm_b16_8 t917;
                            GM_ST(void *, (uint8_t *)&t917, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t917 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t918;
                            gm_f_unsupported_2seq49l((void *)&t918, t915, GM_CONV(gm_cseahvg8v7p0vs, t916), t917);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t918);
                            goto gm_fdone;
                        }
                        F.l174 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb107:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l174), 112);
                    goto gm_lb7;
                }
gm_lb106:;
                {
                    uint8_t t919 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t920 = (uint8_t)(t919 == ((uint8_t)15ULL));
                    if (!t920) {
                        goto gm_lb109;
                    }
                    {
                        {
                            uint8_t t921 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t922 = (uint8_t)(t921 == ((uint8_t)10ULL));
                            if (!t922) {
                                goto gm_lb111;
                            }
                            uint32_t t923 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                            F.l65 = t923;
                            {
                                void * t924 = F.l0;
                                gm_t88rcucg1b7uk t925 = F.l11;
                                uint32_t t926 = F.l65;
                                gm_f_variant_tag_4pbamin((void *)&F.l176, t924, GM_CONV(gm_csguankko4lmhd, t925), t926);
                            }
                            uint8_t t927 = (uint8_t)((((uint8_t *)&F.l176))[48] != 0);
                            if (t927) {
                                memmove(((uint8_t *)&F.l66), ((uint8_t *)&F.l176), 48);
                            } else {
                                void * t928 = F.l0;
                                gm_tl874t2atnlh3 t929 = F.l5;
                                gm_b16_8 t930;
                                GM_ST(void *, (uint8_t *)&t930, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t930 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t931;
                                gm_f_unsupported_2seq49l((void *)&t931, t928, GM_CONV(gm_cseahvg8v7p0vs, t929), t930);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t931);
                                goto gm_fdone;
                            }
                            {
                                void * t932 = F.l0;
                                unsigned __int128 t933 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l66)));
                                void * t934 = F.l3;
                                gm_t88rcucg1b7uk t935 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t934));
                                unsigned __int128 t936 = gm_f_wrap_bt8r149(t932, t933, GM_CONV(gm_csguankko4lmhd, t935));
                                gm_t6evimt84lndq t937;
                                GM_ST(uint8_t, (uint8_t *)&t937 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t937 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t937 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t937 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t937 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t937 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t937 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t937 + 16), t936);
                                memset(&F.l175, 0, sizeof F.l175);
                                ((uint8_t *)&F.l175)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l175 + 16), t937);
                            }
                            goto gm_lb110;
                        }
gm_lb111:;
                        {
                            void * t938 = F.l0;
                            gm_tl874t2atnlh3 t939 = F.l5;
                            gm_b16_8 t940;
                            GM_ST(void *, (uint8_t *)&t940, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t940 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t941;
                            gm_f_unsupported_2seq49l((void *)&t941, t938, GM_CONV(gm_cseahvg8v7p0vs, t939), t940);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t941);
                            goto gm_fdone;
                        }
                        F.l175 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb110:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l175), 112);
                    goto gm_lb7;
                }
gm_lb109:;
                {
                    {
                        {
                            uint8_t t942 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t943 = (uint8_t)(t942 == ((uint8_t)37ULL));
                            if (!t943) {
                                goto gm_lb114;
                            }
                            goto gm_lb113;
                        }
gm_lb114:;
                        {
                            uint8_t t944 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t945 = (uint8_t)(t944 == ((uint8_t)38ULL));
                            if (!t945) {
                                goto gm_lb115;
                            }
                            goto gm_lb113;
                        }
gm_lb115:;
                        {
                            uint8_t t946 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t947 = (uint8_t)(t946 == ((uint8_t)39ULL));
                            if (!t947) {
                                goto gm_lb116;
                            }
                            goto gm_lb113;
                        }
gm_lb116:;
                        {
                            uint8_t t948 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t949 = (uint8_t)(t948 == ((uint8_t)40ULL));
                            if (!t949) {
                                goto gm_lb117;
                            }
                            goto gm_lb113;
                        }
gm_lb117:;
                        goto gm_lb112;
                    }
gm_lb113:;
                    F.l67 = ((uint64_t)0ULL);
                    {
                        memset(&F.l68, 0, sizeof F.l68);
                    }
                    {
                        {
                            uint8_t t950 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t951 = (uint8_t)(t950 == ((uint8_t)3ULL));
                            if (!t951) {
                                goto gm_lb119;
                            }
                            void * t952 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l69 = t952;
                            void * t953 = F.l69;
                            uint64_t t954 = GM_LD(uint64_t, (((uint8_t *)t953) + 8));
                            uint64_t t955 = (uint64_t)t954;
                            F.l67 = t955;
                            goto gm_lb118;
                        }
gm_lb119:;
                        {
                            uint8_t t956 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t957 = (uint8_t)(t956 == ((uint8_t)5ULL));
                            if (!t957) {
                                goto gm_lb120;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            uint64_t t958 = GM_LD(uint64_t, (((uint8_t *)&F.l70) + 24));
                            F.l67 = t958;
                            {
                                gm_tkaapcii86udk t959 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l70));
                                GM_ST(uint8_t, (uint8_t *)&F.l68 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l68 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l68 + 28, 0);
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&F.l68), t959);
                                ((uint8_t *)&F.l68)[24] = 1;
                            }
                            goto gm_lb118;
                        }
gm_lb120:;
                        {
                            void * t960 = F.l0;
                            gm_tl874t2atnlh3 t961 = F.l5;
                            gm_b16_8 t962;
                            GM_ST(void *, (uint8_t *)&t962, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t962 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t963;
                            gm_f_unsupported_2seq49l((void *)&t963, t960, GM_CONV(gm_cseahvg8v7p0vs, t961), t962);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t963);
                            goto gm_fdone;
                        }
gm_lb121:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 187, 13);
                    }
gm_lb118:;
                    {
                        {
                            uint8_t t964 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t965 = (uint8_t)(t964 == ((uint8_t)39ULL));
                            if (!t965) {
                                goto gm_lb123;
                            }
                            F.l72 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            goto gm_lb122;
                        }
gm_lb123:;
                        {
                            uint8_t t966 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t967 = (uint8_t)(t966 == ((uint8_t)40ULL));
                            if (!t967) {
                                goto gm_lb124;
                            }
                            uint64_t t968 = F.l67;
                            __int128 t969 = (__int128)t968;
                            __int128 r970; bool o971 = __builtin_sub_overflow(t969, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r970);
                            if (o971) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 197, 26);
                            __int128 t972 = r970;
                            F.l72 = t972;
                            goto gm_lb122;
                        }
gm_lb124:;
                        {
                            {
                                {
                                    void * t973 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t974 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t974)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t974, gm_srcicq0s9qknrke, 199, 34);
                                    uint8_t t975 = GM_LD(uint8_t, ((((uint8_t *)t973) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                    uint8_t t976 = (uint8_t)(t975 == ((uint8_t)0ULL));
                                    if (!t976) {
                                        goto gm_lb127;
                                    }
                                    unsigned __int128 t977 = GM_LD(unsigned __int128, ((((uint8_t *)t973) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                    F.l71 = t977;
                                    void * t978 = F.l0;
                                    unsigned __int128 t979 = F.l71;
                                    void * t980 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t981 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t981)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t981, gm_srcicq0s9qknrke, 200, 39);
                                    gm_t88rcucg1b7uk t982 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t980) + (uintptr_t)((uint64_t)1ULL) * 88));
                                    __int128 t983 = gm_f_int_value_6hmh8tj(t978, t979, GM_CONV(gm_csguankko4lmhd, t982));
                                    F.l177 = t983;
                                    goto gm_lb126;
                                }
gm_lb127:;
                                {
                                    void * t984 = F.l0;
                                    gm_tl874t2atnlh3 t985 = F.l5;
                                    gm_b16_8 t986;
                                    GM_ST(void *, (uint8_t *)&t986, (void *)(gm_sv7lsha1e0i8r));
                                    GM_ST(uintptr_t, (uint8_t *)&t986 + 8, (uintptr_t)(12));
                                    gm_t39uai1ajk3qv t987;
                                    gm_f_unsupported_2seq49l((void *)&t987, t984, GM_CONV(gm_cseahvg8v7p0vs, t985), t986);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t987);
                                    goto gm_fdone;
                                }
                                F.l177 = ((__int128)0);
                            }
gm_lb126:;
                            __int128 t988 = F.l177;
                            F.l72 = t988;
                            goto gm_lb122;
                        }
gm_lb125:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 195, 23);
                    }
gm_lb122:;
                    __int128 t989 = F.l72;
                    uint8_t t990 = (t989 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t990) {
                        F.l178 = ((uint8_t)1);
                    } else {
                        __int128 t991 = F.l72;
                        uint64_t t992 = F.l67;
                        __int128 t993 = (__int128)t992;
                        uint8_t t994 = (t991 >= t993);
                        F.l178 = t994;
                    }
                    uint8_t t995 = F.l178;
                    if (t995) {
                        gm_t6evimt84lndq t996;
                        memset(&t996, 0, sizeof t996);
                        GM_ST(uint8_t, ((uint8_t *)&t996 + 0), ((uint8_t)6ULL));
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t996);
                        goto gm_fdone;
                    }
                    __int128 t997 = F.l72;
                    uint64_t t998 = (uint64_t)t997;
                    F.l73 = t998;
                    gm_t15hmfia7l7vj t999 = F.l1;
                    uint8_t t1000 = GM_LD(uint8_t, (((uint8_t *)&t999) + 0));
                    uint8_t t1001 = (uint8_t)((t1000 == ((uint8_t)38ULL)));
                    gm_t15hmfia7l7vj t1002;
                    GM_ST(uint8_t, (uint8_t *)&t1002 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1002 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1002 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1002 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1002 + 0), ((uint8_t)38ULL));
                    if (t1001) {
                        {
                            {
                                uint8_t t1003 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                                if (!t1003) {
                                    goto gm_lb129;
                                }
                                {
                                    memmove(((uint8_t *)&F.l74), ((uint8_t *)&F.l68), 24);
                                }
                                {
                                    uint64_t t1004 = F.l73;
                                    gm_tkaapcii86udk t1005;
                                    gm_f_offset_nkn711s((void *)&t1005, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l74)), t1004);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1006;
                                    GM_ST(uint8_t, (uint8_t *)&t1006 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1006 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1006 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1006 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1006 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1006 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1006 + 16), t1005);
                                    void * t1007 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1006, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmuvj46cmf)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1008;
                                    memset(&t1008, 0, sizeof t1008);
                                    GM_ST(uint8_t, ((uint8_t *)&t1008 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t1008 + 16), t1007);
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1008);
                                    goto gm_fdone;
                                }
                            }
gm_lb129:;
                        }
gm_lb128:;
                        {
                            void * t1009 = F.l0;
                            void * t1010 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t1011 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1011)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1011, gm_srcicq0s9qknrke, 207, 36);
                            void * t1012 = (void *)(((uint8_t *)t1010) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_place_9889dgp((void *)&F.l179, (void *)NULL, cx, NULL, t1009, t1012);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t1013 = (uint8_t)!((((uint8_t *)&F.l179))[0] != 0);
                        if (t1013) {
                        } else {
                            gm_t39uai1ajk3qv t1014 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l179) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1014);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l75), (((uint8_t *)&F.l179) + 16), 24);
                        }
                        {
                            void * t1015 = GM_LD(void *, ((uint8_t *)&F.l75));
                            gm_b16_8 t1016 = GM_LD(gm_b16_8, (((uint8_t *)&F.l75) + 8));
                            uint64_t t1017 = F.l73;
                            gm_b16_8 t1018 = gm_f_append_sajo2rq((void *)NULL, cx, NULL, t1016, t1017);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkaapcii86udk t1019;
                            GM_ST(void *, ((uint8_t *)&t1019 + 0), t1015);
                            GM_ST(gm_b16_8, ((uint8_t *)&t1019 + 8), t1018);
                            gm_t6evimt84lndq t1020;
                            GM_ST(uint8_t, (uint8_t *)&t1020 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1020 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1020 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1020 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1020 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1020 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1020 + 16), t1019);
                            void * t1021 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1020, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kptpc7q7hc4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t1022;
                            memset(&t1022, 0, sizeof t1022);
                            GM_ST(uint8_t, ((uint8_t *)&t1022 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t1022 + 16), t1021);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1022);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t1023 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                            if (!t1023) {
                                goto gm_lb131;
                            }
                            {
                                memmove(((uint8_t *)&F.l76), ((uint8_t *)&F.l68), 24);
                            }
                            {
                                void * t1024 = F.l0;
                                uint64_t t1025 = F.l73;
                                gm_tkaapcii86udk t1026;
                                gm_f_offset_nkn711s((void *)&t1026, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l76)), t1025);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_load_nf7o5kl((void *)&F.l78, t1024, &t1026);
                            }
                            goto gm_lb130;
                        }
gm_lb131:;
                        {
                            {
                                uint8_t t1027 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t1028 = (uint8_t)(t1027 == ((uint8_t)3ULL));
                                if (!t1028) {
                                    goto gm_lb133;
                                }
                                void * t1029 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                                F.l77 = t1029;
                                void * t1030 = F.l77;
                                void * t1031 = GM_LD(void *, ((uint8_t *)t1030));
                                uint64_t t1032 = GM_LD(uint64_t, (((uint8_t *)t1030) + 8));
                                uint64_t t1033 = F.l73;
                                uint64_t t1034 = (uint64_t)t1033;
                                if ((uintptr_t)t1034 >= (uintptr_t)(t1032)) gm_trap_index((uintptr_t)t1034, t1032, gm_srcicq0s9qknrke, 212, 17);
                                memmove(((uint8_t *)&F.l180), (((uint8_t *)t1031) + (uintptr_t)t1034 * 48), 48);
                                goto gm_lb132;
                            }
gm_lb133:;
                            {
                                void * t1035 = F.l0;
                                gm_tl874t2atnlh3 t1036 = F.l5;
                                gm_b16_8 t1037;
                                GM_ST(void *, (uint8_t *)&t1037, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1037 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1038;
                                gm_f_unsupported_2seq49l((void *)&t1038, t1035, GM_CONV(gm_cseahvg8v7p0vs, t1036), t1037);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1038);
                                goto gm_fdone;
                            }
                            F.l180 = GM_ZERO(gm_t6evimt84lndq);
                        }
gm_lb132:;
                        memmove(((uint8_t *)&F.l78), ((uint8_t *)&F.l180), 48);
                    }
gm_lb130:;
                    {
                        gm_t6evimt84lndq t1039;
                        gm_f_copy_nk4jid6((void *)&t1039, (void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l78)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1040 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1039, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmh5kmlumn)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t1041;
                        memset(&t1041, 0, sizeof t1041);
                        GM_ST(uint8_t, ((uint8_t *)&t1041 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t1041 + 16), t1040);
                        memset(&F.l125, 0, sizeof F.l125);
                        ((uint8_t *)&F.l125)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t1041);
                    }
                    goto gm_lb7;
                }
gm_lb112:;
                {
                    uint8_t t1042 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1043 = (uint8_t)(t1042 == ((uint8_t)36ULL));
                    if (!t1043) {
                        goto gm_lb134;
                    }
                    {
                        gm_t6evimt84lndq t1044 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l125, 0, sizeof F.l125);
                        ((uint8_t *)&F.l125)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t1044);
                    }
                    goto gm_lb7;
                }
gm_lb134:;
                {
                    uint8_t t1045 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1046 = (uint8_t)(t1045 == ((uint8_t)86ULL));
                    if (!t1046) {
                        goto gm_lb135;
                    }
                    {
                        {
                            uint8_t t1047 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1048 = (uint8_t)(t1047 == ((uint8_t)5ULL));
                            if (!t1048) {
                                goto gm_lb137;
                            }
                            {
                                memmove(((uint8_t *)&F.l79), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t1049 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t1050 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1050)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1050, gm_srcicq0s9qknrke, 219, 25);
                                        uint8_t t1051 = GM_LD(uint8_t, ((((uint8_t *)t1049) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                        uint8_t t1052 = (uint8_t)(t1051 == ((uint8_t)5ULL));
                                        if (!t1052) {
                                            goto gm_lb139;
                                        }
                                        memmove(((uint8_t *)&F.l80), ((((uint8_t *)t1049) + (uintptr_t)((uint64_t)1ULL) * 48) + 16), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t1053;
                                        gm_f_list_0202sdh_2((void *)&t1053, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l81 = t1053;
                                    }
                                    F.l83 = ((uint64_t)0ULL);
                                    uint64_t t1054 = GM_LD(uint64_t, (((uint8_t *)&F.l80) + 24));
                                    F.l82 = t1054;
                                    {
                                        for (;;) {
                                            uint64_t t1056 = F.l83;
                                            uint64_t t1057 = F.l82;
                                            uint8_t t1058 = (t1056 < t1057);
                                            if (!t1058) {
                                                goto gm_lb140;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t1059 = F.l83;
                                                        F.l84 = t1059;
                                                        {
                                                            void * t1060 = (void *)((uint8_t *)&F.l81);
                                                            void * t1061 = F.l0;
                                                            uint64_t t1062 = F.l84;
                                                            gm_tkaapcii86udk t1063;
                                                            gm_f_offset_nkn711s((void *)&t1063, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l80)), t1062);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1055;
                                                            }
                                                            gm_t6evimt84lndq t1064;
                                                            gm_f_load_nf7o5kl((void *)&t1064, t1061, &t1063);
                                                            gm_t6evimt84lndq t1065;
                                                            gm_f_copy_nk4jid6((void *)&t1065, (void *)NULL, cx, NULL, &t1064);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1055;
                                                            }
                                                            gm_b0_1 t1066 = gm_f_push_0pgacsj_2((void *)NULL, cx, NULL, t1060, &t1065);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1055;
                                                            }
                                                        }
                                                        goto gm_lb143;
                                                    }
gm_lb144:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 222, 13);
                                                }
gm_lb143:;
                                            }
gm_lb142:;
                                            uint64_t t1067 = F.l83;
                                            uint64_t t1068 = (uint64_t)((uint64_t)t1067 + (uint64_t)((uint64_t)1ULL));
                                            F.l83 = t1068;
                                        }
                                    }
                                    goto gm_ls1069;
gm_ll1055:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb140; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb142; }
                                    }
                                    goto gm_lad;
gm_ls1069:;
gm_lb140:;
                                    gm_b16_8 t1070 = GM_LD(gm_b16_8, ((uint8_t *)&F.l81));
                                    gm_b16_8 t1071 = GM_LD(gm_b16_8, ((uint8_t *)&t1070));
                                    F.l85 = t1071;
                                    F.l86 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t1073 = F.l86;
                                            uint64_t t1074 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                            uint8_t t1075 = (t1073 < t1074);
                                            if (!t1075) {
                                                goto gm_lb145;
                                            }
                                            {
                                                {
                                                    uint64_t t1076 = F.l86;
                                                    void * t1077 = GM_LD(void *, ((uint8_t *)&F.l85));
                                                    uint64_t t1078 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                                    uint64_t t1079 = F.l86;
                                                    gm_t6evimt84lndq t1080 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t1077) + (uintptr_t)t1079 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&F.l183 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&F.l183 + 0), t1076);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l183 + 16), t1080);
                                                }
                                                {
                                                    {
                                                        uint64_t t1081 = GM_LD(uint64_t, ((uint8_t *)&F.l183));
                                                        F.l87 = t1081;
                                                        {
                                                            memmove(((uint8_t *)&F.l88), (((uint8_t *)&F.l183) + 16), 48);
                                                        }
                                                        {
                                                            void * t1082 = F.l0;
                                                            uint64_t t1083 = F.l87;
                                                            gm_tkaapcii86udk t1084 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l79));
                                                            uint64_t t1085 = (uint64_t)t1083;
                                                            gm_tkaapcii86udk t1086;
                                                            gm_f_offset_nkn711s((void *)&t1086, (void *)NULL, cx, NULL, &t1084, t1085);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1072;
                                                            }
                                                            gm_tl874t2atnlh3 t1087 = F.l5;
                                                            gm_t6evimt84lndq t1088 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l88));
                                                            gm_f_store_kejn5q1((void *)&F.l184, (void *)NULL, cx, NULL, t1082, &t1086, &t1088, t1087);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1072;
                                                            }
                                                        }
                                                        uint8_t t1089 = (uint8_t)!((((uint8_t *)&F.l184))[0] != 0);
                                                        if (t1089) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t1090 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l184) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1090);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb148;
                                                    }
gm_lb149:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 223, 13);
                                                }
gm_lb148:;
                                            }
gm_lb147:;
                                            uint64_t t1091 = F.l86;
                                            uint64_t t1092 = (uint64_t)((uint64_t)t1091 + (uint64_t)((uint64_t)1ULL));
                                            F.l86 = t1092;
                                        }
                                    }
                                    goto gm_ls1093;
gm_ll1072:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb145; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb147; }
                                    }
                                    goto gm_lad;
gm_ls1093:;
gm_lb145:;
                                    {
                                        gm_t6evimt84lndq t1094;
                                        gm_f_unit_value_evae6mr((void *)&t1094, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&F.l182, 0, sizeof F.l182);
                                        ((uint8_t *)&F.l182)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l182 + 16), t1094);
                                    }
                                    goto gm_lb138;
                                }
gm_lb139:;
                                {
                                    void * t1095 = F.l0;
                                    gm_tl874t2atnlh3 t1096 = F.l5;
                                    gm_b16_8 t1097;
                                    GM_ST(void *, (uint8_t *)&t1097, (void *)(gm_su1oqg46rlg2d));
                                    GM_ST(uintptr_t, (uint8_t *)&t1097 + 8, (uintptr_t)(9));
                                    gm_t39uai1ajk3qv t1098;
                                    gm_f_unsupported_2seq49l((void *)&t1098, t1095, GM_CONV(gm_cseahvg8v7p0vs, t1096), t1097);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1098);
                                    goto gm_fdone;
                                }
                                F.l182 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb138:;
                            {
                                memmove(((uint8_t *)&F.l181), ((uint8_t *)&F.l182), 112);
                            }
                            goto gm_lb136;
                        }
gm_lb137:;
                        {
                            void * t1099 = F.l0;
                            gm_tl874t2atnlh3 t1100 = F.l5;
                            gm_b16_8 t1101;
                            GM_ST(void *, (uint8_t *)&t1101, (void *)(gm_su1oqg46rlg2d));
                            GM_ST(uintptr_t, (uint8_t *)&t1101 + 8, (uintptr_t)(9));
                            gm_t39uai1ajk3qv t1102;
                            gm_f_unsupported_2seq49l((void *)&t1102, t1099, GM_CONV(gm_cseahvg8v7p0vs, t1100), t1101);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1102);
                            goto gm_fdone;
                        }
                        F.l181 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb136:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l181), 112);
                    goto gm_lb7;
                }
gm_lb135:;
                {
                    uint8_t t1103 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1104 = (uint8_t)(t1103 == ((uint8_t)9ULL));
                    if (!t1104) {
                        goto gm_lb150;
                    }
                    {
                        gm_t6evimt84lndq t1105 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l125, 0, sizeof F.l125);
                        ((uint8_t *)&F.l125)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t1105);
                    }
                    goto gm_lb7;
                }
gm_lb150:;
                {
                    uint8_t t1106 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1107 = (uint8_t)(t1106 == ((uint8_t)10ULL));
                    if (!t1107) {
                        goto gm_lb151;
                    }
                    {
                        void * t1108 = F.l0;
                        gm_tl874t2atnlh3 t1109 = F.l5;
                        gm_b16_8 t1110;
                        GM_ST(void *, (uint8_t *)&t1110, (void *)(gm_s3hk0qho201np));
                        GM_ST(uintptr_t, (uint8_t *)&t1110 + 8, (uintptr_t)(109));
                        gm_t39uai1ajk3qv t1111;
                        gm_f_no_address_pa23074((void *)&t1111, (void *)NULL, cx, NULL, t1108, t1109, t1110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&F.l125 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l125 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l125 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l125 + 8, 0);
                        ((uint8_t *)&F.l125)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l125 + 16), t1111);
                    }
                    goto gm_lb7;
                }
gm_lb151:;
                {
                    uint8_t t1112 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1113 = (uint8_t)(t1112 == ((uint8_t)14ULL));
                    if (!t1113) {
                        goto gm_lb152;
                    }
                    {
                        {
                            uint8_t t1114 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1115 = (uint8_t)(t1114 == ((uint8_t)0ULL));
                            if (!t1115) {
                                goto gm_lb154;
                            }
                            unsigned __int128 t1116 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                            F.l89 = t1116;
                            unsigned __int128 t1117 = F.l89;
                            uint8_t t1118 = ((t1117 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                            if (t1118) {
                                gm_t6evimt84lndq t1119;
                                memset(&t1119, 0, sizeof t1119);
                                GM_ST(uint8_t, ((uint8_t *)&t1119 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1119);
                                goto gm_fdone;
                            }
                            {
                                gm_trqfvmjtt4sij t1120;
                                gm_f_list_kl0t9m0((void *)&t1120, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l90 = t1120;
                            }
                            void * t1121 = (void *)((uint8_t *)&F.l90);
                            gm_b0_1 t1122 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t1121, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_t6evimt84lndq t1123;
                                gm_f_unit_value_evae6mr((void *)&t1123, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tjoi8o798ne9k t1124;
                                GM_ST(uint8_t, (uint8_t *)&t1124 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1124 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1124 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1124 + 56, 0);
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t1124 + 0), t1123);
                                GM_ST(uint8_t, ((uint8_t *)&t1124 + 48), ((uint8_t)1));
                                void * t1125 = gm_f_new_15vqrvd((void *)NULL, cx, NULL, &t1124, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0sf3pni3nd)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l90));
                                gm_b16_8 t1127 = GM_LD(gm_b16_8, ((uint8_t *)&t1126));
                                gm_tkaapcii86udk t1128;
                                GM_ST(void *, ((uint8_t *)&t1128 + 0), t1125);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1128 + 8), t1127);
                                gm_t6evimt84lndq t1129;
                                GM_ST(uint8_t, (uint8_t *)&t1129 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1129 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1129 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1129 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1129 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1129 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1129 + 16), t1128);
                                void * t1130 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1129, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kno6is0hluv)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t1131;
                                memset(&t1131, 0, sizeof t1131);
                                GM_ST(uint8_t, ((uint8_t *)&t1131 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t1131 + 16), t1130);
                                memset(&F.l185, 0, sizeof F.l185);
                                ((uint8_t *)&F.l185)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l185 + 16), t1131);
                            }
                            goto gm_lb153;
                        }
gm_lb154:;
                        {
                            void * t1132 = F.l0;
                            gm_tl874t2atnlh3 t1133 = F.l5;
                            gm_b16_8 t1134;
                            GM_ST(void *, (uint8_t *)&t1134, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1134 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1135;
                            gm_f_unsupported_2seq49l((void *)&t1135, t1132, GM_CONV(gm_cseahvg8v7p0vs, t1133), t1134);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1135);
                            goto gm_fdone;
                        }
                        F.l185 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb153:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l185), 112);
                    goto gm_lb7;
                }
gm_lb152:;
                {
                    uint8_t t1136 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1137 = (uint8_t)(t1136 == ((uint8_t)8ULL));
                    if (!t1137) {
                        goto gm_lb155;
                    }
                    {
                        void * t1138 = F.l0;
                        gm_t88rcucg1b7uk t1139 = F.l11;
                        void * t1140 = F.l3;
                        gm_t88rcucg1b7uk t1141 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1140));
                        gm_tl874t2atnlh3 t1142 = F.l5;
                        gm_t6evimt84lndq t1143 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        gm_f_reinterpret_jmr6jts((void *)&F.l125, (void *)NULL, cx, NULL, t1138, &t1143, t1139, t1141, t1142);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb7;
                }
gm_lb155:;
                {
                    uint8_t t1144 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1145 = (uint8_t)(t1144 == ((uint8_t)27ULL));
                    if (!t1145) {
                        goto gm_lb156;
                    }
                    {
                        {
                            uint8_t t1146 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1147 = (uint8_t)(t1146 == ((uint8_t)1ULL));
                            if (!t1147) {
                                goto gm_lb158;
                            }
                            double t1148 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l91 = t1148;
                            {
                                void * t1149 = F.l0;
                                double t1150 = F.l91;
                                double t1151 = (double)(__builtin_sqrt(t1150));
                                void * t1152 = F.l3;
                                gm_t88rcucg1b7uk t1153 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1152));
                                gm_f_round_float_saju9fu((void *)&F.l187, t1149, t1151, GM_CONV(gm_csguankko4lmhd, t1153));
                            }
                            uint8_t t1154 = (uint8_t)!((((uint8_t *)&F.l187))[0] != 0);
                            if (t1154) {
                            } else {
                                gm_t39uai1ajk3qv t1155 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l187) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1155);
                                goto gm_fdone;
                            }
                            {
                                double t1156 = GM_LD(double, (((uint8_t *)&F.l187) + 16));
                                gm_t6evimt84lndq t1157;
                                memset(&t1157, 0, sizeof t1157);
                                GM_ST(uint8_t, ((uint8_t *)&t1157 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t1157 + 16), t1156);
                                memset(&F.l186, 0, sizeof F.l186);
                                ((uint8_t *)&F.l186)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l186 + 16), t1157);
                            }
                            goto gm_lb157;
                        }
gm_lb158:;
                        {
                            void * t1158 = F.l0;
                            gm_tl874t2atnlh3 t1159 = F.l5;
                            gm_b16_8 t1160;
                            GM_ST(void *, (uint8_t *)&t1160, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1160 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1161;
                            gm_f_unsupported_2seq49l((void *)&t1161, t1158, GM_CONV(gm_cseahvg8v7p0vs, t1159), t1160);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1161);
                            goto gm_fdone;
                        }
                        F.l186 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb157:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l186), 112);
                    goto gm_lb7;
                }
gm_lb156:;
                {
                    {
                        {
                            {
                                uint8_t t1162 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1163 = (uint8_t)(t1162 == ((uint8_t)29ULL));
                                if (!t1163) {
                                    goto gm_lb161;
                                }
                                goto gm_lb160;
                            }
gm_lb161:;
                            {
                                uint8_t t1164 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1165 = (uint8_t)(t1164 == ((uint8_t)30ULL));
                                if (!t1165) {
                                    goto gm_lb162;
                                }
                                goto gm_lb160;
                            }
gm_lb162:;
                            {
                                uint8_t t1166 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1167 = (uint8_t)(t1166 == ((uint8_t)31ULL));
                                if (!t1167) {
                                    goto gm_lb163;
                                }
                                goto gm_lb160;
                            }
gm_lb163:;
                            {
                                uint8_t t1168 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1169 = (uint8_t)(t1168 == ((uint8_t)32ULL));
                                if (!t1169) {
                                    goto gm_lb164;
                                }
                                goto gm_lb160;
                            }
gm_lb164:;
                            {
                                uint8_t t1170 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1171 = (uint8_t)(t1170 == ((uint8_t)35ULL));
                                if (!t1171) {
                                    goto gm_lb165;
                                }
                                goto gm_lb160;
                            }
gm_lb165:;
                            {
                                uint8_t t1172 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1173 = (uint8_t)(t1172 == ((uint8_t)33ULL));
                                if (!t1173) {
                                    goto gm_lb166;
                                }
                                goto gm_lb160;
                            }
gm_lb166:;
                            {
                                uint8_t t1174 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1175 = (uint8_t)(t1174 == ((uint8_t)34ULL));
                                if (!t1175) {
                                    goto gm_lb167;
                                }
                                goto gm_lb160;
                            }
gm_lb167:;
                            goto gm_lb159;
                        }
gm_lb160:;
                        {
                            {
                                {
                                    {
                                        uint8_t t1176 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                        uint8_t t1177 = (uint8_t)(t1176 == ((uint8_t)0ULL));
                                        if (!t1177) {
                                            goto gm_lb169;
                                        }
                                        unsigned __int128 t1178 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                                        F.l92 = t1178;
                                        void * t1179 = F.l0;
                                        gm_t88rcucg1b7uk t1180 = F.l11;
                                        gm_ttovhfee8mf28 t1181 = gm_f_int_info_2r9qb5n(t1179, GM_CONV(gm_csguankko4lmhd, t1180));
                                        F.l93 = t1181;
                                        uint32_t t1182 = GM_LD(uint32_t, (((uint8_t *)&F.l93) + 4));
                                        F.l94 = t1182;
                                        unsigned __int128 t1183 = F.l92;
                                        uint32_t t1184 = F.l94;
                                        unsigned __int128 t1185 = gm_f_mask_gbhl4hp(t1184);
                                        unsigned __int128 t1186 = (unsigned __int128)(t1183 & t1185);
                                        F.l95 = t1186;
                                        gm_closure t1187 = ((gm_closure){(void *)gm_f_bit_4j6pkur, (void *)&F.h, cx});
                                        F.l96 = t1187;
                                        F.l97 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                        {
                                            {
                                                {
                                                    uint8_t t1188 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1189 = (uint8_t)(t1188 == ((uint8_t)29ULL));
                                                    if (!t1189) {
                                                        goto gm_lb171;
                                                    }
                                                    F.l98 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1191 = F.l98;
                                                            uint32_t t1192 = F.l94;
                                                            uint8_t t1193 = (t1191 < t1192);
                                                            if (!t1193) {
                                                                goto gm_lb172;
                                                            }
                                                            gm_closure t1194 = F.l96;
                                                            uint32_t t1195 = F.l94;
                                                            uint32_t x1198 = t1195;
                                                            uint32_t r1196 = (uint32_t)(x1198 - ((uint32_t)1ULL)); bool o1197 = r1196 > x1198;
                                                            if (o1197) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 253, 45);
                                                            uint32_t t1199 = r1196;
                                                            uint32_t t1200 = F.l98;
                                                            uint32_t x1203 = t1199;
                                                            uint32_t r1201 = (uint32_t)(x1203 - t1200); bool o1202 = r1201 > x1203;
                                                            if (o1202) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 253, 45);
                                                            uint32_t t1204 = r1201;
                                                            gm_closure t1205 = t1194;
                                                            gm_node *ccx1206 = t1205.cx;
                                                            void * t1207 = t1205.code;
                                                            uint8_t t1208;
                                                            if (GM_PTR_TAGGED(t1207)) {
                                                                t1208 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1207))(t1204);
                                                            } else {
                                                                t1208 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1207)(t1205.env, ccx1206, NULL, t1204);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1190;
                                                            }
                                                            uint8_t t1209 = (uint8_t)!t1208;
                                                            if (!t1209) {
                                                                goto gm_lb172;
                                                            }
                                                            {
                                                                uint32_t t1210 = F.l98;
                                                                uint32_t r1211; bool o1212 = __builtin_add_overflow(t1210, ((uint32_t)1ULL), &r1211);
                                                                if (o1212) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 253, 58);
                                                                uint32_t t1213 = r1211;
                                                                F.l98 = t1213;
                                                            }
gm_lb174:;
                                                        }
                                                    }
                                                    goto gm_ls1214;
gm_ll1190:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb172; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb174; }
                                                    }
                                                    goto gm_lad;
gm_ls1214:;
gm_lb172:;
                                                    {
                                                        uint32_t t1215 = F.l98;
                                                        unsigned __int128 t1216 = (unsigned __int128)t1215;
                                                        gm_t6evimt84lndq t1217;
                                                        GM_ST(uint8_t, (uint8_t *)&t1217 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1217 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1217 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1217 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1217 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1217 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1217 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1217 + 16), t1216);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1217);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb171:;
                                                {
                                                    uint8_t t1218 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1219 = (uint8_t)(t1218 == ((uint8_t)30ULL));
                                                    if (!t1219) {
                                                        goto gm_lb175;
                                                    }
                                                    F.l99 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1221 = F.l99;
                                                            uint32_t t1222 = F.l94;
                                                            uint8_t t1223 = (t1221 < t1222);
                                                            if (!t1223) {
                                                                goto gm_lb176;
                                                            }
                                                            gm_closure t1224 = F.l96;
                                                            uint32_t t1225 = F.l99;
                                                            gm_closure t1226 = t1224;
                                                            gm_node *ccx1227 = t1226.cx;
                                                            void * t1228 = t1226.code;
                                                            uint8_t t1229;
                                                            if (GM_PTR_TAGGED(t1228)) {
                                                                t1229 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1228))(t1225);
                                                            } else {
                                                                t1229 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1228)(t1226.env, ccx1227, NULL, t1225);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1220;
                                                            }
                                                            uint8_t t1230 = (uint8_t)!t1229;
                                                            if (!t1230) {
                                                                goto gm_lb176;
                                                            }
                                                            {
                                                                uint32_t t1231 = F.l99;
                                                                uint32_t r1232; bool o1233 = __builtin_add_overflow(t1231, ((uint32_t)1ULL), &r1232);
                                                                if (o1233) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 258, 50);
                                                                uint32_t t1234 = r1232;
                                                                F.l99 = t1234;
                                                            }
gm_lb178:;
                                                        }
                                                    }
                                                    goto gm_ls1235;
gm_ll1220:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb176; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb178; }
                                                    }
                                                    goto gm_lad;
gm_ls1235:;
gm_lb176:;
                                                    {
                                                        uint32_t t1236 = F.l99;
                                                        unsigned __int128 t1237 = (unsigned __int128)t1236;
                                                        gm_t6evimt84lndq t1238;
                                                        GM_ST(uint8_t, (uint8_t *)&t1238 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1238 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1238 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1238 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1238 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1238 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1238 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1238 + 16), t1237);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1238);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb175:;
                                                {
                                                    uint8_t t1239 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1240 = (uint8_t)(t1239 == ((uint8_t)31ULL));
                                                    if (!t1240) {
                                                        goto gm_lb179;
                                                    }
                                                    F.l100 = ((uint32_t)0ULL);
                                                    F.l102 = ((uint32_t)0ULL);
                                                    uint32_t t1241 = F.l94;
                                                    F.l101 = t1241;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1243 = F.l102;
                                                            uint32_t t1244 = F.l101;
                                                            uint8_t t1245 = (t1243 < t1244);
                                                            if (!t1245) {
                                                                goto gm_lb180;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1246 = F.l102;
                                                                        F.l103 = t1246;
                                                                        gm_closure t1247 = F.l96;
                                                                        uint32_t t1248 = F.l103;
                                                                        gm_closure t1249 = t1247;
                                                                        gm_node *ccx1250 = t1249.cx;
                                                                        void * t1251 = t1249.code;
                                                                        uint8_t t1252;
                                                                        if (GM_PTR_TAGGED(t1251)) {
                                                                            t1252 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1251))(t1248);
                                                                        } else {
                                                                            t1252 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1251)(t1249.env, ccx1250, NULL, t1248);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1242;
                                                                        }
                                                                        if (t1252) {
                                                                            uint32_t t1253 = F.l100;
                                                                            uint32_t r1254; bool o1255 = __builtin_add_overflow(t1253, ((uint32_t)1ULL), &r1254);
                                                                            if (o1255) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 264, 37);
                                                                            uint32_t t1256 = r1254;
                                                                            F.l100 = t1256;
                                                                        }
                                                                        goto gm_lb183;
                                                                    }
gm_lb184:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 263, 21);
                                                                }
gm_lb183:;
                                                            }
gm_lb182:;
                                                            uint32_t t1257 = F.l102;
                                                            uint32_t t1258 = (uint32_t)((uint32_t)t1257 + (uint32_t)((uint32_t)1ULL));
                                                            F.l102 = t1258;
                                                        }
                                                    }
                                                    goto gm_ls1259;
gm_ll1242:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb180; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb182; }
                                                    }
                                                    goto gm_lad;
gm_ls1259:;
gm_lb180:;
                                                    {
                                                        uint32_t t1260 = F.l100;
                                                        unsigned __int128 t1261 = (unsigned __int128)t1260;
                                                        gm_t6evimt84lndq t1262;
                                                        GM_ST(uint8_t, (uint8_t *)&t1262 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1262 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1262 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1262 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1262 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1262 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1262 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1262 + 16), t1261);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1262);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb179:;
                                                {
                                                    uint8_t t1263 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1264 = (uint8_t)(t1263 == ((uint8_t)32ULL));
                                                    if (!t1264) {
                                                        goto gm_lb185;
                                                    }
                                                    uint32_t t1265 = F.l94;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 269, 24);
                                                    uint32_t t1266 = (uint32_t)(t1265 % ((uint32_t)8ULL));
                                                    uint8_t t1267 = (!(t1266 == ((uint32_t)0ULL)));
                                                    if (t1267) {
                                                        void * t1268 = F.l0;
                                                        gm_tl874t2atnlh3 t1269 = F.l5;
                                                        uint32_t t1270 = F.l94;
                                                        gm_t88rcucg1b7uk t1271;
                                                        GM_ST(uint32_t, ((uint8_t *)&t1271 + 0), t1270);
                                                        gm_b16_8 t1272 = gm_f_format_ven7kt5((void *)NULL, cx, NULL, t1271);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t1273 = GM_LD(gm_b16_8, ((uint8_t *)&t1272));
                                                        gm_t39uai1ajk3qv t1274;
                                                        gm_f_trap_jftbss6((void *)&t1274, (void *)NULL, cx, NULL, t1268, t1269, t1273);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1274);
                                                        goto gm_fdone;
                                                    }
                                                    F.l105 = ((uint32_t)0ULL);
                                                    uint32_t t1275 = F.l94;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 270, 33);
                                                    uint32_t t1276 = (uint32_t)(t1275 / ((uint32_t)8ULL));
                                                    F.l104 = t1276;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1278 = F.l105;
                                                            uint32_t t1279 = F.l104;
                                                            uint8_t t1280 = (t1278 < t1279);
                                                            if (!t1280) {
                                                                goto gm_lb186;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1281 = F.l105;
                                                                        F.l106 = t1281;
                                                                        unsigned __int128 t1282 = F.l97;
                                                                        unsigned __int128 t1283 = F.l95;
                                                                        uint32_t t1284 = F.l106;
                                                                        uint32_t r1285; bool o1286 = __builtin_mul_overflow(t1284, ((uint32_t)8ULL), &r1285);
                                                                        if (o1286) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 270, 58);
                                                                        uint32_t t1287 = r1285;
                                                                        unsigned __int128 t1288 = (unsigned __int128)t1287;
                                                                        unsigned __int128 n1289 = (unsigned __int128)t1288;
                                                                        if (n1289 >= 128) gm_trap_shift((uint64_t)n1289, "u128", gm_srcicq0s9qknrke, 270, 48);
                                                                        unsigned __int128 t1290 = (unsigned __int128)(t1283 >> (int)n1289);
                                                                        unsigned __int128 t1291 = (unsigned __int128)(t1290 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 255ULL)));
                                                                        uint32_t t1292 = F.l94;
                                                                        if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 270, 83);
                                                                        uint32_t t1293 = (uint32_t)(t1292 / ((uint32_t)8ULL));
                                                                        uint32_t x1296 = t1293;
                                                                        uint32_t r1294 = (uint32_t)(x1296 - ((uint32_t)1ULL)); bool o1295 = r1294 > x1296;
                                                                        if (o1295) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 270, 83);
                                                                        uint32_t t1297 = r1294;
                                                                        uint32_t t1298 = F.l106;
                                                                        uint32_t x1301 = t1297;
                                                                        uint32_t r1299 = (uint32_t)(x1301 - t1298); bool o1300 = r1299 > x1301;
                                                                        if (o1300) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 270, 83);
                                                                        uint32_t t1302 = r1299;
                                                                        uint32_t r1303; bool o1304 = __builtin_mul_overflow(t1302, ((uint32_t)8ULL), &r1303);
                                                                        if (o1304) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 270, 82);
                                                                        uint32_t t1305 = r1303;
                                                                        unsigned __int128 t1306 = (unsigned __int128)t1305;
                                                                        unsigned __int128 n1307 = (unsigned __int128)t1306;
                                                                        if (n1307 >= 128) gm_trap_shift((uint64_t)n1307, "u128", gm_srcicq0s9qknrke, 270, 46);
                                                                        unsigned __int128 r1308 = (unsigned __int128)((unsigned __int128)t1291 << (int)n1307);
                                                                        bool o1309 = (unsigned __int128)(r1308 >> (int)n1307) != t1291;
                                                                        if (o1309) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 270, 46);
                                                                        unsigned __int128 t1310 = r1308;
                                                                        unsigned __int128 t1311 = (unsigned __int128)(t1282 | t1310);
                                                                        F.l97 = t1311;
                                                                        goto gm_lb189;
                                                                    }
gm_lb190:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 270, 21);
                                                                }
gm_lb189:;
                                                            }
gm_lb188:;
                                                            uint32_t t1312 = F.l105;
                                                            uint32_t t1313 = (uint32_t)((uint32_t)t1312 + (uint32_t)((uint32_t)1ULL));
                                                            F.l105 = t1313;
                                                        }
                                                    }
gm_lb186:;
                                                    goto gm_lb170;
                                                }
gm_lb185:;
                                                {
                                                    uint8_t t1314 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1315 = (uint8_t)(t1314 == ((uint8_t)35ULL));
                                                    if (!t1315) {
                                                        goto gm_lb191;
                                                    }
                                                    F.l108 = ((uint32_t)0ULL);
                                                    uint32_t t1316 = F.l94;
                                                    F.l107 = t1316;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1318 = F.l108;
                                                            uint32_t t1319 = F.l107;
                                                            uint8_t t1320 = (t1318 < t1319);
                                                            if (!t1320) {
                                                                goto gm_lb192;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1321 = F.l108;
                                                                        F.l109 = t1321;
                                                                        gm_closure t1322 = F.l96;
                                                                        uint32_t t1323 = F.l109;
                                                                        gm_closure t1324 = t1322;
                                                                        gm_node *ccx1325 = t1324.cx;
                                                                        void * t1326 = t1324.code;
                                                                        uint8_t t1327;
                                                                        if (GM_PTR_TAGGED(t1326)) {
                                                                            t1327 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1326))(t1323);
                                                                        } else {
                                                                            t1327 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1326)(t1324.env, ccx1325, NULL, t1323);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1317;
                                                                        }
                                                                        if (t1327) {
                                                                            unsigned __int128 t1328 = F.l97;
                                                                            uint32_t t1329 = F.l94;
                                                                            uint32_t x1332 = t1329;
                                                                            uint32_t r1330 = (uint32_t)(x1332 - ((uint32_t)1ULL)); bool o1331 = r1330 > x1332;
                                                                            if (o1331) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 273, 54);
                                                                            uint32_t t1333 = r1330;
                                                                            uint32_t t1334 = F.l109;
                                                                            uint32_t x1337 = t1333;
                                                                            uint32_t r1335 = (uint32_t)(x1337 - t1334); bool o1336 = r1335 > x1337;
                                                                            if (o1336) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 273, 54);
                                                                            uint32_t t1338 = r1335;
                                                                            unsigned __int128 t1339 = (unsigned __int128)t1338;
                                                                            unsigned __int128 n1340 = (unsigned __int128)t1339;
                                                                            if (n1340 >= 128) gm_trap_shift((uint64_t)n1340, "u128", gm_srcicq0s9qknrke, 273, 38);
                                                                            unsigned __int128 r1341 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1340);
                                                                            bool o1342 = (unsigned __int128)(r1341 >> (int)n1340) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                            if (o1342) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 273, 38);
                                                                            unsigned __int128 t1343 = r1341;
                                                                            unsigned __int128 t1344 = (unsigned __int128)(t1328 | t1343);
                                                                            F.l97 = t1344;
                                                                        }
                                                                        goto gm_lb195;
                                                                    }
gm_lb196:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 272, 32);
                                                                }
gm_lb195:;
                                                            }
gm_lb194:;
                                                            uint32_t t1345 = F.l108;
                                                            uint32_t t1346 = (uint32_t)((uint32_t)t1345 + (uint32_t)((uint32_t)1ULL));
                                                            F.l108 = t1346;
                                                        }
                                                    }
                                                    goto gm_ls1347;
gm_ll1317:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb192; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb194; }
                                                    }
                                                    goto gm_lad;
gm_ls1347:;
gm_lb192:;
                                                    goto gm_lb170;
                                                }
gm_lb191:;
                                                {
                                                    {
                                                        {
                                                            void * t1348 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                            uint64_t t1349 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1349)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1349, gm_srcicq0s9qknrke, 276, 41);
                                                            uint8_t t1350 = GM_LD(uint8_t, ((((uint8_t *)t1348) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                                            uint8_t t1351 = (uint8_t)(t1350 == ((uint8_t)0ULL));
                                                            if (!t1351) {
                                                                goto gm_lb199;
                                                            }
                                                            unsigned __int128 t1352 = GM_LD(unsigned __int128, ((((uint8_t *)t1348) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                                            F.l110 = t1352;
                                                            {
                                                                void * t1353 = F.l0;
                                                                unsigned __int128 t1354 = F.l110;
                                                                void * t1355 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t1356 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1356)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1356, gm_srcicq0s9qknrke, 277, 53);
                                                                gm_t88rcucg1b7uk t1357 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1355) + (uintptr_t)((uint64_t)1ULL) * 88));
                                                                gm_f_big_of_1cq0qao((void *)&F.l111, (void *)NULL, cx, NULL, t1353, t1354, t1357);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            F.l112 = ((uint32_t)0ULL);
                                                            {
                                                                uint8_t t1358 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l111)));
                                                                uint8_t t1359 = (uint8_t)!t1358;
                                                                if (t1359) {
                                                                    {
                                                                        uint32_t t1360 = F.l94;
                                                                        uint64_t t1361 = (uint64_t)t1360;
                                                                        gm_tbil905j7kv47 t1362 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l111));
                                                                        gm_tbil905j7kv47 t1363;
                                                                        gm_f_from_u64_ud13q5v((void *)&t1363, (void *)NULL, cx, NULL, t1361);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tbil905j7kv47 t1364;
                                                                        gm_f_rem_ib4l1vl((void *)&t1364, (void *)NULL, cx, NULL, &t1362, &t1363);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tf5srh4mp4b3i t1365 = gm_f_to_u64_m01t1da(&t1364);
                                                                        F.l190 = t1365;
                                                                    }
                                                                    uint8_t t1366 = (uint8_t)((((uint8_t *)&F.l190))[8] != 0);
                                                                    if (t1366) {
                                                                        uint64_t t1367 = GM_LD(uint64_t, ((uint8_t *)&F.l190));
                                                                        F.l189 = t1367;
                                                                    } else {
                                                                        F.l189 = ((uint64_t)0ULL);
                                                                    }
                                                                    uint64_t t1368 = F.l189;
                                                                    uint32_t t1369 = (uint32_t)t1368;
                                                                    F.l112 = t1369;
                                                                }
                                                            }
                                                            gm_t15hmfia7l7vj t1370 = F.l1;
                                                            uint8_t t1371 = GM_LD(uint8_t, (((uint8_t *)&t1370) + 0));
                                                            uint8_t t1372 = (uint8_t)((t1371 == ((uint8_t)34ULL)));
                                                            gm_t15hmfia7l7vj t1373;
                                                            GM_ST(uint8_t, (uint8_t *)&t1373 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t1373 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1373 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1373 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t1373 + 0), ((uint8_t)34ULL));
                                                            if (t1372) {
                                                                uint32_t t1374 = F.l94;
                                                                uint32_t t1375 = F.l112;
                                                                uint32_t x1378 = t1374;
                                                                uint32_t r1376 = (uint32_t)(x1378 - t1375); bool o1377 = r1376 > x1378;
                                                                if (o1377) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 280, 43);
                                                                uint32_t t1379 = r1376;
                                                                uint32_t t1380 = F.l94;
                                                                if (t1380 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 280, 42);
                                                                uint32_t t1381 = (uint32_t)(t1379 % t1380);
                                                                F.l112 = t1381;
                                                            }
                                                            F.l114 = ((uint32_t)0ULL);
                                                            uint32_t t1382 = F.l94;
                                                            F.l113 = t1382;
                                                            {
                                                                for (;;) {
                                                                    uint32_t t1384 = F.l114;
                                                                    uint32_t t1385 = F.l113;
                                                                    uint8_t t1386 = (t1384 < t1385);
                                                                    if (!t1386) {
                                                                        goto gm_lb200;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t1387 = F.l114;
                                                                                F.l115 = t1387;
                                                                                gm_closure t1388 = F.l96;
                                                                                uint32_t t1389 = F.l115;
                                                                                gm_closure t1390 = t1388;
                                                                                gm_node *ccx1391 = t1390.cx;
                                                                                void * t1392 = t1390.code;
                                                                                uint8_t t1393;
                                                                                if (GM_PTR_TAGGED(t1392)) {
                                                                                    t1393 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1392))(t1389);
                                                                                } else {
                                                                                    t1393 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1392)(t1390.env, ccx1391, NULL, t1389);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll1383;
                                                                                }
                                                                                if (t1393) {
                                                                                    unsigned __int128 t1394 = F.l97;
                                                                                    uint32_t t1395 = F.l115;
                                                                                    uint32_t t1396 = F.l112;
                                                                                    uint32_t r1397; bool o1398 = __builtin_add_overflow(t1395, t1396, &r1397);
                                                                                    if (o1398) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 283, 59);
                                                                                    uint32_t t1399 = r1397;
                                                                                    uint32_t t1400 = F.l94;
                                                                                    if (t1400 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 283, 58);
                                                                                    uint32_t t1401 = (uint32_t)(t1399 % t1400);
                                                                                    unsigned __int128 t1402 = (unsigned __int128)t1401;
                                                                                    unsigned __int128 n1403 = (unsigned __int128)t1402;
                                                                                    if (n1403 >= 128) gm_trap_shift((uint64_t)n1403, "u128", gm_srcicq0s9qknrke, 283, 42);
                                                                                    unsigned __int128 r1404 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1403);
                                                                                    bool o1405 = (unsigned __int128)(r1404 >> (int)n1403) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                                    if (o1405) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 283, 42);
                                                                                    unsigned __int128 t1406 = r1404;
                                                                                    unsigned __int128 t1407 = (unsigned __int128)(t1394 | t1406);
                                                                                    F.l97 = t1407;
                                                                                }
                                                                                goto gm_lb203;
                                                                            }
gm_lb204:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 282, 21);
                                                                        }
gm_lb203:;
                                                                    }
gm_lb202:;
                                                                    uint32_t t1408 = F.l114;
                                                                    uint32_t t1409 = (uint32_t)((uint32_t)t1408 + (uint32_t)((uint32_t)1ULL));
                                                                    F.l114 = t1409;
                                                                }
                                                            }
                                                            goto gm_ls1410;
gm_ll1383:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb200; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb202; }
                                                            }
                                                            goto gm_lad;
gm_ls1410:;
gm_lb200:;
                                                            goto gm_lb198;
                                                        }
gm_lb199:;
                                                        {
                                                            void * t1411 = F.l0;
                                                            gm_tl874t2atnlh3 t1412 = F.l5;
                                                            gm_b16_8 t1413;
                                                            GM_ST(void *, (uint8_t *)&t1413, (void *)(gm_sv7lsha1e0i8r));
                                                            GM_ST(uintptr_t, (uint8_t *)&t1413 + 8, (uintptr_t)(12));
                                                            gm_t39uai1ajk3qv t1414;
                                                            gm_f_unsupported_2seq49l((void *)&t1414, t1411, GM_CONV(gm_cseahvg8v7p0vs, t1412), t1413);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1414);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb198:;
                                                    goto gm_lb170;
                                                }
gm_lb197:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 250, 13);
                                            }
                                        }
gm_lb170:;
                                        void * t1415 = F.l0;
                                        unsigned __int128 t1416 = F.l97;
                                        gm_t88rcucg1b7uk t1417 = F.l11;
                                        unsigned __int128 t1418 = gm_f_wrap_bt8r149(t1415, t1416, GM_CONV(gm_csguankko4lmhd, t1417));
                                        gm_t6evimt84lndq t1419;
                                        GM_ST(uint8_t, (uint8_t *)&t1419 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t1419 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t1419 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1419 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1419 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1419 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t1419 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t1419 + 16), t1418);
                                        memset(&F.l188, 0, sizeof F.l188);
                                        ((uint8_t *)&F.l188)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l188 + 16), t1419);
                                        goto gm_lb168;
                                    }
                                }
gm_lb169:;
                                void * t1420 = F.l0;
                                gm_tl874t2atnlh3 t1421 = F.l5;
                                gm_b16_8 t1422;
                                GM_ST(void *, (uint8_t *)&t1422, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1422 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1423;
                                gm_f_unsupported_2seq49l((void *)&t1423, t1420, GM_CONV(gm_cseahvg8v7p0vs, t1421), t1422);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1423);
                                goto gm_fdone;
                                F.l188 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
                        }
gm_lb168:;
                        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l188), 112);
                        goto gm_lb7;
                    }
                }
gm_lb159:;
            }
            switch (gm_c_builtin_psq6ql3_1424(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
        }
gm_lb7:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l125), 112);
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
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_builtin_psq6ql3 F;
    GM_STACK_CHECK(&F, 17644u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    switch (gm_c_builtin_psq6ql3_sso7d0d_210(&F, env, cx, inst, gm_out)) {
    case 1:
        goto gm_lad;
    case 2:
        goto gm_fdone;
    }
    {
        {
            switch (gm_c_builtin_psq6ql3_sso7d0d_283(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            switch (gm_c_builtin_psq6ql3_sso7d0d_570(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            {
                {
                    uint8_t t890 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t891 = (uint8_t)(t890 == ((uint8_t)25ULL));
                    if (!t891) {
                        goto gm_lb103;
                    }
                    {
                        {
                            uint8_t t892 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t893 = (uint8_t)(t892 == ((uint8_t)1ULL));
                            if (!t893) {
                                goto gm_lb105;
                            }
                            double t894 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l63 = t894;
                            {
                                double t895 = F.l63;
                                double t896 = F.l63;
                                double t897 = (t895 - t896);
                                uint8_t t898 = ((t897 == ((double)0e0)));
                                gm_t6evimt84lndq t899;
                                memset(&t899, 0, sizeof t899);
                                GM_ST(uint8_t, ((uint8_t *)&t899 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t899 + 16), t898);
                                memset(&F.l173, 0, sizeof F.l173);
                                ((uint8_t *)&F.l173)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l173 + 16), t899);
                            }
                            goto gm_lb104;
                        }
gm_lb105:;
                        {
                            void * t900 = F.l0;
                            gm_tl874t2atnlh3 t901 = F.l5;
                            gm_b16_8 t902;
                            GM_ST(void *, (uint8_t *)&t902, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t902 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t903;
                            gm_f_unsupported_2seq49l((void *)&t903, t900, GM_CONV(gm_cseahvg8v7p0vs, t901), t902);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t903);
                            goto gm_fdone;
                        }
                        F.l173 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb104:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l173), 112);
                    goto gm_lb7;
                }
gm_lb103:;
                {
                    uint8_t t904 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t905 = (uint8_t)(t904 == ((uint8_t)26ULL));
                    if (!t905) {
                        goto gm_lb106;
                    }
                    {
                        {
                            uint8_t t906 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t907 = (uint8_t)(t906 == ((uint8_t)1ULL));
                            if (!t907) {
                                goto gm_lb108;
                            }
                            double t908 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l64 = t908;
                            {
                                double t909 = F.l64;
                                uint64_t t910;
                                memset(&t910, 0, sizeof t910); memcpy(&t910, ((uint8_t *)&t909), sizeof t910 < 8 ? sizeof t910 : 8);
                                unsigned __int128 n911 = (unsigned __int128)((uint64_t)63ULL);
                                if (n911 >= 64) gm_trap_shift((uint64_t)n911, "u64", gm_srcicq0s9qknrke, 177, 19);
                                uint64_t t912 = (uint64_t)(t910 >> (int)n911);
                                uint8_t t913 = ((t912 == ((uint64_t)1ULL)));
                                gm_t6evimt84lndq t914;
                                memset(&t914, 0, sizeof t914);
                                GM_ST(uint8_t, ((uint8_t *)&t914 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t914 + 16), t913);
                                memset(&F.l174, 0, sizeof F.l174);
                                ((uint8_t *)&F.l174)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l174 + 16), t914);
                            }
                            goto gm_lb107;
                        }
gm_lb108:;
                        {
                            void * t915 = F.l0;
                            gm_tl874t2atnlh3 t916 = F.l5;
                            gm_b16_8 t917;
                            GM_ST(void *, (uint8_t *)&t917, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t917 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t918;
                            gm_f_unsupported_2seq49l((void *)&t918, t915, GM_CONV(gm_cseahvg8v7p0vs, t916), t917);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t918);
                            goto gm_fdone;
                        }
                        F.l174 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb107:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l174), 112);
                    goto gm_lb7;
                }
gm_lb106:;
                {
                    uint8_t t919 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t920 = (uint8_t)(t919 == ((uint8_t)15ULL));
                    if (!t920) {
                        goto gm_lb109;
                    }
                    {
                        {
                            uint8_t t921 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t922 = (uint8_t)(t921 == ((uint8_t)10ULL));
                            if (!t922) {
                                goto gm_lb111;
                            }
                            uint32_t t923 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                            F.l65 = t923;
                            {
                                void * t924 = F.l0;
                                gm_t88rcucg1b7uk t925 = F.l11;
                                uint32_t t926 = F.l65;
                                gm_f_variant_tag_4pbamin((void *)&F.l176, t924, GM_CONV(gm_csguankko4lmhd, t925), t926);
                            }
                            uint8_t t927 = (uint8_t)((((uint8_t *)&F.l176))[48] != 0);
                            if (t927) {
                                memmove(((uint8_t *)&F.l66), ((uint8_t *)&F.l176), 48);
                            } else {
                                void * t928 = F.l0;
                                gm_tl874t2atnlh3 t929 = F.l5;
                                gm_b16_8 t930;
                                GM_ST(void *, (uint8_t *)&t930, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t930 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t931;
                                gm_f_unsupported_2seq49l((void *)&t931, t928, GM_CONV(gm_cseahvg8v7p0vs, t929), t930);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t931);
                                goto gm_fdone;
                            }
                            {
                                void * t932 = F.l0;
                                unsigned __int128 t933 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l66)));
                                void * t934 = F.l3;
                                gm_t88rcucg1b7uk t935 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t934));
                                unsigned __int128 t936 = gm_f_wrap_bt8r149(t932, t933, GM_CONV(gm_csguankko4lmhd, t935));
                                gm_t6evimt84lndq t937;
                                GM_ST(uint8_t, (uint8_t *)&t937 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t937 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t937 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t937 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t937 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t937 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t937 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t937 + 16), t936);
                                memset(&F.l175, 0, sizeof F.l175);
                                ((uint8_t *)&F.l175)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l175 + 16), t937);
                            }
                            goto gm_lb110;
                        }
gm_lb111:;
                        {
                            void * t938 = F.l0;
                            gm_tl874t2atnlh3 t939 = F.l5;
                            gm_b16_8 t940;
                            GM_ST(void *, (uint8_t *)&t940, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t940 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t941;
                            gm_f_unsupported_2seq49l((void *)&t941, t938, GM_CONV(gm_cseahvg8v7p0vs, t939), t940);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t941);
                            goto gm_fdone;
                        }
                        F.l175 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb110:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l175), 112);
                    goto gm_lb7;
                }
gm_lb109:;
                {
                    {
                        {
                            uint8_t t942 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t943 = (uint8_t)(t942 == ((uint8_t)37ULL));
                            if (!t943) {
                                goto gm_lb114;
                            }
                            goto gm_lb113;
                        }
gm_lb114:;
                        {
                            uint8_t t944 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t945 = (uint8_t)(t944 == ((uint8_t)38ULL));
                            if (!t945) {
                                goto gm_lb115;
                            }
                            goto gm_lb113;
                        }
gm_lb115:;
                        {
                            uint8_t t946 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t947 = (uint8_t)(t946 == ((uint8_t)39ULL));
                            if (!t947) {
                                goto gm_lb116;
                            }
                            goto gm_lb113;
                        }
gm_lb116:;
                        {
                            uint8_t t948 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t949 = (uint8_t)(t948 == ((uint8_t)40ULL));
                            if (!t949) {
                                goto gm_lb117;
                            }
                            goto gm_lb113;
                        }
gm_lb117:;
                        goto gm_lb112;
                    }
gm_lb113:;
                    F.l67 = ((uint64_t)0ULL);
                    {
                        memset(&F.l68, 0, sizeof F.l68);
                    }
                    {
                        {
                            uint8_t t950 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t951 = (uint8_t)(t950 == ((uint8_t)3ULL));
                            if (!t951) {
                                goto gm_lb119;
                            }
                            void * t952 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l69 = t952;
                            void * t953 = F.l69;
                            uint64_t t954 = GM_LD(uint64_t, (((uint8_t *)t953) + 8));
                            uint64_t t955 = (uint64_t)t954;
                            F.l67 = t955;
                            goto gm_lb118;
                        }
gm_lb119:;
                        {
                            uint8_t t956 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t957 = (uint8_t)(t956 == ((uint8_t)5ULL));
                            if (!t957) {
                                goto gm_lb120;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            uint64_t t958 = GM_LD(uint64_t, (((uint8_t *)&F.l70) + 24));
                            F.l67 = t958;
                            {
                                gm_tkaapcii86udk t959 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l70));
                                GM_ST(uint8_t, (uint8_t *)&F.l68 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l68 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l68 + 28, 0);
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&F.l68), t959);
                                ((uint8_t *)&F.l68)[24] = 1;
                            }
                            goto gm_lb118;
                        }
gm_lb120:;
                        {
                            void * t960 = F.l0;
                            gm_tl874t2atnlh3 t961 = F.l5;
                            gm_b16_8 t962;
                            GM_ST(void *, (uint8_t *)&t962, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t962 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t963;
                            gm_f_unsupported_2seq49l((void *)&t963, t960, GM_CONV(gm_cseahvg8v7p0vs, t961), t962);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t963);
                            goto gm_fdone;
                        }
gm_lb121:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 187, 13);
                    }
gm_lb118:;
                    {
                        {
                            uint8_t t964 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t965 = (uint8_t)(t964 == ((uint8_t)39ULL));
                            if (!t965) {
                                goto gm_lb123;
                            }
                            F.l72 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            goto gm_lb122;
                        }
gm_lb123:;
                        {
                            uint8_t t966 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t967 = (uint8_t)(t966 == ((uint8_t)40ULL));
                            if (!t967) {
                                goto gm_lb124;
                            }
                            uint64_t t968 = F.l67;
                            __int128 t969 = (__int128)t968;
                            __int128 r970; bool o971 = __builtin_sub_overflow(t969, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r970);
                            if (o971) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 197, 26);
                            __int128 t972 = r970;
                            F.l72 = t972;
                            goto gm_lb122;
                        }
gm_lb124:;
                        {
                            {
                                {
                                    void * t973 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t974 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t974)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t974, gm_srcicq0s9qknrke, 199, 34);
                                    uint8_t t975 = GM_LD(uint8_t, ((((uint8_t *)t973) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                    uint8_t t976 = (uint8_t)(t975 == ((uint8_t)0ULL));
                                    if (!t976) {
                                        goto gm_lb127;
                                    }
                                    unsigned __int128 t977 = GM_LD(unsigned __int128, ((((uint8_t *)t973) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                    F.l71 = t977;
                                    void * t978 = F.l0;
                                    unsigned __int128 t979 = F.l71;
                                    void * t980 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t981 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t981)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t981, gm_srcicq0s9qknrke, 200, 39);
                                    gm_t88rcucg1b7uk t982 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t980) + (uintptr_t)((uint64_t)1ULL) * 88));
                                    __int128 t983 = gm_f_int_value_6hmh8tj(t978, t979, GM_CONV(gm_csguankko4lmhd, t982));
                                    F.l177 = t983;
                                    goto gm_lb126;
                                }
gm_lb127:;
                                {
                                    void * t984 = F.l0;
                                    gm_tl874t2atnlh3 t985 = F.l5;
                                    gm_b16_8 t986;
                                    GM_ST(void *, (uint8_t *)&t986, (void *)(gm_sv7lsha1e0i8r));
                                    GM_ST(uintptr_t, (uint8_t *)&t986 + 8, (uintptr_t)(12));
                                    gm_t39uai1ajk3qv t987;
                                    gm_f_unsupported_2seq49l((void *)&t987, t984, GM_CONV(gm_cseahvg8v7p0vs, t985), t986);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t987);
                                    goto gm_fdone;
                                }
                                F.l177 = ((__int128)0);
                            }
gm_lb126:;
                            __int128 t988 = F.l177;
                            F.l72 = t988;
                            goto gm_lb122;
                        }
gm_lb125:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 195, 23);
                    }
gm_lb122:;
                    __int128 t989 = F.l72;
                    uint8_t t990 = (t989 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t990) {
                        F.l178 = ((uint8_t)1);
                    } else {
                        __int128 t991 = F.l72;
                        uint64_t t992 = F.l67;
                        __int128 t993 = (__int128)t992;
                        uint8_t t994 = (t991 >= t993);
                        F.l178 = t994;
                    }
                    uint8_t t995 = F.l178;
                    if (t995) {
                        gm_t6evimt84lndq t996;
                        memset(&t996, 0, sizeof t996);
                        GM_ST(uint8_t, ((uint8_t *)&t996 + 0), ((uint8_t)6ULL));
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t996);
                        goto gm_fdone;
                    }
                    __int128 t997 = F.l72;
                    uint64_t t998 = (uint64_t)t997;
                    F.l73 = t998;
                    gm_t15hmfia7l7vj t999 = F.l1;
                    uint8_t t1000 = GM_LD(uint8_t, (((uint8_t *)&t999) + 0));
                    uint8_t t1001 = (uint8_t)((t1000 == ((uint8_t)38ULL)));
                    gm_t15hmfia7l7vj t1002;
                    GM_ST(uint8_t, (uint8_t *)&t1002 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1002 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1002 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1002 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1002 + 0), ((uint8_t)38ULL));
                    if (t1001) {
                        {
                            {
                                uint8_t t1003 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                                if (!t1003) {
                                    goto gm_lb129;
                                }
                                {
                                    memmove(((uint8_t *)&F.l74), ((uint8_t *)&F.l68), 24);
                                }
                                {
                                    uint64_t t1004 = F.l73;
                                    gm_tkaapcii86udk t1005;
                                    gm_f_offset_nkn711s_sso7d0d((void *)&t1005, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l74)), t1004);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1006;
                                    GM_ST(uint8_t, (uint8_t *)&t1006 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1006 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1006 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1006 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1006 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1006 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1006 + 16), t1005);
                                    void * t1007 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1006, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmuvj46cmf)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1008;
                                    memset(&t1008, 0, sizeof t1008);
                                    GM_ST(uint8_t, ((uint8_t *)&t1008 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t1008 + 16), t1007);
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1008);
                                    goto gm_fdone;
                                }
                            }
gm_lb129:;
                        }
gm_lb128:;
                        {
                            void * t1009 = F.l0;
                            void * t1010 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t1011 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1011)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1011, gm_srcicq0s9qknrke, 207, 36);
                            void * t1012 = (void *)(((uint8_t *)t1010) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_place_9889dgp_sso7d0d((void *)&F.l179, (void *)NULL, cx, NULL, t1009, t1012);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t1013 = (uint8_t)!((((uint8_t *)&F.l179))[0] != 0);
                        if (t1013) {
                        } else {
                            gm_t39uai1ajk3qv t1014 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l179) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1014);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l75), (((uint8_t *)&F.l179) + 16), 24);
                        }
                        {
                            void * t1015 = GM_LD(void *, ((uint8_t *)&F.l75));
                            gm_b16_8 t1016 = GM_LD(gm_b16_8, (((uint8_t *)&F.l75) + 8));
                            uint64_t t1017 = F.l73;
                            gm_b16_8 t1018 = gm_f_append_sajo2rq_sso7d0d((void *)NULL, cx, NULL, t1016, t1017);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkaapcii86udk t1019;
                            GM_ST(void *, ((uint8_t *)&t1019 + 0), t1015);
                            GM_ST(gm_b16_8, ((uint8_t *)&t1019 + 8), t1018);
                            gm_t6evimt84lndq t1020;
                            GM_ST(uint8_t, (uint8_t *)&t1020 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1020 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1020 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1020 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1020 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1020 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1020 + 16), t1019);
                            void * t1021 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1020, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kptpc7q7hc4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t1022;
                            memset(&t1022, 0, sizeof t1022);
                            GM_ST(uint8_t, ((uint8_t *)&t1022 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t1022 + 16), t1021);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1022);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t1023 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                            if (!t1023) {
                                goto gm_lb131;
                            }
                            {
                                memmove(((uint8_t *)&F.l76), ((uint8_t *)&F.l68), 24);
                            }
                            {
                                void * t1024 = F.l0;
                                uint64_t t1025 = F.l73;
                                gm_tkaapcii86udk t1026;
                                gm_f_offset_nkn711s_sso7d0d((void *)&t1026, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l76)), t1025);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_load_nf7o5kl((void *)&F.l78, t1024, &t1026);
                            }
                            goto gm_lb130;
                        }
gm_lb131:;
                        {
                            {
                                uint8_t t1027 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t1028 = (uint8_t)(t1027 == ((uint8_t)3ULL));
                                if (!t1028) {
                                    goto gm_lb133;
                                }
                                void * t1029 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                                F.l77 = t1029;
                                void * t1030 = F.l77;
                                void * t1031 = GM_LD(void *, ((uint8_t *)t1030));
                                uint64_t t1032 = GM_LD(uint64_t, (((uint8_t *)t1030) + 8));
                                uint64_t t1033 = F.l73;
                                uint64_t t1034 = (uint64_t)t1033;
                                if ((uintptr_t)t1034 >= (uintptr_t)(t1032)) gm_trap_index((uintptr_t)t1034, t1032, gm_srcicq0s9qknrke, 212, 17);
                                memmove(((uint8_t *)&F.l180), (((uint8_t *)t1031) + (uintptr_t)t1034 * 48), 48);
                                goto gm_lb132;
                            }
gm_lb133:;
                            {
                                void * t1035 = F.l0;
                                gm_tl874t2atnlh3 t1036 = F.l5;
                                gm_b16_8 t1037;
                                GM_ST(void *, (uint8_t *)&t1037, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1037 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1038;
                                gm_f_unsupported_2seq49l((void *)&t1038, t1035, GM_CONV(gm_cseahvg8v7p0vs, t1036), t1037);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1038);
                                goto gm_fdone;
                            }
                            F.l180 = GM_ZERO(gm_t6evimt84lndq);
                        }
gm_lb132:;
                        memmove(((uint8_t *)&F.l78), ((uint8_t *)&F.l180), 48);
                    }
gm_lb130:;
                    {
                        gm_t6evimt84lndq t1039;
                        gm_f_copy_nk4jid6_sso7d0d((void *)&t1039, (void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l78)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1040 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1039, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmh5kmlumn)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t1041;
                        memset(&t1041, 0, sizeof t1041);
                        GM_ST(uint8_t, ((uint8_t *)&t1041 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t1041 + 16), t1040);
                        memset(&F.l125, 0, sizeof F.l125);
                        ((uint8_t *)&F.l125)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t1041);
                    }
                    goto gm_lb7;
                }
gm_lb112:;
                {
                    uint8_t t1042 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1043 = (uint8_t)(t1042 == ((uint8_t)36ULL));
                    if (!t1043) {
                        goto gm_lb134;
                    }
                    {
                        gm_t6evimt84lndq t1044 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l125, 0, sizeof F.l125);
                        ((uint8_t *)&F.l125)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t1044);
                    }
                    goto gm_lb7;
                }
gm_lb134:;
                {
                    uint8_t t1045 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1046 = (uint8_t)(t1045 == ((uint8_t)86ULL));
                    if (!t1046) {
                        goto gm_lb135;
                    }
                    {
                        {
                            uint8_t t1047 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1048 = (uint8_t)(t1047 == ((uint8_t)5ULL));
                            if (!t1048) {
                                goto gm_lb137;
                            }
                            {
                                memmove(((uint8_t *)&F.l79), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t1049 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t1050 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1050)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1050, gm_srcicq0s9qknrke, 219, 25);
                                        uint8_t t1051 = GM_LD(uint8_t, ((((uint8_t *)t1049) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                        uint8_t t1052 = (uint8_t)(t1051 == ((uint8_t)5ULL));
                                        if (!t1052) {
                                            goto gm_lb139;
                                        }
                                        memmove(((uint8_t *)&F.l80), ((((uint8_t *)t1049) + (uintptr_t)((uint64_t)1ULL) * 48) + 16), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t1053;
                                        gm_f_list_0202sdh_2_sso7d0d((void *)&t1053, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l81 = t1053;
                                    }
                                    F.l83 = ((uint64_t)0ULL);
                                    uint64_t t1054 = GM_LD(uint64_t, (((uint8_t *)&F.l80) + 24));
                                    F.l82 = t1054;
                                    {
                                        for (;;) {
                                            uint64_t t1056 = F.l83;
                                            uint64_t t1057 = F.l82;
                                            uint8_t t1058 = (t1056 < t1057);
                                            if (!t1058) {
                                                goto gm_lb140;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t1059 = F.l83;
                                                        F.l84 = t1059;
                                                        {
                                                            void * t1060 = (void *)((uint8_t *)&F.l81);
                                                            void * t1061 = F.l0;
                                                            uint64_t t1062 = F.l84;
                                                            gm_tkaapcii86udk t1063;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t1063, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l80)), t1062);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1055;
                                                            }
                                                            gm_t6evimt84lndq t1064;
                                                            gm_f_load_nf7o5kl((void *)&t1064, t1061, &t1063);
                                                            gm_t6evimt84lndq t1065;
                                                            gm_f_copy_nk4jid6_sso7d0d((void *)&t1065, (void *)NULL, cx, NULL, &t1064);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1055;
                                                            }
                                                            gm_b0_1 t1066 = gm_f_push_0pgacsj_2_sso7d0d((void *)NULL, cx, NULL, t1060, &t1065);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1055;
                                                            }
                                                        }
                                                        goto gm_lb143;
                                                    }
gm_lb144:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 222, 13);
                                                }
gm_lb143:;
                                            }
gm_lb142:;
                                            uint64_t t1067 = F.l83;
                                            uint64_t t1068 = (uint64_t)((uint64_t)t1067 + (uint64_t)((uint64_t)1ULL));
                                            F.l83 = t1068;
                                        }
                                    }
                                    goto gm_ls1069;
gm_ll1055:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb140; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb142; }
                                    }
                                    goto gm_lad;
gm_ls1069:;
gm_lb140:;
                                    gm_b16_8 t1070 = GM_LD(gm_b16_8, ((uint8_t *)&F.l81));
                                    gm_b16_8 t1071 = GM_LD(gm_b16_8, ((uint8_t *)&t1070));
                                    F.l85 = t1071;
                                    F.l86 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t1073 = F.l86;
                                            uint64_t t1074 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                            uint8_t t1075 = (t1073 < t1074);
                                            if (!t1075) {
                                                goto gm_lb145;
                                            }
                                            {
                                                {
                                                    uint64_t t1076 = F.l86;
                                                    void * t1077 = GM_LD(void *, ((uint8_t *)&F.l85));
                                                    uint64_t t1078 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                                    uint64_t t1079 = F.l86;
                                                    gm_t6evimt84lndq t1080 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t1077) + (uintptr_t)t1079 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&F.l183 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&F.l183 + 0), t1076);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l183 + 16), t1080);
                                                }
                                                {
                                                    {
                                                        uint64_t t1081 = GM_LD(uint64_t, ((uint8_t *)&F.l183));
                                                        F.l87 = t1081;
                                                        {
                                                            memmove(((uint8_t *)&F.l88), (((uint8_t *)&F.l183) + 16), 48);
                                                        }
                                                        {
                                                            void * t1082 = F.l0;
                                                            uint64_t t1083 = F.l87;
                                                            gm_tkaapcii86udk t1084 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l79));
                                                            uint64_t t1085 = (uint64_t)t1083;
                                                            gm_tkaapcii86udk t1086;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t1086, (void *)NULL, cx, NULL, &t1084, t1085);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1072;
                                                            }
                                                            gm_tl874t2atnlh3 t1087 = F.l5;
                                                            gm_t6evimt84lndq t1088 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l88));
                                                            gm_f_store_kejn5q1_sso7d0d((void *)&F.l184, (void *)NULL, cx, NULL, t1082, &t1086, &t1088, t1087);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1072;
                                                            }
                                                        }
                                                        uint8_t t1089 = (uint8_t)!((((uint8_t *)&F.l184))[0] != 0);
                                                        if (t1089) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t1090 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l184) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1090);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb148;
                                                    }
gm_lb149:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 223, 13);
                                                }
gm_lb148:;
                                            }
gm_lb147:;
                                            uint64_t t1091 = F.l86;
                                            uint64_t t1092 = (uint64_t)((uint64_t)t1091 + (uint64_t)((uint64_t)1ULL));
                                            F.l86 = t1092;
                                        }
                                    }
                                    goto gm_ls1093;
gm_ll1072:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb145; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb147; }
                                    }
                                    goto gm_lad;
gm_ls1093:;
gm_lb145:;
                                    {
                                        gm_t6evimt84lndq t1094;
                                        gm_f_unit_value_evae6mr_sso7d0d((void *)&t1094, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&F.l182, 0, sizeof F.l182);
                                        ((uint8_t *)&F.l182)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l182 + 16), t1094);
                                    }
                                    goto gm_lb138;
                                }
gm_lb139:;
                                {
                                    void * t1095 = F.l0;
                                    gm_tl874t2atnlh3 t1096 = F.l5;
                                    gm_b16_8 t1097;
                                    GM_ST(void *, (uint8_t *)&t1097, (void *)(gm_su1oqg46rlg2d));
                                    GM_ST(uintptr_t, (uint8_t *)&t1097 + 8, (uintptr_t)(9));
                                    gm_t39uai1ajk3qv t1098;
                                    gm_f_unsupported_2seq49l((void *)&t1098, t1095, GM_CONV(gm_cseahvg8v7p0vs, t1096), t1097);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1098);
                                    goto gm_fdone;
                                }
                                F.l182 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb138:;
                            {
                                memmove(((uint8_t *)&F.l181), ((uint8_t *)&F.l182), 112);
                            }
                            goto gm_lb136;
                        }
gm_lb137:;
                        {
                            void * t1099 = F.l0;
                            gm_tl874t2atnlh3 t1100 = F.l5;
                            gm_b16_8 t1101;
                            GM_ST(void *, (uint8_t *)&t1101, (void *)(gm_su1oqg46rlg2d));
                            GM_ST(uintptr_t, (uint8_t *)&t1101 + 8, (uintptr_t)(9));
                            gm_t39uai1ajk3qv t1102;
                            gm_f_unsupported_2seq49l((void *)&t1102, t1099, GM_CONV(gm_cseahvg8v7p0vs, t1100), t1101);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1102);
                            goto gm_fdone;
                        }
                        F.l181 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb136:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l181), 112);
                    goto gm_lb7;
                }
gm_lb135:;
                {
                    uint8_t t1103 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1104 = (uint8_t)(t1103 == ((uint8_t)9ULL));
                    if (!t1104) {
                        goto gm_lb150;
                    }
                    {
                        gm_t6evimt84lndq t1105 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l125, 0, sizeof F.l125);
                        ((uint8_t *)&F.l125)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l125 + 16), t1105);
                    }
                    goto gm_lb7;
                }
gm_lb150:;
                {
                    uint8_t t1106 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1107 = (uint8_t)(t1106 == ((uint8_t)10ULL));
                    if (!t1107) {
                        goto gm_lb151;
                    }
                    {
                        void * t1108 = F.l0;
                        gm_tl874t2atnlh3 t1109 = F.l5;
                        gm_b16_8 t1110;
                        GM_ST(void *, (uint8_t *)&t1110, (void *)(gm_s3hk0qho201np));
                        GM_ST(uintptr_t, (uint8_t *)&t1110 + 8, (uintptr_t)(109));
                        gm_t39uai1ajk3qv t1111;
                        gm_f_no_address_pa23074_sso7d0d((void *)&t1111, (void *)NULL, cx, NULL, t1108, t1109, t1110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&F.l125 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l125 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l125 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l125 + 8, 0);
                        ((uint8_t *)&F.l125)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l125 + 16), t1111);
                    }
                    goto gm_lb7;
                }
gm_lb151:;
                {
                    uint8_t t1112 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1113 = (uint8_t)(t1112 == ((uint8_t)14ULL));
                    if (!t1113) {
                        goto gm_lb152;
                    }
                    {
                        {
                            uint8_t t1114 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1115 = (uint8_t)(t1114 == ((uint8_t)0ULL));
                            if (!t1115) {
                                goto gm_lb154;
                            }
                            unsigned __int128 t1116 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                            F.l89 = t1116;
                            unsigned __int128 t1117 = F.l89;
                            uint8_t t1118 = ((t1117 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                            if (t1118) {
                                gm_t6evimt84lndq t1119;
                                memset(&t1119, 0, sizeof t1119);
                                GM_ST(uint8_t, ((uint8_t *)&t1119 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1119);
                                goto gm_fdone;
                            }
                            {
                                gm_trqfvmjtt4sij t1120;
                                gm_f_list_kl0t9m0_sso7d0d((void *)&t1120, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l90 = t1120;
                            }
                            void * t1121 = (void *)((uint8_t *)&F.l90);
                            gm_b0_1 t1122 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t1121, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_t6evimt84lndq t1123;
                                gm_f_unit_value_evae6mr_sso7d0d((void *)&t1123, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tjoi8o798ne9k t1124;
                                GM_ST(uint8_t, (uint8_t *)&t1124 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1124 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1124 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1124 + 56, 0);
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t1124 + 0), t1123);
                                GM_ST(uint8_t, ((uint8_t *)&t1124 + 48), ((uint8_t)1));
                                void * t1125 = gm_f_new_15vqrvd_sso7d0d((void *)NULL, cx, NULL, &t1124, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0sf3pni3nd)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l90));
                                gm_b16_8 t1127 = GM_LD(gm_b16_8, ((uint8_t *)&t1126));
                                gm_tkaapcii86udk t1128;
                                GM_ST(void *, ((uint8_t *)&t1128 + 0), t1125);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1128 + 8), t1127);
                                gm_t6evimt84lndq t1129;
                                GM_ST(uint8_t, (uint8_t *)&t1129 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1129 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1129 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1129 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1129 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1129 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1129 + 16), t1128);
                                void * t1130 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1129, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kno6is0hluv)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t1131;
                                memset(&t1131, 0, sizeof t1131);
                                GM_ST(uint8_t, ((uint8_t *)&t1131 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t1131 + 16), t1130);
                                memset(&F.l185, 0, sizeof F.l185);
                                ((uint8_t *)&F.l185)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l185 + 16), t1131);
                            }
                            goto gm_lb153;
                        }
gm_lb154:;
                        {
                            void * t1132 = F.l0;
                            gm_tl874t2atnlh3 t1133 = F.l5;
                            gm_b16_8 t1134;
                            GM_ST(void *, (uint8_t *)&t1134, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1134 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1135;
                            gm_f_unsupported_2seq49l((void *)&t1135, t1132, GM_CONV(gm_cseahvg8v7p0vs, t1133), t1134);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1135);
                            goto gm_fdone;
                        }
                        F.l185 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb153:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l185), 112);
                    goto gm_lb7;
                }
gm_lb152:;
                {
                    uint8_t t1136 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1137 = (uint8_t)(t1136 == ((uint8_t)8ULL));
                    if (!t1137) {
                        goto gm_lb155;
                    }
                    {
                        void * t1138 = F.l0;
                        gm_t88rcucg1b7uk t1139 = F.l11;
                        void * t1140 = F.l3;
                        gm_t88rcucg1b7uk t1141 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1140));
                        gm_tl874t2atnlh3 t1142 = F.l5;
                        gm_t6evimt84lndq t1143 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        gm_f_reinterpret_jmr6jts_sso7d0d((void *)&F.l125, (void *)NULL, cx, NULL, t1138, &t1143, t1139, t1141, t1142);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb7;
                }
gm_lb155:;
                {
                    uint8_t t1144 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1145 = (uint8_t)(t1144 == ((uint8_t)27ULL));
                    if (!t1145) {
                        goto gm_lb156;
                    }
                    {
                        {
                            uint8_t t1146 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1147 = (uint8_t)(t1146 == ((uint8_t)1ULL));
                            if (!t1147) {
                                goto gm_lb158;
                            }
                            double t1148 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l91 = t1148;
                            {
                                void * t1149 = F.l0;
                                double t1150 = F.l91;
                                double t1151 = (double)(__builtin_sqrt(t1150));
                                void * t1152 = F.l3;
                                gm_t88rcucg1b7uk t1153 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1152));
                                gm_f_round_float_saju9fu((void *)&F.l187, t1149, t1151, GM_CONV(gm_csguankko4lmhd, t1153));
                            }
                            uint8_t t1154 = (uint8_t)!((((uint8_t *)&F.l187))[0] != 0);
                            if (t1154) {
                            } else {
                                gm_t39uai1ajk3qv t1155 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l187) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1155);
                                goto gm_fdone;
                            }
                            {
                                double t1156 = GM_LD(double, (((uint8_t *)&F.l187) + 16));
                                gm_t6evimt84lndq t1157;
                                memset(&t1157, 0, sizeof t1157);
                                GM_ST(uint8_t, ((uint8_t *)&t1157 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t1157 + 16), t1156);
                                memset(&F.l186, 0, sizeof F.l186);
                                ((uint8_t *)&F.l186)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l186 + 16), t1157);
                            }
                            goto gm_lb157;
                        }
gm_lb158:;
                        {
                            void * t1158 = F.l0;
                            gm_tl874t2atnlh3 t1159 = F.l5;
                            gm_b16_8 t1160;
                            GM_ST(void *, (uint8_t *)&t1160, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1160 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1161;
                            gm_f_unsupported_2seq49l((void *)&t1161, t1158, GM_CONV(gm_cseahvg8v7p0vs, t1159), t1160);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1161);
                            goto gm_fdone;
                        }
                        F.l186 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb157:;
                    memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l186), 112);
                    goto gm_lb7;
                }
gm_lb156:;
                {
                    {
                        {
                            {
                                uint8_t t1162 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1163 = (uint8_t)(t1162 == ((uint8_t)29ULL));
                                if (!t1163) {
                                    goto gm_lb161;
                                }
                                goto gm_lb160;
                            }
gm_lb161:;
                            {
                                uint8_t t1164 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1165 = (uint8_t)(t1164 == ((uint8_t)30ULL));
                                if (!t1165) {
                                    goto gm_lb162;
                                }
                                goto gm_lb160;
                            }
gm_lb162:;
                            {
                                uint8_t t1166 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1167 = (uint8_t)(t1166 == ((uint8_t)31ULL));
                                if (!t1167) {
                                    goto gm_lb163;
                                }
                                goto gm_lb160;
                            }
gm_lb163:;
                            {
                                uint8_t t1168 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1169 = (uint8_t)(t1168 == ((uint8_t)32ULL));
                                if (!t1169) {
                                    goto gm_lb164;
                                }
                                goto gm_lb160;
                            }
gm_lb164:;
                            {
                                uint8_t t1170 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1171 = (uint8_t)(t1170 == ((uint8_t)35ULL));
                                if (!t1171) {
                                    goto gm_lb165;
                                }
                                goto gm_lb160;
                            }
gm_lb165:;
                            {
                                uint8_t t1172 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1173 = (uint8_t)(t1172 == ((uint8_t)33ULL));
                                if (!t1173) {
                                    goto gm_lb166;
                                }
                                goto gm_lb160;
                            }
gm_lb166:;
                            {
                                uint8_t t1174 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1175 = (uint8_t)(t1174 == ((uint8_t)34ULL));
                                if (!t1175) {
                                    goto gm_lb167;
                                }
                                goto gm_lb160;
                            }
gm_lb167:;
                            goto gm_lb159;
                        }
gm_lb160:;
                        {
                            {
                                {
                                    {
                                        uint8_t t1176 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                        uint8_t t1177 = (uint8_t)(t1176 == ((uint8_t)0ULL));
                                        if (!t1177) {
                                            goto gm_lb169;
                                        }
                                        unsigned __int128 t1178 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                                        F.l92 = t1178;
                                        void * t1179 = F.l0;
                                        gm_t88rcucg1b7uk t1180 = F.l11;
                                        gm_ttovhfee8mf28 t1181 = gm_f_int_info_2r9qb5n(t1179, GM_CONV(gm_csguankko4lmhd, t1180));
                                        F.l93 = t1181;
                                        uint32_t t1182 = GM_LD(uint32_t, (((uint8_t *)&F.l93) + 4));
                                        F.l94 = t1182;
                                        unsigned __int128 t1183 = F.l92;
                                        uint32_t t1184 = F.l94;
                                        unsigned __int128 t1185 = gm_f_mask_gbhl4hp(t1184);
                                        unsigned __int128 t1186 = (unsigned __int128)(t1183 & t1185);
                                        F.l95 = t1186;
                                        gm_closure t1187 = ((gm_closure){(void *)gm_f_bit_4j6pkur, (void *)&F.h, cx});
                                        F.l96 = t1187;
                                        F.l97 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                        {
                                            {
                                                {
                                                    uint8_t t1188 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1189 = (uint8_t)(t1188 == ((uint8_t)29ULL));
                                                    if (!t1189) {
                                                        goto gm_lb171;
                                                    }
                                                    F.l98 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1191 = F.l98;
                                                            uint32_t t1192 = F.l94;
                                                            uint8_t t1193 = (t1191 < t1192);
                                                            if (!t1193) {
                                                                goto gm_lb172;
                                                            }
                                                            gm_closure t1194 = F.l96;
                                                            uint32_t t1195 = F.l94;
                                                            uint32_t x1198 = t1195;
                                                            uint32_t r1196 = (uint32_t)(x1198 - ((uint32_t)1ULL)); bool o1197 = r1196 > x1198;
                                                            if (o1197) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 253, 45);
                                                            uint32_t t1199 = r1196;
                                                            uint32_t t1200 = F.l98;
                                                            uint32_t x1203 = t1199;
                                                            uint32_t r1201 = (uint32_t)(x1203 - t1200); bool o1202 = r1201 > x1203;
                                                            if (o1202) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 253, 45);
                                                            uint32_t t1204 = r1201;
                                                            gm_closure t1205 = t1194;
                                                            gm_node *ccx1206 = t1205.cx;
                                                            void * t1207 = t1205.code;
                                                            uint8_t t1208;
                                                            if (GM_PTR_TAGGED(t1207)) {
                                                                t1208 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1207))(t1204);
                                                            } else {
                                                                t1208 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1207)(t1205.env, ccx1206, NULL, t1204);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1190;
                                                            }
                                                            uint8_t t1209 = (uint8_t)!t1208;
                                                            if (!t1209) {
                                                                goto gm_lb172;
                                                            }
                                                            {
                                                                uint32_t t1210 = F.l98;
                                                                uint32_t r1211; bool o1212 = __builtin_add_overflow(t1210, ((uint32_t)1ULL), &r1211);
                                                                if (o1212) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 253, 58);
                                                                uint32_t t1213 = r1211;
                                                                F.l98 = t1213;
                                                            }
gm_lb174:;
                                                        }
                                                    }
                                                    goto gm_ls1214;
gm_ll1190:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb172; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb174; }
                                                    }
                                                    goto gm_lad;
gm_ls1214:;
gm_lb172:;
                                                    {
                                                        uint32_t t1215 = F.l98;
                                                        unsigned __int128 t1216 = (unsigned __int128)t1215;
                                                        gm_t6evimt84lndq t1217;
                                                        GM_ST(uint8_t, (uint8_t *)&t1217 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1217 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1217 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1217 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1217 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1217 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1217 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1217 + 16), t1216);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1217);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb171:;
                                                {
                                                    uint8_t t1218 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1219 = (uint8_t)(t1218 == ((uint8_t)30ULL));
                                                    if (!t1219) {
                                                        goto gm_lb175;
                                                    }
                                                    F.l99 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1221 = F.l99;
                                                            uint32_t t1222 = F.l94;
                                                            uint8_t t1223 = (t1221 < t1222);
                                                            if (!t1223) {
                                                                goto gm_lb176;
                                                            }
                                                            gm_closure t1224 = F.l96;
                                                            uint32_t t1225 = F.l99;
                                                            gm_closure t1226 = t1224;
                                                            gm_node *ccx1227 = t1226.cx;
                                                            void * t1228 = t1226.code;
                                                            uint8_t t1229;
                                                            if (GM_PTR_TAGGED(t1228)) {
                                                                t1229 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1228))(t1225);
                                                            } else {
                                                                t1229 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1228)(t1226.env, ccx1227, NULL, t1225);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1220;
                                                            }
                                                            uint8_t t1230 = (uint8_t)!t1229;
                                                            if (!t1230) {
                                                                goto gm_lb176;
                                                            }
                                                            {
                                                                uint32_t t1231 = F.l99;
                                                                uint32_t r1232; bool o1233 = __builtin_add_overflow(t1231, ((uint32_t)1ULL), &r1232);
                                                                if (o1233) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 258, 50);
                                                                uint32_t t1234 = r1232;
                                                                F.l99 = t1234;
                                                            }
gm_lb178:;
                                                        }
                                                    }
                                                    goto gm_ls1235;
gm_ll1220:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb176; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb178; }
                                                    }
                                                    goto gm_lad;
gm_ls1235:;
gm_lb176:;
                                                    {
                                                        uint32_t t1236 = F.l99;
                                                        unsigned __int128 t1237 = (unsigned __int128)t1236;
                                                        gm_t6evimt84lndq t1238;
                                                        GM_ST(uint8_t, (uint8_t *)&t1238 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1238 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1238 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1238 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1238 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1238 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1238 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1238 + 16), t1237);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1238);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb175:;
                                                {
                                                    uint8_t t1239 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1240 = (uint8_t)(t1239 == ((uint8_t)31ULL));
                                                    if (!t1240) {
                                                        goto gm_lb179;
                                                    }
                                                    F.l100 = ((uint32_t)0ULL);
                                                    F.l102 = ((uint32_t)0ULL);
                                                    uint32_t t1241 = F.l94;
                                                    F.l101 = t1241;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1243 = F.l102;
                                                            uint32_t t1244 = F.l101;
                                                            uint8_t t1245 = (t1243 < t1244);
                                                            if (!t1245) {
                                                                goto gm_lb180;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1246 = F.l102;
                                                                        F.l103 = t1246;
                                                                        gm_closure t1247 = F.l96;
                                                                        uint32_t t1248 = F.l103;
                                                                        gm_closure t1249 = t1247;
                                                                        gm_node *ccx1250 = t1249.cx;
                                                                        void * t1251 = t1249.code;
                                                                        uint8_t t1252;
                                                                        if (GM_PTR_TAGGED(t1251)) {
                                                                            t1252 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1251))(t1248);
                                                                        } else {
                                                                            t1252 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1251)(t1249.env, ccx1250, NULL, t1248);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1242;
                                                                        }
                                                                        if (t1252) {
                                                                            uint32_t t1253 = F.l100;
                                                                            uint32_t r1254; bool o1255 = __builtin_add_overflow(t1253, ((uint32_t)1ULL), &r1254);
                                                                            if (o1255) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 264, 37);
                                                                            uint32_t t1256 = r1254;
                                                                            F.l100 = t1256;
                                                                        }
                                                                        goto gm_lb183;
                                                                    }
gm_lb184:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 263, 21);
                                                                }
gm_lb183:;
                                                            }
gm_lb182:;
                                                            uint32_t t1257 = F.l102;
                                                            uint32_t t1258 = (uint32_t)((uint32_t)t1257 + (uint32_t)((uint32_t)1ULL));
                                                            F.l102 = t1258;
                                                        }
                                                    }
                                                    goto gm_ls1259;
gm_ll1242:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb180; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb182; }
                                                    }
                                                    goto gm_lad;
gm_ls1259:;
gm_lb180:;
                                                    {
                                                        uint32_t t1260 = F.l100;
                                                        unsigned __int128 t1261 = (unsigned __int128)t1260;
                                                        gm_t6evimt84lndq t1262;
                                                        GM_ST(uint8_t, (uint8_t *)&t1262 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1262 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1262 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1262 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1262 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1262 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1262 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1262 + 16), t1261);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1262);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb179:;
                                                {
                                                    uint8_t t1263 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1264 = (uint8_t)(t1263 == ((uint8_t)32ULL));
                                                    if (!t1264) {
                                                        goto gm_lb185;
                                                    }
                                                    uint32_t t1265 = F.l94;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 269, 24);
                                                    uint32_t t1266 = (uint32_t)(t1265 % ((uint32_t)8ULL));
                                                    uint8_t t1267 = (!(t1266 == ((uint32_t)0ULL)));
                                                    if (t1267) {
                                                        void * t1268 = F.l0;
                                                        gm_tl874t2atnlh3 t1269 = F.l5;
                                                        uint32_t t1270 = F.l94;
                                                        gm_t88rcucg1b7uk t1271;
                                                        GM_ST(uint32_t, ((uint8_t *)&t1271 + 0), t1270);
                                                        gm_b16_8 t1272 = gm_f_format_ven7kt5_sso7d0d((void *)NULL, cx, NULL, t1271);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t1273 = GM_LD(gm_b16_8, ((uint8_t *)&t1272));
                                                        gm_t39uai1ajk3qv t1274;
                                                        gm_f_trap_jftbss6_sso7d0d((void *)&t1274, (void *)NULL, cx, NULL, t1268, t1269, t1273);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1274);
                                                        goto gm_fdone;
                                                    }
                                                    F.l105 = ((uint32_t)0ULL);
                                                    uint32_t t1275 = F.l94;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 270, 33);
                                                    uint32_t t1276 = (uint32_t)(t1275 / ((uint32_t)8ULL));
                                                    F.l104 = t1276;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1278 = F.l105;
                                                            uint32_t t1279 = F.l104;
                                                            uint8_t t1280 = (t1278 < t1279);
                                                            if (!t1280) {
                                                                goto gm_lb186;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1281 = F.l105;
                                                                        F.l106 = t1281;
                                                                        unsigned __int128 t1282 = F.l97;
                                                                        unsigned __int128 t1283 = F.l95;
                                                                        uint32_t t1284 = F.l106;
                                                                        uint32_t r1285; bool o1286 = __builtin_mul_overflow(t1284, ((uint32_t)8ULL), &r1285);
                                                                        if (o1286) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 270, 58);
                                                                        uint32_t t1287 = r1285;
                                                                        unsigned __int128 t1288 = (unsigned __int128)t1287;
                                                                        unsigned __int128 n1289 = (unsigned __int128)t1288;
                                                                        if (n1289 >= 128) gm_trap_shift((uint64_t)n1289, "u128", gm_srcicq0s9qknrke, 270, 48);
                                                                        unsigned __int128 t1290 = (unsigned __int128)(t1283 >> (int)n1289);
                                                                        unsigned __int128 t1291 = (unsigned __int128)(t1290 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 255ULL)));
                                                                        uint32_t t1292 = F.l94;
                                                                        if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 270, 83);
                                                                        uint32_t t1293 = (uint32_t)(t1292 / ((uint32_t)8ULL));
                                                                        uint32_t x1296 = t1293;
                                                                        uint32_t r1294 = (uint32_t)(x1296 - ((uint32_t)1ULL)); bool o1295 = r1294 > x1296;
                                                                        if (o1295) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 270, 83);
                                                                        uint32_t t1297 = r1294;
                                                                        uint32_t t1298 = F.l106;
                                                                        uint32_t x1301 = t1297;
                                                                        uint32_t r1299 = (uint32_t)(x1301 - t1298); bool o1300 = r1299 > x1301;
                                                                        if (o1300) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 270, 83);
                                                                        uint32_t t1302 = r1299;
                                                                        uint32_t r1303; bool o1304 = __builtin_mul_overflow(t1302, ((uint32_t)8ULL), &r1303);
                                                                        if (o1304) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 270, 82);
                                                                        uint32_t t1305 = r1303;
                                                                        unsigned __int128 t1306 = (unsigned __int128)t1305;
                                                                        unsigned __int128 n1307 = (unsigned __int128)t1306;
                                                                        if (n1307 >= 128) gm_trap_shift((uint64_t)n1307, "u128", gm_srcicq0s9qknrke, 270, 46);
                                                                        unsigned __int128 r1308 = (unsigned __int128)((unsigned __int128)t1291 << (int)n1307);
                                                                        bool o1309 = (unsigned __int128)(r1308 >> (int)n1307) != t1291;
                                                                        if (o1309) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 270, 46);
                                                                        unsigned __int128 t1310 = r1308;
                                                                        unsigned __int128 t1311 = (unsigned __int128)(t1282 | t1310);
                                                                        F.l97 = t1311;
                                                                        goto gm_lb189;
                                                                    }
gm_lb190:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 270, 21);
                                                                }
gm_lb189:;
                                                            }
gm_lb188:;
                                                            uint32_t t1312 = F.l105;
                                                            uint32_t t1313 = (uint32_t)((uint32_t)t1312 + (uint32_t)((uint32_t)1ULL));
                                                            F.l105 = t1313;
                                                        }
                                                    }
gm_lb186:;
                                                    goto gm_lb170;
                                                }
gm_lb185:;
                                                {
                                                    uint8_t t1314 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1315 = (uint8_t)(t1314 == ((uint8_t)35ULL));
                                                    if (!t1315) {
                                                        goto gm_lb191;
                                                    }
                                                    F.l108 = ((uint32_t)0ULL);
                                                    uint32_t t1316 = F.l94;
                                                    F.l107 = t1316;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1318 = F.l108;
                                                            uint32_t t1319 = F.l107;
                                                            uint8_t t1320 = (t1318 < t1319);
                                                            if (!t1320) {
                                                                goto gm_lb192;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1321 = F.l108;
                                                                        F.l109 = t1321;
                                                                        gm_closure t1322 = F.l96;
                                                                        uint32_t t1323 = F.l109;
                                                                        gm_closure t1324 = t1322;
                                                                        gm_node *ccx1325 = t1324.cx;
                                                                        void * t1326 = t1324.code;
                                                                        uint8_t t1327;
                                                                        if (GM_PTR_TAGGED(t1326)) {
                                                                            t1327 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1326))(t1323);
                                                                        } else {
                                                                            t1327 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1326)(t1324.env, ccx1325, NULL, t1323);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1317;
                                                                        }
                                                                        if (t1327) {
                                                                            unsigned __int128 t1328 = F.l97;
                                                                            uint32_t t1329 = F.l94;
                                                                            uint32_t x1332 = t1329;
                                                                            uint32_t r1330 = (uint32_t)(x1332 - ((uint32_t)1ULL)); bool o1331 = r1330 > x1332;
                                                                            if (o1331) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 273, 54);
                                                                            uint32_t t1333 = r1330;
                                                                            uint32_t t1334 = F.l109;
                                                                            uint32_t x1337 = t1333;
                                                                            uint32_t r1335 = (uint32_t)(x1337 - t1334); bool o1336 = r1335 > x1337;
                                                                            if (o1336) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 273, 54);
                                                                            uint32_t t1338 = r1335;
                                                                            unsigned __int128 t1339 = (unsigned __int128)t1338;
                                                                            unsigned __int128 n1340 = (unsigned __int128)t1339;
                                                                            if (n1340 >= 128) gm_trap_shift((uint64_t)n1340, "u128", gm_srcicq0s9qknrke, 273, 38);
                                                                            unsigned __int128 r1341 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1340);
                                                                            bool o1342 = (unsigned __int128)(r1341 >> (int)n1340) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                            if (o1342) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 273, 38);
                                                                            unsigned __int128 t1343 = r1341;
                                                                            unsigned __int128 t1344 = (unsigned __int128)(t1328 | t1343);
                                                                            F.l97 = t1344;
                                                                        }
                                                                        goto gm_lb195;
                                                                    }
gm_lb196:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 272, 32);
                                                                }
gm_lb195:;
                                                            }
gm_lb194:;
                                                            uint32_t t1345 = F.l108;
                                                            uint32_t t1346 = (uint32_t)((uint32_t)t1345 + (uint32_t)((uint32_t)1ULL));
                                                            F.l108 = t1346;
                                                        }
                                                    }
                                                    goto gm_ls1347;
gm_ll1317:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb192; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb194; }
                                                    }
                                                    goto gm_lad;
gm_ls1347:;
gm_lb192:;
                                                    goto gm_lb170;
                                                }
gm_lb191:;
                                                {
                                                    {
                                                        {
                                                            void * t1348 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                            uint64_t t1349 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1349)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1349, gm_srcicq0s9qknrke, 276, 41);
                                                            uint8_t t1350 = GM_LD(uint8_t, ((((uint8_t *)t1348) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                                            uint8_t t1351 = (uint8_t)(t1350 == ((uint8_t)0ULL));
                                                            if (!t1351) {
                                                                goto gm_lb199;
                                                            }
                                                            unsigned __int128 t1352 = GM_LD(unsigned __int128, ((((uint8_t *)t1348) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                                            F.l110 = t1352;
                                                            {
                                                                void * t1353 = F.l0;
                                                                unsigned __int128 t1354 = F.l110;
                                                                void * t1355 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t1356 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1356)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1356, gm_srcicq0s9qknrke, 277, 53);
                                                                gm_t88rcucg1b7uk t1357 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1355) + (uintptr_t)((uint64_t)1ULL) * 88));
                                                                gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l111, (void *)NULL, cx, NULL, t1353, t1354, t1357);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            F.l112 = ((uint32_t)0ULL);
                                                            {
                                                                uint8_t t1358 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l111)));
                                                                uint8_t t1359 = (uint8_t)!t1358;
                                                                if (t1359) {
                                                                    {
                                                                        uint32_t t1360 = F.l94;
                                                                        uint64_t t1361 = (uint64_t)t1360;
                                                                        gm_tbil905j7kv47 t1362 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l111));
                                                                        gm_tbil905j7kv47 t1363;
                                                                        gm_f_from_u64_ud13q5v_sso7d0d((void *)&t1363, (void *)NULL, cx, NULL, t1361);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tbil905j7kv47 t1364;
                                                                        gm_f_rem_ib4l1vl_sso7d0d((void *)&t1364, (void *)NULL, cx, NULL, &t1362, &t1363);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tf5srh4mp4b3i t1365 = gm_f_to_u64_m01t1da(&t1364);
                                                                        F.l190 = t1365;
                                                                    }
                                                                    uint8_t t1366 = (uint8_t)((((uint8_t *)&F.l190))[8] != 0);
                                                                    if (t1366) {
                                                                        uint64_t t1367 = GM_LD(uint64_t, ((uint8_t *)&F.l190));
                                                                        F.l189 = t1367;
                                                                    } else {
                                                                        F.l189 = ((uint64_t)0ULL);
                                                                    }
                                                                    uint64_t t1368 = F.l189;
                                                                    uint32_t t1369 = (uint32_t)t1368;
                                                                    F.l112 = t1369;
                                                                }
                                                            }
                                                            gm_t15hmfia7l7vj t1370 = F.l1;
                                                            uint8_t t1371 = GM_LD(uint8_t, (((uint8_t *)&t1370) + 0));
                                                            uint8_t t1372 = (uint8_t)((t1371 == ((uint8_t)34ULL)));
                                                            gm_t15hmfia7l7vj t1373;
                                                            GM_ST(uint8_t, (uint8_t *)&t1373 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t1373 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1373 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1373 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t1373 + 0), ((uint8_t)34ULL));
                                                            if (t1372) {
                                                                uint32_t t1374 = F.l94;
                                                                uint32_t t1375 = F.l112;
                                                                uint32_t x1378 = t1374;
                                                                uint32_t r1376 = (uint32_t)(x1378 - t1375); bool o1377 = r1376 > x1378;
                                                                if (o1377) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 280, 43);
                                                                uint32_t t1379 = r1376;
                                                                uint32_t t1380 = F.l94;
                                                                if (t1380 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 280, 42);
                                                                uint32_t t1381 = (uint32_t)(t1379 % t1380);
                                                                F.l112 = t1381;
                                                            }
                                                            F.l114 = ((uint32_t)0ULL);
                                                            uint32_t t1382 = F.l94;
                                                            F.l113 = t1382;
                                                            {
                                                                for (;;) {
                                                                    uint32_t t1384 = F.l114;
                                                                    uint32_t t1385 = F.l113;
                                                                    uint8_t t1386 = (t1384 < t1385);
                                                                    if (!t1386) {
                                                                        goto gm_lb200;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t1387 = F.l114;
                                                                                F.l115 = t1387;
                                                                                gm_closure t1388 = F.l96;
                                                                                uint32_t t1389 = F.l115;
                                                                                gm_closure t1390 = t1388;
                                                                                gm_node *ccx1391 = t1390.cx;
                                                                                void * t1392 = t1390.code;
                                                                                uint8_t t1393;
                                                                                if (GM_PTR_TAGGED(t1392)) {
                                                                                    t1393 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1392))(t1389);
                                                                                } else {
                                                                                    t1393 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1392)(t1390.env, ccx1391, NULL, t1389);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll1383;
                                                                                }
                                                                                if (t1393) {
                                                                                    unsigned __int128 t1394 = F.l97;
                                                                                    uint32_t t1395 = F.l115;
                                                                                    uint32_t t1396 = F.l112;
                                                                                    uint32_t r1397; bool o1398 = __builtin_add_overflow(t1395, t1396, &r1397);
                                                                                    if (o1398) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 283, 59);
                                                                                    uint32_t t1399 = r1397;
                                                                                    uint32_t t1400 = F.l94;
                                                                                    if (t1400 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 283, 58);
                                                                                    uint32_t t1401 = (uint32_t)(t1399 % t1400);
                                                                                    unsigned __int128 t1402 = (unsigned __int128)t1401;
                                                                                    unsigned __int128 n1403 = (unsigned __int128)t1402;
                                                                                    if (n1403 >= 128) gm_trap_shift((uint64_t)n1403, "u128", gm_srcicq0s9qknrke, 283, 42);
                                                                                    unsigned __int128 r1404 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1403);
                                                                                    bool o1405 = (unsigned __int128)(r1404 >> (int)n1403) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                                    if (o1405) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 283, 42);
                                                                                    unsigned __int128 t1406 = r1404;
                                                                                    unsigned __int128 t1407 = (unsigned __int128)(t1394 | t1406);
                                                                                    F.l97 = t1407;
                                                                                }
                                                                                goto gm_lb203;
                                                                            }
gm_lb204:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 282, 21);
                                                                        }
gm_lb203:;
                                                                    }
gm_lb202:;
                                                                    uint32_t t1408 = F.l114;
                                                                    uint32_t t1409 = (uint32_t)((uint32_t)t1408 + (uint32_t)((uint32_t)1ULL));
                                                                    F.l114 = t1409;
                                                                }
                                                            }
                                                            goto gm_ls1410;
gm_ll1383:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb200; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb202; }
                                                            }
                                                            goto gm_lad;
gm_ls1410:;
gm_lb200:;
                                                            goto gm_lb198;
                                                        }
gm_lb199:;
                                                        {
                                                            void * t1411 = F.l0;
                                                            gm_tl874t2atnlh3 t1412 = F.l5;
                                                            gm_b16_8 t1413;
                                                            GM_ST(void *, (uint8_t *)&t1413, (void *)(gm_sv7lsha1e0i8r));
                                                            GM_ST(uintptr_t, (uint8_t *)&t1413 + 8, (uintptr_t)(12));
                                                            gm_t39uai1ajk3qv t1414;
                                                            gm_f_unsupported_2seq49l((void *)&t1414, t1411, GM_CONV(gm_cseahvg8v7p0vs, t1412), t1413);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1414);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb198:;
                                                    goto gm_lb170;
                                                }
gm_lb197:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 250, 13);
                                            }
                                        }
gm_lb170:;
                                        void * t1415 = F.l0;
                                        unsigned __int128 t1416 = F.l97;
                                        gm_t88rcucg1b7uk t1417 = F.l11;
                                        unsigned __int128 t1418 = gm_f_wrap_bt8r149(t1415, t1416, GM_CONV(gm_csguankko4lmhd, t1417));
                                        gm_t6evimt84lndq t1419;
                                        GM_ST(uint8_t, (uint8_t *)&t1419 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t1419 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t1419 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1419 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1419 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1419 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t1419 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t1419 + 16), t1418);
                                        memset(&F.l188, 0, sizeof F.l188);
                                        ((uint8_t *)&F.l188)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l188 + 16), t1419);
                                        goto gm_lb168;
                                    }
                                }
gm_lb169:;
                                void * t1420 = F.l0;
                                gm_tl874t2atnlh3 t1421 = F.l5;
                                gm_b16_8 t1422;
                                GM_ST(void *, (uint8_t *)&t1422, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1422 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1423;
                                gm_f_unsupported_2seq49l((void *)&t1423, t1420, GM_CONV(gm_cseahvg8v7p0vs, t1421), t1422);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1423);
                                goto gm_fdone;
                                F.l188 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
                        }
gm_lb168:;
                        memmove(((uint8_t *)&F.l125), ((uint8_t *)&F.l188), 112);
                        goto gm_lb7;
                    }
                }
gm_lb159:;
            }
            switch (gm_c_builtin_psq6ql3_sso7d0d_1424(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
        }
gm_lb7:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l125), 112);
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
