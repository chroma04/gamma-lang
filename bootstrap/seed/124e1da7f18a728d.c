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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cp0utnbgndu_t;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t pe[3]; } gm_tilqfqdpj446h;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; uint64_t f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t f6; uint8_t pe[4]; } gm_t0o0svomecjg6;
typedef struct { gm_t9805qtonbsag f0; void * f1; } gm_t12ib7gg43lh0;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tbl8il92l97ut f0; uint8_t f1; uint8_t pe[7]; } gm_t5lf9i3n1r3co;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; } gm_thervm8j23qet;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tilqfqdpj446h) == 12 && _Alignof(gm_tilqfqdpj446h) == 4 && offsetof(gm_tilqfqdpj446h, f0) == 0 && offsetof(gm_tilqfqdpj446h, f1) == 4 && offsetof(gm_tilqfqdpj446h, f2) == 8, "layout of `(dst: u32, f: u32, second: bool)`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; gm_b16_8 f4; uint32_t f5; uint8_t p6[4]; gm_b16_8 f6; uint32_t f7; uint32_t f8; } gm_tnqqhluv9c9pn;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; gm_t9805qtonbsag f3; } gm_tp4rm55bg84ue;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_trt0mvq732stt;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t0o0svomecjg6) == 32 && _Alignof(gm_t0o0svomecjg6) == 8 && offsetof(gm_t0o0svomecjg6, f0) == 0 && offsetof(gm_t0o0svomecjg6, f1) == 8 && offsetof(gm_t0o0svomecjg6, f2) == 16 && offsetof(gm_t0o0svomecjg6, f3) == 24 && offsetof(gm_t0o0svomecjg6, f4) == 25 && offsetof(gm_t0o0svomecjg6, f5) == 26 && offsetof(gm_t0o0svomecjg6, f6) == 27, "layout of `Local`");
_Static_assert(sizeof(gm_t12ib7gg43lh0) == 16 && _Alignof(gm_t12ib7gg43lh0) == 8 && offsetof(gm_t12ib7gg43lh0, f0) == 0 && offsetof(gm_t12ib7gg43lh0, f1) == 8, "layout of `(dst: ?u32, expr: ^Expr)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t5lf9i3n1r3co) == 24 && _Alignof(gm_t5lf9i3n1r3co) == 8 && offsetof(gm_t5lf9i3n1r3co, f0) == 0 && offsetof(gm_t5lf9i3n1r3co, f1) == 16, "layout of `?(e: ^const Expr, l: u32)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { gm_tp4rm55bg84ue f0; uint8_t f1; uint8_t pe[3]; } gm_t7isn7qnmqh8i;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tdgfduqjheqdm f0; uint8_t f1; uint8_t pe[7]; } gm_tdn4erebgflsv;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_thervm8j23qet) == 24 && _Alignof(gm_thervm8j23qet) == 8 && offsetof(gm_thervm8j23qet, f0) == 0 && offsetof(gm_thervm8j23qet, f1) == 8, "layout of `(is_err: bool, body: []Inst)`");
typedef struct { void * f0; gm_trqfvmjtt4sij f1; } gm_tig4i22alq15r;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; uint32_t f5; uint8_t p6[4]; gm_trqfvmjtt4sij f6; uint32_t f7; uint8_t p8[4]; gm_trqfvmjtt4sij f8; uint32_t f9; uint8_t p10[4]; gm_t5lf9i3n1r3co f10; uint8_t f11; uint8_t pe[7]; } gm_tl905bk085r8i;
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tnqqhluv9c9pn) == 96 && _Alignof(gm_tnqqhluv9c9pn) == 8 && offsetof(gm_tnqqhluv9c9pn, f0) == 0 && offsetof(gm_tnqqhluv9c9pn, f1) == 8 && offsetof(gm_tnqqhluv9c9pn, f2) == 24 && offsetof(gm_tnqqhluv9c9pn, f3) == 40 && offsetof(gm_tnqqhluv9c9pn, f4) == 48 && offsetof(gm_tnqqhluv9c9pn, f5) == 64 && offsetof(gm_tnqqhluv9c9pn, f6) == 72 && offsetof(gm_tnqqhluv9c9pn, f7) == 88 && offsetof(gm_tnqqhluv9c9pn, f8) == 92, "layout of `Func`");
_Static_assert(sizeof(gm_tp4rm55bg84ue) == 20 && _Alignof(gm_tp4rm55bg84ue) == 4 && offsetof(gm_tp4rm55bg84ue, f0) == 0 && offsetof(gm_tp4rm55bg84ue, f1) == 4 && offsetof(gm_tp4rm55bg84ue, f2) == 8 && offsetof(gm_tp4rm55bg84ue, f3) == 12, "layout of `LoopLabels`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
typedef struct { gm_t9805qtonbsag f0; gm_t15hmfia7l7vj f1; uint8_t p2[4]; gm_b16_8 f2; } gm_tqkqc96a8t66p;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_trt0mvq732stt) == 32 && _Alignof(gm_trt0mvq732stt) == 8 && offsetof(gm_trt0mvq732stt, f0) == 0 && offsetof(gm_trt0mvq732stt, f1) == 8 && offsetof(gm_trt0mvq732stt, f2) == 24, "layout of `(dst: u32, bytes: string, c: bool)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
typedef struct { uint64_t f0; gm_tmb01slovb6mb f1; } gm_tv6kfc58ckdtk;
typedef struct { uint32_t f0; gm_ts6oqppjh0ba3 f1; uint8_t p2[10]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_t1ctgp8j1v2as;
typedef struct { gm_t7b7esi3n9r90 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t1s3s9ds8udn4;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
typedef struct { uint32_t f0; gm_tmn7n0n9raou5 f1; uint8_t p2[4]; gm_t7b7esi3n9r90 f2; } gm_t5hdm76ui2uro;
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7isn7qnmqh8i) == 24 && _Alignof(gm_t7isn7qnmqh8i) == 4 && offsetof(gm_t7isn7qnmqh8i, f0) == 0 && offsetof(gm_t7isn7qnmqh8i, f1) == 20, "layout of `?LoopLabels`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t p3[12]; gm_t7b7esi3n9r90 f3; } gm_t8rrrcunvsibs;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; } gm_tbto4k5jg9fve;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t pe[12]; } gm_tcpisgbff1dqv;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdn4erebgflsv) == 72 && _Alignof(gm_tdn4erebgflsv) == 8 && offsetof(gm_tdn4erebgflsv, f0) == 0 && offsetof(gm_tdn4erebgflsv, f1) == 64, "layout of `?FnDef`");
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint8_t pe[8]; } gm_tejc6vv5sqno9;
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; uint8_t f4; uint8_t p5[7]; uint64_t f5; } gm_tgroihbjsmdvm;
_Static_assert(sizeof(gm_tig4i22alq15r) == 48 && _Alignof(gm_tig4i22alq15r) == 8 && offsetof(gm_tig4i22alq15r, f0) == 0 && offsetof(gm_tig4i22alq15r, f1) == 8, "layout of `Ctx`");
_Static_assert(sizeof(gm_tl905bk085r8i) == 272 && _Alignof(gm_tl905bk085r8i) == 8 && offsetof(gm_tl905bk085r8i, f0) == 0 && offsetof(gm_tl905bk085r8i, f1) == 8 && offsetof(gm_tl905bk085r8i, f2) == 16 && offsetof(gm_tl905bk085r8i, f3) == 56 && offsetof(gm_tl905bk085r8i, f4) == 96 && offsetof(gm_tl905bk085r8i, f5) == 136 && offsetof(gm_tl905bk085r8i, f6) == 144 && offsetof(gm_tl905bk085r8i, f7) == 184 && offsetof(gm_tl905bk085r8i, f8) == 192 && offsetof(gm_tl905bk085r8i, f9) == 232 && offsetof(gm_tl905bk085r8i, f10) == 240 && offsetof(gm_tl905bk085r8i, f11) == 264, "layout of `Lw`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tqkqc96a8t66p) == 40 && _Alignof(gm_tqkqc96a8t66p) == 8 && offsetof(gm_tqkqc96a8t66p, f0) == 0 && offsetof(gm_tqkqc96a8t66p, f1) == 8 && offsetof(gm_tqkqc96a8t66p, f2) == 24, "layout of `(dst: ?u32, op: Builtin, args: []Value)`");
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_tr6ll1dg9imrl;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
_Static_assert(sizeof(gm_tv6kfc58ckdtk) == 48 && _Alignof(gm_tv6kfc58ckdtk) == 8 && offsetof(gm_tv6kfc58ckdtk, f0) == 0 && offsetof(gm_tv6kfc58ckdtk, f1) == 8, "layout of `(usize, LocalDecl)`");
typedef struct { gm_t9805qtonbsag f0; uint8_t p1[8]; gm_tllthq21h2f0k f1; gm_b16_8 f2; } gm_t116nudii5c54;
_Static_assert(sizeof(gm_t1ctgp8j1v2as) == 112 && _Alignof(gm_t1ctgp8j1v2as) == 16 && offsetof(gm_t1ctgp8j1v2as, f0) == 0 && offsetof(gm_t1ctgp8j1v2as, f1) == 4 && offsetof(gm_t1ctgp8j1v2as, f2) == 16 && offsetof(gm_t1ctgp8j1v2as, f3) == 64, "layout of `(dst: u32, op: BinOp, a: Value, b: Value)`");
_Static_assert(sizeof(gm_t1s3s9ds8udn4) == 80 && _Alignof(gm_t1s3s9ds8udn4) == 16 && offsetof(gm_t1s3s9ds8udn4, f0) == 0 && offsetof(gm_t1s3s9ds8udn4, f1) == 48 && offsetof(gm_t1s3s9ds8udn4, f2) == 64, "layout of `(cond: Value, then: []Inst, else_: []Inst)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t3349g713hmcr;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint32_t f2; uint8_t pe[4]; } gm_t4j77n1ssj077;
_Static_assert(sizeof(gm_t592joge1j4uv) == 64 && _Alignof(gm_t592joge1j4uv) == 16 && offsetof(gm_t592joge1j4uv, f0) == 0 && offsetof(gm_t592joge1j4uv, f1) == 48, "layout of `(index: Value, size: u64)`");
_Static_assert(sizeof(gm_t5hdm76ui2uro) == 64 && _Alignof(gm_t5hdm76ui2uro) == 16 && offsetof(gm_t5hdm76ui2uro, f0) == 0 && offsetof(gm_t5hdm76ui2uro, f1) == 4 && offsetof(gm_t5hdm76ui2uro, f2) == 16, "layout of `(dst: u32, kind: Coercion, v: Value)`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
typedef struct { gm_tlg23kb3oj23s f0; uint8_t p1[8]; gm_t7b7esi3n9r90 f1; } gm_t6fp3q71vjrmk;
typedef struct { gm_t7b7esi3n9r90 f0; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t6j9ipvj0d6k5;
typedef struct { gm_t7pnmbsgd9mnq f0; gm_tf8kfhcnval78 f1; } gm_t7dcjsiqi95h3;
_Static_assert(sizeof(gm_t8rrrcunvsibs) == 128 && _Alignof(gm_t8rrrcunvsibs) == 16 && offsetof(gm_t8rrrcunvsibs, f0) == 0 && offsetof(gm_t8rrrcunvsibs, f1) == 16 && offsetof(gm_t8rrrcunvsibs, f2) == 64 && offsetof(gm_t8rrrcunvsibs, f3) == 80, "layout of `(dst: u32, whole: Value, index: u32, v: Value)`");
_Static_assert(sizeof(gm_t9i04n6j2d1gi) == 64 && _Alignof(gm_t9i04n6j2d1gi) == 16 && offsetof(gm_t9i04n6j2d1gi, f0) == 0 && offsetof(gm_t9i04n6j2d1gi, f1) == 16, "layout of `Sink`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tbto4k5jg9fve) == 64 && _Alignof(gm_tbto4k5jg9fve) == 16 && offsetof(gm_tbto4k5jg9fve, f0) == 0 && offsetof(gm_tbto4k5jg9fve, f1) == 4 && offsetof(gm_tbto4k5jg9fve, f2) == 16, "layout of `(dst: u32, op: UnOp, a: Value)`");
_Static_assert(sizeof(gm_tcpisgbff1dqv) == 80 && _Alignof(gm_tcpisgbff1dqv) == 16 && offsetof(gm_tcpisgbff1dqv, f0) == 0 && offsetof(gm_tcpisgbff1dqv, f1) == 16 && offsetof(gm_tcpisgbff1dqv, f2) == 64, "layout of `(dst: u32, v: Value, index: u32)`");
_Static_assert(sizeof(gm_tejc6vv5sqno9) == 64 && _Alignof(gm_tejc6vv5sqno9) == 16 && offsetof(gm_tejc6vv5sqno9, f0) == 0 && offsetof(gm_tejc6vv5sqno9, f1) == 48 && offsetof(gm_tejc6vv5sqno9, f2) == 52, "layout of `(cond: Value, negated: bool, label: u32)`");
_Static_assert(sizeof(gm_tf4lk4crue8vt) == 64 && _Alignof(gm_tf4lk4crue8vt) == 16 && offsetof(gm_tf4lk4crue8vt, f0) == 0 && offsetof(gm_tf4lk4crue8vt, f1) == 16, "layout of `(dst: u32, v: Value)`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
typedef struct { gm_tlg23kb3oj23s f0; uint8_t f1; uint8_t pe[7]; } gm_tfonjjajjj3jq;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tb31k5l794t7p v0; gm_t592joge1j4uv v1; gm_t592joge1j4uv v2; gm_tlcm4lvu3g1a8 v3; } f1; } gm_tfqmtuprvunod;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_tf8kfhcnval78 f2; } gm_tg85uffmq8b38;
_Static_assert(sizeof(gm_tgroihbjsmdvm) == 176 && _Alignof(gm_tgroihbjsmdvm) == 16 && offsetof(gm_tgroihbjsmdvm, f0) == 0 && offsetof(gm_tgroihbjsmdvm, f1) == 16 && offsetof(gm_tgroihbjsmdvm, f2) == 64 && offsetof(gm_tgroihbjsmdvm, f3) == 112 && offsetof(gm_tgroihbjsmdvm, f4) == 160 && offsetof(gm_tgroihbjsmdvm, f5) == 168, "layout of `(dst: u32, ptr: Value, lo: Value, hi: Value, inclusive: bool, size: u64)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; gm_tf8kfhcnval78 f2; uint8_t f3; uint8_t pe[15]; } gm_thvv7nb91atip;
typedef struct { gm_t9i04n6j2d1gi f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_tf8kfhcnval78 f4; } gm_tihh2qes0hpd4;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tf4lk4crue8vt v1; gm_tmvmieab1acso v2; } f1; } gm_tkgci6o4gktbf;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
_Static_assert(sizeof(gm_tllthq21h2f0k) == 64 && _Alignof(gm_tllthq21h2f0k) == 16 && offsetof(gm_tllthq21h2f0k, f0) == 0 && offsetof(gm_tllthq21h2f0k, f1) == 16, "layout of `Callee`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; } gm_tlpcrb3vu6o2d;
_Static_assert(sizeof(gm_tmvmieab1acso) == 64 && _Alignof(gm_tmvmieab1acso) == 16 && offsetof(gm_tmvmieab1acso, f0) == 0 && offsetof(gm_tmvmieab1acso, f1) == 16, "layout of `(decls: []u32, v: Value)`");
_Static_assert(sizeof(gm_tr6ll1dg9imrl) == 112 && _Alignof(gm_tr6ll1dg9imrl) == 16 && offsetof(gm_tr6ll1dg9imrl, f0) == 0 && offsetof(gm_tr6ll1dg9imrl, f1) == 4 && offsetof(gm_tr6ll1dg9imrl, f2) == 16 && offsetof(gm_tr6ll1dg9imrl, f3) == 64, "layout of `(dst: u32, negated: bool, a: Value, b: Value)`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; uint8_t p3[8]; gm_tf8kfhcnval78 f3; gm_b16_8 f4; } gm_tvdggnhat0k99;
typedef struct { uint32_t f0; uint32_t f1; uint8_t p2[8]; gm_tf8kfhcnval78 f2; } gm_tvv8lnu6a3ppj;
_Static_assert(sizeof(gm_t116nudii5c54) == 96 && _Alignof(gm_t116nudii5c54) == 16 && offsetof(gm_t116nudii5c54, f0) == 0 && offsetof(gm_t116nudii5c54, f1) == 16 && offsetof(gm_t116nudii5c54, f2) == 80, "layout of `(dst: ?u32, callee: Callee, args: []Value)`");
_Static_assert(sizeof(gm_t3349g713hmcr) == 72 && _Alignof(gm_t3349g713hmcr) == 8 && offsetof(gm_t3349g713hmcr, f0) == 0 && offsetof(gm_t3349g713hmcr, f1) == 8 && offsetof(gm_t3349g713hmcr, f2) == 64, "layout of `(dst: u32, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t4j77n1ssj077) == 72 && _Alignof(gm_t4j77n1ssj077) == 8 && offsetof(gm_t4j77n1ssj077, f0) == 0 && offsetof(gm_t4j77n1ssj077, f1) == 8 && offsetof(gm_t4j77n1ssj077, f2) == 64, "layout of `(dst: u32, place: Place, variant: u32)`");
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_t6fp3q71vjrmk) == 112 && _Alignof(gm_t6fp3q71vjrmk) == 16 && offsetof(gm_t6fp3q71vjrmk, f0) == 0 && offsetof(gm_t6fp3q71vjrmk, f1) == 64, "layout of `(place: Place, v: Value)`");
_Static_assert(sizeof(gm_t6j9ipvj0d6k5) == 112 && _Alignof(gm_t6j9ipvj0d6k5) == 16 && offsetof(gm_t6j9ipvj0d6k5, f0) == 0 && offsetof(gm_t6j9ipvj0d6k5, f1) == 48 && offsetof(gm_t6j9ipvj0d6k5, f2) == 104, "layout of `(present: Value, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t7dcjsiqi95h3) == 80 && _Alignof(gm_t7dcjsiqi95h3) == 16 && offsetof(gm_t7dcjsiqi95h3, f0) == 0 && offsetof(gm_t7dcjsiqi95h3, f1) == 16, "layout of `(kind: Exit, v: ?Value)`");
_Static_assert(sizeof(gm_tfonjjajjj3jq) == 64 && _Alignof(gm_tfonjjajjj3jq) == 8 && offsetof(gm_tfonjjajjj3jq, f0) == 0 && offsetof(gm_tfonjjajjj3jq, f1) == 56, "layout of `?Place`");
_Static_assert(sizeof(gm_tfqmtuprvunod) == 80 && _Alignof(gm_tfqmtuprvunod) == 16 && offsetof(gm_tfqmtuprvunod, f0) == 0 && offsetof(gm_tfqmtuprvunod, f1) == 16, "layout of `Proj`");
_Static_assert(sizeof(gm_tg85uffmq8b38) == 80 && _Alignof(gm_tg85uffmq8b38) == 16 && offsetof(gm_tg85uffmq8b38, f0) == 0 && offsetof(gm_tg85uffmq8b38, f1) == 4 && offsetof(gm_tg85uffmq8b38, f2) == 16, "layout of `(dst: u32, kind: Wrap, v: ?Value)`");
_Static_assert(sizeof(gm_thvv7nb91atip) == 176 && _Alignof(gm_thvv7nb91atip) == 16 && offsetof(gm_thvv7nb91atip, f0) == 0 && offsetof(gm_thvv7nb91atip, f1) == 48 && offsetof(gm_thvv7nb91atip, f2) == 96 && offsetof(gm_thvv7nb91atip, f3) == 160, "layout of `(lo: Value, hi: Value, len: ?Value, inclusive: bool)`");
_Static_assert(sizeof(gm_tihh2qes0hpd4) == 176 && _Alignof(gm_tihh2qes0hpd4) == 16 && offsetof(gm_tihh2qes0hpd4, f0) == 0 && offsetof(gm_tihh2qes0hpd4, f1) == 64 && offsetof(gm_tihh2qes0hpd4, f2) == 80 && offsetof(gm_tihh2qes0hpd4, f3) == 96 && offsetof(gm_tihh2qes0hpd4, f4) == 112, "layout of `(sink: Sink, pieces: []const string, specs: []const FmtSpec, args: []Value, table: ?Value)`");
_Static_assert(sizeof(gm_tkgci6o4gktbf) == 80 && _Alignof(gm_tkgci6o4gktbf) == 16 && offsetof(gm_tkgci6o4gktbf, f0) == 0 && offsetof(gm_tkgci6o4gktbf, f1) == 16, "layout of `Handler`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tthvfhsvm2g0s v0; gm_thvv7nb91atip v1; gm_t6j9ipvj0d6k5 v2; } f1; } gm_tkj0hg83g38nr;
_Static_assert(sizeof(gm_tlpcrb3vu6o2d) == 64 && _Alignof(gm_tlpcrb3vu6o2d) == 8 && offsetof(gm_tlpcrb3vu6o2d, f0) == 0 && offsetof(gm_tlpcrb3vu6o2d, f1) == 8, "layout of `(dst: u32, place: Place)`");
_Static_assert(sizeof(gm_tvdggnhat0k99) == 112 && _Alignof(gm_tvdggnhat0k99) == 16 && offsetof(gm_tvdggnhat0k99, f0) == 0 && offsetof(gm_tvdggnhat0k99, f1) == 4 && offsetof(gm_tvdggnhat0k99, f2) == 8 && offsetof(gm_tvdggnhat0k99, f3) == 32 && offsetof(gm_tvdggnhat0k99, f4) == 96, "layout of `(label: u32, tir_label: u32, install: []Inst, on: ?Value, body: []Inst)`");
_Static_assert(sizeof(gm_tvv8lnu6a3ppj) == 80 && _Alignof(gm_tvv8lnu6a3ppj) == 16 && offsetof(gm_tvv8lnu6a3ppj, f0) == 0 && offsetof(gm_tvv8lnu6a3ppj, f1) == 4 && offsetof(gm_tvv8lnu6a3ppj, f2) == 16, "layout of `(dst: u32, variant: u32, payload: ?Value)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tf4lk4crue8vt v0; gm_tlpcrb3vu6o2d v1; gm_tlpcrb3vu6o2d v2; gm_t1ctgp8j1v2as v3; gm_tbto4k5jg9fve v4; gm_tr6ll1dg9imrl v5; gm_t5hdm76ui2uro v6; gm_tqkqc96a8t66p v7; gm_t116nudii5c54 v8; gm_tiilmfd16v3fc v9; gm_trt0mvq732stt v10; gm_tf4lk4crue8vt v11; gm_tgroihbjsmdvm v12; gm_tihh2qes0hpd4 v13; gm_tvv8lnu6a3ppj v14; gm_tg85uffmq8b38 v15; gm_tilqfqdpj446h v16; gm_tcc1rq4n1avb2 v17; gm_tcc1rq4n1avb2 v18; gm_ttggq7ng4kp3p v19; gm_tr6ll1dg9imrl v20; gm_tcpisgbff1dqv v21; gm_t8rrrcunvsibs v22; gm_t3349g713hmcr v23; gm_t4j77n1ssj077 v24; gm_t6fp3q71vjrmk v25; gm_tkj0hg83g38nr v26; gm_tiilmfd16v3fc v27; gm_tiilmfd16v3fc v28; gm_t1s3s9ds8udn4 v29; uint32_t v30; gm_tejc6vv5sqno9 v31; gm_tf8kfhcnval78 v32; gm_thervm8j23qet v33; gm_t7b7esi3n9r90 v34; gm_tf8kfhcnval78 v35; gm_b16_8 v36; gm_tvdggnhat0k99 v37; gm_tkgci6o4gktbf v38; gm_t7dcjsiqi95h3 v39; gm_tthvfhsvm2g0s v40; gm_t7b7esi3n9r90 v41; uint32_t v42; gm_t12ib7gg43lh0 v43; } f1; } gm_t9i5p4vfocfbn;
_Static_assert(sizeof(gm_tkj0hg83g38nr) == 192 && _Alignof(gm_tkj0hg83g38nr) == 16 && offsetof(gm_tkj0hg83g38nr, f0) == 0 && offsetof(gm_tkj0hg83g38nr, f1) == 16, "layout of `Check`");
_Static_assert(sizeof(gm_t9i5p4vfocfbn) == 208 && _Alignof(gm_t9i5p4vfocfbn) == 16 && offsetof(gm_t9i5p4vfocfbn, f0) == 0 && offsetof(gm_t9i5p4vfocfbn, f1) == 16, "layout of `Op`");
typedef struct { gm_t9i5p4vfocfbn f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tubqsdh4i3i0g;
_Static_assert(sizeof(gm_tubqsdh4i3i0g) == 224 && _Alignof(gm_tubqsdh4i3i0g) == 16 && offsetof(gm_tubqsdh4i3i0g, f0) == 0 && offsetof(gm_tubqsdh4i3i0g, f1) == 208, "layout of `Inst`");
struct gm_fr_assert__nol4kp3 {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_b16_8 l2; /* args */
    gm_b0_1 ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_bits_field_cdqu5on {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_check_bounds_6f9s0q1 {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* index */
    gm_t7b7esi3n9r90 l2; /* len */
    gm_b0_1 ret;
};
struct gm_fr_const_fn_dkpfs93 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_const_word_jjfe4s1 {
    gm_frame h;
    gm_tf8kfhcnval78 ret;
};
struct gm_fr_context_l4fgtfp {
    gm_frame h;
    gm_tig4i22alq15r l1; /* cx */
    gm_tig4i22alq15r ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_def_of_m512sbu {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* d */
    gm_tdgfduqjheqdm ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_diverges_p3okmol {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_emit_q94msgt {
    gm_frame h;
    gm_t9i5p4vfocfbn l1; /* op */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_4g9am13 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d1l4euh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fooqdot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hh33a3d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_i0ticdn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_uvn29bg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_escape_avsr9t6 {
    gm_frame h;
    void * l0; /* lw */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_expr_tp86bm9 {
    gm_frame h;
    gm_tbil905j7kv47 l3; /* i */
    gm_t7b7esi3n9r90 l9; /* v */
    gm_tlg23kb3oj23s l15; /* p */
    gm_t7b7esi3n9r90 l22; /* v */
    gm_t7b7esi3n9r90 l28; /* a */
    gm_t7b7esi3n9r90 l29; /* b */
    gm_t7b7esi3n9r90 l33; /* a */
    gm_t7b7esi3n9r90 l34; /* b */
    gm_t7b7esi3n9r90 l36; /* a */
    gm_t710lsrq1m8gk l37; /* w */
    gm_t9i04n6j2d1gi l42; /* sink */
    gm_tf8kfhcnval78 l43; /* table */
    gm_t7b7esi3n9r90 l48; /* w */
    gm_t7b7esi3n9r90 l51; /* w */
    gm_t7b7esi3n9r90 l57; /* whole */
    gm_tlg23kb3oj23s l59; /* p */
    gm_tlg23kb3oj23s l61; /* p */
    gm_tlg23kb3oj23s l63; /* p */
    gm_tlg23kb3oj23s l65; /* p */
    gm_t7b7esi3n9r90 l75; /* a */
    gm_t7b7esi3n9r90 l80; /* a */
    gm_t7b7esi3n9r90 l81; /* b */
    gm_t7b7esi3n9r90 l86; /* a */
    gm_t7b7esi3n9r90 l87; /* b */
    gm_t7b7esi3n9r90 l94; /* v */
    gm_tsth9qu1dv0g3 l100; /* callee */
    gm_tllthq21h2f0k l106; /* c */
    gm_tf8kfhcnval78 l114; /* payload */
    gm_t7b7esi3n9r90 l118; /* v */
    gm_t710lsrq1m8gk l122; /* x */
    gm_tf8kfhcnval78 l124; /* v */
    gm_t7b7esi3n9r90 l126; /* val */
    gm_t7b7esi3n9r90 l130; /* val */
    gm_t7b7esi3n9r90 l136; /* v */
    gm_tf8kfhcnval78 l137; /* val */
    gm_t7b7esi3n9r90 l139; /* v */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_exprs_r7m130e {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_extend_vbdqifj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_float_value_o4b87lc {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_fn_24nvriq {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* c */
    gm_b0_1 ret;
};
struct gm_fr_fn_7esd1bh {
    gm_frame h;
    gm_tf8kfhcnval78 l0; /* msg */
    gm_b0_1 ret;
};
struct gm_fr_fn_7n9e1gg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_7u7ff0f {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* at */
    gm_t7b7esi3n9r90 l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_cr10fsl {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* b */
    gm_b0_1 ret;
};
struct gm_fr_fn_ilvs9k8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_j96r63t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ldrqubm {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* w */
    gm_b0_1 ret;
};
struct gm_fr_fn_qp0voj9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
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
struct gm_fr_get_d0bmskj {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_t15hmfia7l7vj l2; /* op */
    void * l4; /* s */
    gm_t88rcucg1b7uk l6; /* inner */
    gm_t88rcucg1b7uk l7; /* elem */
    uint64_t l9; /* esz */
    gm_tlg23kb3oj23s l11; /* seq */
    gm_t9805qtonbsag l12; /* ptr */
    gm_t7b7esi3n9r90 l13; /* len */
    gm_tlg23kb3oj23s l17; /* p */
    gm_t7b7esi3n9r90 l19; /* i */
    uint32_t l21; /* res */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_in_temp_t7gs0ds {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    uint32_t ret;
};
struct gm_fr_index_place_3gfu5dn {
    gm_frame h;
    gm_tlg23kb3oj23s l10; /* p */
    gm_t7b7esi3n9r90 l11; /* i */
    gm_tlg23kb3oj23s l14; /* p */
    gm_t7b7esi3n9r90 l15; /* ptr */
    gm_t7b7esi3n9r90 l16; /* len */
    gm_t7b7esi3n9r90 l17; /* i */
    gm_t7b7esi3n9r90 l19; /* ptr */
    gm_t7b7esi3n9r90 l20; /* i */
    gm_t7b7esi3n9r90 l24; /* ptr */
    gm_t7b7esi3n9r90 l25; /* i */
    gm_tfonjjajjj3jq ret;
};
struct gm_fr_int_bits_6bio9a8 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_is_bits_pbijkuf {
    gm_frame h;
    gm_tpautr4br7h3l l3; /* def */
    uint8_t ret;
};
struct gm_fr_is_place_expr_6llket3 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_label_3373lil {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_list_0202sdh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_0ngbo25 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_a3ut5mo {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_gaq8h4q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hft9rao {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rb5mlsd {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_urufktd {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_load_go4fgkp {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* p */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_local_place_qnf3mb2 {
    gm_frame h;
    gm_tlg23kb3oj23s ret;
};
struct gm_fr_local_target_vvq8lnf {
    gm_frame h;
    gm_t7isn7qnmqh8i ret;
};
struct gm_fr_logic_9o6bp90 {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    uint8_t l2; /* is_and */
    void * l4; /* r */
    uint32_t l5; /* res */
    gm_t7b7esi3n9r90 l6; /* a */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_lower_rh7s5j6 {
    gm_frame h;
    gm_tdgfduqjheqdm l3; /* def */
    gm_tl905bk085r8i l4; /* lw */
    gm_tmb01slovb6mb l8; /* l */
    gm_t7b7esi3n9r90 l12; /* v */
    gm_tnqqhluv9c9pn l13; /* func */
    gm_tnqqhluv9c9pn ret;
};
struct gm_fr_mark_addressed_t8qojin {
    gm_frame h;
    gm_tfqmtuprvunod l5; /* x */
    gm_b0_1 ret;
};
struct gm_fr_mark_captured_lpp77bm {
    gm_frame h;
    uint32_t l2; /* depth */
    gm_b16_8 l4; /* locals */
    gm_b0_1 ret;
};
struct gm_fr_mark_root_b973vvi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_one_n667r26 {
    gm_frame h;
    gm_tfqmtuprvunod l0; /* x */
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_operand_place_cdle4ls {
    gm_frame h;
    gm_t7b7esi3n9r90 l2; /* v */
    gm_tfonjjajjj3jq ret;
};
struct gm_fr_place_oohr45n {
    gm_frame h;
    gm_t7b7esi3n9r90 l10; /* p */
    gm_tlg23kb3oj23s l13; /* p */
    gm_tfonjjajjj3jq ret;
};
struct gm_fr_project_6hpd48e {
    gm_frame h;
    gm_tlg23kb3oj23s l0; /* p */
    gm_tfqmtuprvunod l1; /* x */
    gm_trqfvmjtt4sij l2; /* proj */
    gm_tlg23kb3oj23s ret;
};
struct gm_fr_ptr_size_lig81gu {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_0pgacsj {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kki5o6e {
    gm_frame h;
    gm_tfqmtuprvunod l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ql89qc9 {
    gm_frame h;
    gm_tubqsdh4i3i0g l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_u46i39f {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_u8i76or {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_region_q7ivn7p {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* saved */
    gm_b16_8 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5hl8984 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5l0p1mi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_q7kpg21 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_tsagih4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_result_of_9m0s9vd {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_synthetic_t3b2kd0 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_tag_unproven_qhdf1hb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_temp_lneuo24 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_to_f64_4avhrht {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ggopu3h {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_visit_terhk74 {
    gm_frame h;
    gm_closure l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_word_1sfojus {
    gm_frame h;
    gm_tf8kfhcnval78 ret;
};
struct gm_fr_zero_sln4lkh {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_bits_field_cdqu5on(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_block_iujbbjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_block_iujbbjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_fn_dkpfs93(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_fn_dkpfs93_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_context_l4fgtfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_context_l4fgtfp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_diverges_p3okmol(void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4g9am13(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d1l4euh(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fooqdot(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hh33a3d(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uvn29bg(void);
__attribute__((aligned(4))) void gm_f_escape_avsr9t6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_escape_avsr9t6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_expr_tp86bm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_expr_tp86bm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint16_t gm_f_f16_bits_2us9irg(double a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_float_value_o4b87lc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2);
__attribute__((aligned(4))) void gm_f_float_value_o4b87lc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_24nvriq(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_7esd1bh(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_7n9e1gg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_7u7ff0f(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_cr10fsl(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_ilvs9k8(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_ldrqubm(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_qp0voj9(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_get_d0bmskj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_get_d0bmskj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_get_mk00hfd(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
__attribute__((aligned(4))) void gm_f_if_expr_bsdi44h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_if_expr_bsdi44h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_int_bits_6bio9a8(const void * a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_bits_pbijkuf(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_place_expr_6llket3(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint32_t gm_f_label_3373lil(void * a0);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hft9rao(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hft9rao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_urufktd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_go4fgkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_load_go4fgkp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_local_place_qnf3mb2(void *gm_out, uint32_t a0);
__attribute__((aligned(4))) gm_tlg23kb3oj23s gm_f_local_place_qnf3mb2_c(uint32_t a0);
inline __attribute__((aligned(4))) void gm_f_local_target_vvq8lnf(void *gm_out, void * a0, gm_te9hrk0u35rev a1);
__attribute__((aligned(4))) void gm_f_logic_9o6bp90(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_logic_9o6bp90_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_loop_labels_uvqimfl(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_mark_addressed_t8qojin(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_mark_captured_lpp77bm(void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) void gm_f_mark_root_b973vvi(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_match_expr_rfas5u2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_match_expr_rfas5u2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_operand_place_cdle4ls(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_operand_place_cdle4ls_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_pack_ieee_sssgvfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, uint32_t a2, int64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_payload_off_o6q9s7n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_payload_off_o6q9s7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_place_oohr45n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_place_oohr45n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_project_6hpd48e(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_project_6hpd48e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_of_9m0s9vd(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_root_local_40frg7f(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) void gm_f_slice_dup5j25(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_slice_dup5j25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_tag_unproven_qhdf1hb(void * a0, gm_tnnjeerolos0a a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_word_1sfojus(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_word_1sfojus_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline __attribute__((aligned(4))) void gm_f_zero_sln4lkh(void *gm_out, gm_csguankko4lmhd a0);
__attribute__((aligned(4))) gm_t7b7esi3n9r90 gm_f_zero_sln4lkh_c(gm_csguankko4lmhd a0);
extern const gm_cp0utnbgndu_t gm_cp0utnbgndu[1] __attribute__((aligned(8)));
extern const uint8_t gm_s6bmkes68nfio[5];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src273937kcgkuc[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srccujoh2vgr9aq[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcrgc9bkquf6nr[];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_assert__nol4kp3 F;
    gm_b16_8 gm_l3; /* body */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    void * t2 = F.l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_24nvriq, (void *)&F.h, cx});
    gm_b16_8 t4 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t4;
    void * t5 = F.l0;
    gm_b16_8 t6 = gm_l3;
    void * t7 = F.l1;
    gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
    gm_t9i5p4vfocfbn t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t6);
    gm_b0_1 t10 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t5, &t9, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_assert__nol4kp3 F;
    gm_b16_8 gm_l3; /* body */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    void * t2 = F.l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_24nvriq, (void *)&F.h, cx});
    gm_b16_8 t4 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t4;
    void * t5 = F.l0;
    gm_b16_8 t6 = gm_l3;
    void * t7 = F.l1;
    gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
    gm_t9i5p4vfocfbn t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t6);
    gm_b0_1 t10 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t5, &t9, t8);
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
inline __attribute__((aligned(4))) uint8_t gm_f_bits_field_cdqu5on(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_field_cdqu5on F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)19ULL));
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = GM_LD(void *, ((((uint8_t *)t4) + 8) + 8));
            gm_l2 = t7;
            void * t8 = gm_l0;
            void * t9 = gm_l2;
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
            uint8_t t11 = gm_f_is_bits_pbijkuf(t8, GM_CONV(gm_csguankko4lmhd, t10));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    F.ret = t12;
    goto gm_fret;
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
    gm_tlehlk3mrhb8h t3;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_pn2p277 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)4ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_const_id_2mlh0og F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2272);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_trlabqsjjp0ds t6;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6 + 12), t5);
    gm_t9805qtonbsag t7 = gm_f_get_pk8ncss(t3, t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_def_of_m512sbu F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdn4erebgflsv gm_l3;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 2384);
                uint32_t t6 = gm_l1;
                gm_f_get_mk00hfd((void *)&gm_l3, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 64);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 480));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 480) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srclv0dcbbfhves, 687, 5);
    memmove(gm_out, (((uint8_t *)t9) + (uintptr_t)t11 * 64), 64);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint8_t gm_f_diverges_p3okmol(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_diverges_p3okmol F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    void * t5 = gm_l1;
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t5));
    gm_tlehlk3mrhb8h t7;
    gm_f_kind_jcnt4hm((void *)&t7, t4, GM_CONV(gm_csguankko4lmhd, t6));
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&t7) + 0));
    uint8_t t9 = (uint8_t)((t8 == ((uint8_t)5ULL)));
    gm_tlehlk3mrhb8h t10;
    memset(&t10, 0, sizeof t10);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)5ULL));
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_emit_q94msgt F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 480u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 96);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_t9i5p4vfocfbn t5 = GM_LD(gm_t9i5p4vfocfbn, ((uint8_t *)&F.l1));
        gm_tubqsdh4i3i0g t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 220, 0);
        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)&t6 + 0), t5);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 208), t4);
        gm_b0_1 t7 = gm_f_push_ql89qc9((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_emit_q94msgt F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 480u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 96);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_t9i5p4vfocfbn t5 = GM_LD(gm_t9i5p4vfocfbn, ((uint8_t *)&F.l1));
        gm_tubqsdh4i3i0g t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 220, 0);
        GM_ST(gm_t9i5p4vfocfbn, ((uint8_t *)&t6 + 0), t5);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 208), t4);
        gm_b0_1 t7 = gm_f_push_ql89qc9_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4g9am13(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_4g9am13 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d1l4euh(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d1l4euh F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fooqdot(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fooqdot F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hh33a3d(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hh33a3d F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_i0ticdn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uvn29bg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_uvn29bg F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vbdqifj F;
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
        gm_b0_1 t16 = gm_f_regrow_5l0p1mi((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 80)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 80);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vbdqifj F;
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
        gm_b0_1 t16 = gm_f_regrow_5l0p1mi_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 80)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 80);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_j96r63t F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_closure t3 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_visit_terhk74 *)((&F.h)->up))->l1));
    gm_f_visit_terhk74(t2, t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_pk8ncss F;
    void * gm_l0; /* m */
    gm_trlabqsjjp0ds gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8gjlcrm(t2, t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 149, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 20));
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_int_bits_6bio9a8(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_bits_6bio9a8 F;
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 t2 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
    uint64_t t3 = (uint64_t)t2;
    gm_tf5srh4mp4b3i t4;
    GM_ST(uint8_t, (uint8_t *)&t4 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t4 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t4), t3);
    ((uint8_t *)&t4)[8] = 1;
    F.ret = t4;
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
inline __attribute__((aligned(4))) uint32_t gm_f_label_3373lil(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_label_3373lil F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 136));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 77, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 136));
    uint32_t x12 = t9;
    uint32_t r10 = (uint32_t)(x12 - ((uint32_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 78, 5);
    uint32_t t13 = r10;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_0202sdh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi();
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
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0ngbo25 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uvn29bg();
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
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0ngbo25 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uvn29bg();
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
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_a3ut5mo F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fooqdot();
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
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_a3ut5mo F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fooqdot();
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
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_gaq8h4q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d1l4euh();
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
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_gaq8h4q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d1l4euh();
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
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
inline __attribute__((aligned(4))) void gm_f_list_hft9rao(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hft9rao F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_4g9am13();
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
inline __attribute__((aligned(4))) void gm_f_list_hft9rao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hft9rao F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_4g9am13();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rb5mlsd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hh33a3d();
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
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rb5mlsd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hh33a3d();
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
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_urufktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i0ticdn();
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
inline __attribute__((aligned(4))) void gm_f_list_urufktd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_urufktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i0ticdn();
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
inline __attribute__((aligned(4))) void gm_f_local_place_qnf3mb2(void *gm_out, uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_local_place_qnf3mb2 F;
    uint32_t gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
    gm_tu78tssgij60g t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t4 + 8), t2);
    GM_ST(gm_tu78tssgij60g, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 40), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_local_target_vvq8lnf(void *gm_out, void * a0, gm_te9hrk0u35rev a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_local_target_vvq8lnf F;
    void * gm_l0; /* lw */
    gm_te9hrk0u35rev gm_l1; /* t */
    uint32_t gm_l2; /* tl */
    GM_STACK_CHECK_SHALLOW(&F, 71u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7isn7qnmqh8i gm_l3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            uint8_t t7 = ((t6 == ((uint32_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l1) + 4) + 4));
            gm_l2 = t8;
            void * t9 = gm_l0;
            uint32_t t10 = gm_l2;
            gm_f_loop_labels_uvqimfl((void *)&gm_l3, t9, t10);
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_t7isn7qnmqh8i *)gm_out), 0, sizeof (*(gm_t7isn7qnmqh8i *)gm_out));
        goto gm_fdone;
        gm_l3 = GM_ZERO(gm_t7isn7qnmqh8i);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l3), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_mark_root_b973vvi(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_root_b973vvi F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    uint32_t gm_l2; /* l */
    GM_STACK_CHECK(&F, 122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_t9805qtonbsag t5 = gm_f_root_local_40frg7f(t3, t4);
    gm_l3 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t6) {
        uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        gm_l2 = t7;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint32_t t8 = gm_l2;
    uint64_t t9 = (uint64_t)t8;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 16) + 8));
    uint8_t t12 = (t9 < t11);
    if (t12) {
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 16));
        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 16) + 8));
        uint32_t t16 = gm_l2;
        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srccujoh2vgr9aq, 721, 35);
        GM_ST(uint8_t, ((((uint8_t *)t14) + (uintptr_t)t16 * 32) + 25), ((uint8_t)1));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_one_n667r26 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_push_kki5o6e((void *)NULL, cx, NULL, t3, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_one_n667r26 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_push_kki5o6e_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_ptr_size_lig81gu F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbccvikg6b96e gm_l1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_layout_a5ovnrm((void *)&gm_l1, (void *)NULL, cx, NULL, t3, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_ptr_size_lig81gu F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbccvikg6b96e gm_l1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l1, (void *)NULL, cx, NULL, t3, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kki5o6e F;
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
        gm_b16_8 t9 = gm_f_empty_slice_4g9am13();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5l0p1mi((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kki5o6e F;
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
        gm_b16_8 t9 = gm_f_empty_slice_4g9am13();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5l0p1mi_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ql89qc9 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5hl8984((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 224), ((uint8_t *)a1), 224);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 224)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ql89qc9 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5hl8984_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 224), ((uint8_t *)a1), 224);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 224)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u46i39f F;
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
        gm_b16_8 t9 = gm_f_empty_slice_i0ticdn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q7kpg21((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u46i39f F;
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
        gm_b16_8 t9 = gm_f_empty_slice_i0ticdn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q7kpg21_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u8i76or F;
    void * gm_l0; /* l */
    gm_t0o0svomecjg6 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fooqdot();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tsagih4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u8i76or F;
    void * gm_l0; /* l */
    gm_t0o0svomecjg6 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fooqdot();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tsagih4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_region_q7ivn7p F;
    void * gm_l0; /* lw */
    gm_closure gm_l1; /* body */
    gm_b16_8 gm_l3; /* out */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t2) + 96), 40);
    }
    {
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4;
        gm_f_list_0ngbo25((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 96), t4);
    }
    gm_closure t5 = gm_l1;
    gm_closure t6 = t5;
    gm_node *ccx7 = t6.cx;
    void * t8 = t6.code;
    gm_b0_1 t9;
    if (GM_PTR_TAGGED(t8)) {
        ((void (*)(void))GM_PTR_UNTAG(t8))();
    } else {
        t9 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t8)(t6.env, ccx7, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 96));
    gm_l3 = t11;
    {
        void * t12 = gm_l0;
        memmove((((uint8_t *)t12) + 96), ((uint8_t *)&F.l2), 40);
    }
    gm_b16_8 t13 = gm_l3;
    F.ret = t13;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5hl8984 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)224ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5hl8984 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)224ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5l0p1mi F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5l0p1mi F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q7kpg21 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q7kpg21 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tsagih4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tsagih4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_of_9m0s9vd(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_result_of_9m0s9vd F;
    void * gm_l0; /* lw */
    uint32_t gm_l1; /* tl */
    GM_STACK_CHECK_SHALLOW(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 192) + 8));
    uint8_t t6 = (t3 >= t5);
    if (t6) {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 192));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 192) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_src273937kcgkuc, 313, 5);
    gm_t9805qtonbsag t12 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t9) + (uintptr_t)t11 * 8));
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_temp_lneuo24 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 56);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 56) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 73, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 73, 5);
    uint32_t t12 = (uint32_t)t11;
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_temp_lneuo24 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 56);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 56) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 73, 6);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 73, 5);
    uint32_t t12 = (uint32_t)t11;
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
inline __attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_f64_4avhrht F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_pack_ieee_sssgvfm_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)a0)), ((uint32_t)53ULL), ((uint32_t)11ULL), ((int64_t)1023LL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3;
    memset(&t3, 0, sizeof t3); memcpy(&t3, ((uint8_t *)&t2), sizeof t3 < 8 ? sizeof t3 : 8);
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
    gm_tlehlk3mrhb8h t8;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_tlehlk3mrhb8h t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t8 + 8), t7);
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t8);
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
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ggopu3h F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t5));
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
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ggopu3h F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t5));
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
    gm_tlehlk3mrhb8h t3;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_qnrd30f F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_visit_terhk74 F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_closure t2 = F.l1;
    void * t3 = gm_l0;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(void *))GM_PTR_UNTAG(t6))(t3);
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_j96r63t, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t8, t9);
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
inline __attribute__((aligned(4))) void gm_f_zero_sln4lkh(void *gm_out, gm_csguankko4lmhd a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_zero_sln4lkh F;
    gm_t88rcucg1b7uk gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_t88rcucg1b7uk, a0);
    gm_t88rcucg1b7uk t2 = gm_l0;
    memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) uint8_t gm_f_bits_field_cdqu5on(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_check_bounds_6f9s0q1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 232));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 697, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 232), t7);
    {
        void * t8 = gm_l0;
        gm_t7b7esi3n9r90 t9 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_t7b7esi3n9r90 t10 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_tthvfhsvm2g0s t11;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 0), t9);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 48), t10);
        gm_tkj0hg83g38nr t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t12 + 16), t11);
        gm_tl874t2atnlh3 t13 = gm_l3;
        gm_t9i5p4vfocfbn t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)26ULL));
        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t14 + 16), t12);
        gm_b0_1 t15 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t8, &t14, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_check_bounds_6f9s0q1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 232));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 697, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 232), t7);
    {
        void * t8 = gm_l0;
        gm_t7b7esi3n9r90 t9 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_t7b7esi3n9r90 t10 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_tthvfhsvm2g0s t11;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 0), t9);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 48), t10);
        gm_tkj0hg83g38nr t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t12 + 16), t11);
        gm_tl874t2atnlh3 t13 = gm_l3;
        gm_t9i5p4vfocfbn t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)26ULL));
        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t14 + 16), t12);
        gm_b0_1 t15 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t8, &t14, t13);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_fn_dkpfs93(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_fn_dkpfs93 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    uint32_t gm_l5; /* f */
    GM_STACK_CHECK(&F, 324u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l6;
    gm_tlehlk3mrhb8h gm_l7;
    gm_t9805qtonbsag gm_l8;
    gm_t9805qtonbsag gm_l9;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_f_kind_jcnt4hm((void *)&gm_l7, t9, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)15ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 161, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l6;
    if (t13) {
        gm_t9805qtonbsag t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    gm_tl874t2atnlh3 t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = gm_l2;
    gm_t9805qtonbsag t19 = gm_f_const_id_2mlh0og(t16, GM_CONV(gm_cseahvg8v7p0vs, t17), GM_CONV(gm_csguankko4lmhd, t18));
    gm_l8 = t19;
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t20) {
        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l3 = t21;
    } else {
        gm_t9805qtonbsag t22;
        memset(&t22, 0, sizeof t22);
        F.ret = t22;
        goto gm_fret;
    }
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 2232));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 2232) + 8));
    uint32_t t27 = gm_l3;
    uint64_t t28 = (uint64_t)t27;
    if ((uintptr_t)t28 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t28, t26, gm_srccujoh2vgr9aq, 163, 13);
    uint8_t t29 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t25) + (uintptr_t)t28 * 88) + 80)) != 0);
    if (t29) {
        void * t30 = GM_LD(void *, ((((uint8_t *)t25) + (uintptr_t)t28 * 88) + 80));
        gm_l4 = t30;
    } else {
        gm_t9805qtonbsag t31;
        memset(&t31, 0, sizeof t31);
        F.ret = t31;
        goto gm_fret;
    }
    {
        {
            void * t32 = gm_l4;
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)11ULL));
            if (!t34) {
                goto gm_lb5;
            }
            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t32) + 16));
            gm_l5 = t35;
            uint32_t t36 = gm_l5;
            gm_t9805qtonbsag t37;
            GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t37), t36);
            ((uint8_t *)&t37)[4] = 1;
            gm_l9 = t37;
            goto gm_lb4;
        }
gm_lb5:;
        gm_t9805qtonbsag t38;
        memset(&t38, 0, sizeof t38);
        gm_l9 = t38;
    }
gm_lb4:;
    gm_t9805qtonbsag t39 = gm_l9;
    F.ret = t39;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_fn_dkpfs93_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_fn_dkpfs93 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    uint32_t gm_l5; /* f */
    GM_STACK_CHECK(&F, 324u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l6;
    gm_tlehlk3mrhb8h gm_l7;
    gm_t9805qtonbsag gm_l8;
    gm_t9805qtonbsag gm_l9;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_f_kind_jcnt4hm((void *)&gm_l7, t9, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)15ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 161, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l6;
    if (t13) {
        gm_t9805qtonbsag t14;
        memset(&t14, 0, sizeof t14);
        F.ret = t14;
        goto gm_fret;
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    gm_tl874t2atnlh3 t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = gm_l2;
    gm_t9805qtonbsag t19 = gm_f_const_id_2mlh0og(t16, GM_CONV(gm_cseahvg8v7p0vs, t17), GM_CONV(gm_csguankko4lmhd, t18));
    gm_l8 = t19;
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t20) {
        uint32_t t21 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l3 = t21;
    } else {
        gm_t9805qtonbsag t22;
        memset(&t22, 0, sizeof t22);
        F.ret = t22;
        goto gm_fret;
    }
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 2232));
    uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 2232) + 8));
    uint32_t t27 = gm_l3;
    uint64_t t28 = (uint64_t)t27;
    if ((uintptr_t)t28 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t28, t26, gm_srccujoh2vgr9aq, 163, 13);
    uint8_t t29 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t25) + (uintptr_t)t28 * 88) + 80)) != 0);
    if (t29) {
        void * t30 = GM_LD(void *, ((((uint8_t *)t25) + (uintptr_t)t28 * 88) + 80));
        gm_l4 = t30;
    } else {
        gm_t9805qtonbsag t31;
        memset(&t31, 0, sizeof t31);
        F.ret = t31;
        goto gm_fret;
    }
    {
        {
            void * t32 = gm_l4;
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)11ULL));
            if (!t34) {
                goto gm_lb5;
            }
            uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t32) + 16));
            gm_l5 = t35;
            uint32_t t36 = gm_l5;
            gm_t9805qtonbsag t37;
            GM_ST(uint8_t, (uint8_t *)&t37 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t37 + 6, 0);
            GM_ST(uint32_t, ((uint8_t *)&t37), t36);
            ((uint8_t *)&t37)[4] = 1;
            gm_l9 = t37;
            goto gm_lb4;
        }
gm_lb5:;
        gm_t9805qtonbsag t38;
        memset(&t38, 0, sizeof t38);
        gm_l9 = t38;
    }
gm_lb4:;
    gm_t9805qtonbsag t39 = gm_l9;
    F.ret = t39;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_word_jjfe4s1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    unsigned __int128 gm_l5; /* x */
    uint8_t gm_l6; /* sg */
    uint8_t gm_l7; /* signed */
    uint32_t gm_l8; /* w */
    uint64_t gm_l9; /* bits */
    uint8_t gm_l10; /* b */
    double gm_l11; /* x */
    GM_STACK_CHECK(&F, 933u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l12;
    gm_tf8kfhcnval78 gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    gm_tbccvikg6b96e gm_l15;
    uint64_t gm_l16;
    gm_tf8kfhcnval78 gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    gm_tl874t2atnlh3 t19 = gm_l1;
    gm_t88rcucg1b7uk t20 = gm_l2;
    gm_t9805qtonbsag t21 = gm_f_const_id_2mlh0og(t18, GM_CONV(gm_cseahvg8v7p0vs, t19), GM_CONV(gm_csguankko4lmhd, t20));
    gm_l12 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
        gm_l3 = t23;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 2232));
    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 2232) + 8));
    uint32_t t28 = gm_l3;
    uint64_t t29 = (uint64_t)t28;
    if ((uintptr_t)t29 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t29, t27, gm_srccujoh2vgr9aq, 171, 13);
    uint8_t t30 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80)) != 0);
    if (t30) {
        void * t31 = GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80));
        gm_l4 = t31;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t32 = gm_l4;
    {
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
            if (!t34) {
                goto gm_lb2;
            }
            unsigned __int128 t35 = GM_LD(unsigned __int128, (((uint8_t *)t32) + 16));
            gm_l5 = t35;
            {
                void * t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)t36));
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                gm_t88rcucg1b7uk t39 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t38, GM_CONV(gm_csguankko4lmhd, t39));
            }
            {
                {
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)0ULL));
                    if (!t41) {
                        goto gm_lb4;
                    }
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l6 = t42;
                    uint8_t t43 = gm_l6;
                    gm_l7 = t43;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                    if (!t45) {
                        goto gm_lb5;
                    }
                    gm_l7 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 175, 23);
            }
gm_lb3:;
            {
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, ((uint8_t *)t46));
                gm_t88rcucg1b7uk t48 = gm_l2;
                gm_f_layout_a5ovnrm((void *)&gm_l15, (void *)NULL, cx, NULL, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
            uint64_t r50; bool o51 = __builtin_mul_overflow(((uint64_t)8ULL), t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srccujoh2vgr9aq, 180, 19);
            uint64_t t52 = r50;
            if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 180, 18);
            uint32_t t53 = (uint32_t)t52;
            gm_l8 = t53;
            uint32_t t54 = gm_l8;
            uint8_t t55 = (t54 > ((uint32_t)64ULL));
            if (t55) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            unsigned __int128 t56 = gm_l5;
            uint64_t t57 = (uint64_t)t56;
            gm_l9 = t57;
            {
                {
                    uint8_t t58 = gm_l7;
                    if (!t58) {
                        goto gm_lb8;
                    }
                    uint32_t t59 = gm_l8;
                    uint8_t t60 = (t59 < ((uint32_t)64ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    uint64_t t61 = gm_l9;
                    uint32_t t62 = gm_l8;
                    uint32_t x65 = t62;
                    uint32_t r63 = (uint32_t)(x65 - ((uint32_t)1ULL)); bool o64 = r63 > x65;
                    if (o64) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 183, 48);
                    uint32_t t66 = r63;
                    unsigned __int128 n67 = (unsigned __int128)t66;
                    if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srccujoh2vgr9aq, 183, 39);
                    uint64_t t68 = (uint64_t)(t61 >> (int)n67);
                    uint64_t t69 = (uint64_t)(t68 & ((uint64_t)1ULL));
                    uint8_t t70 = ((t69 == ((uint64_t)1ULL)));
                    if (!t70) {
                        goto gm_lb8;
                    }
                    uint64_t t71 = gm_l9;
                    uint64_t t72 = (uint64_t)~((uint64_t)0ULL);
                    uint32_t t73 = gm_l8;
                    unsigned __int128 n74 = (unsigned __int128)t73;
                    if (n74 >= 64) gm_trap_shift((uint64_t)n74, "u64", gm_srccujoh2vgr9aq, 183, 75);
                    uint64_t t75 = (uint64_t)((uint64_t)t72 << (int)n74);
                    uint64_t t76 = (uint64_t)(t71 | t75);
                    gm_l9 = t76;
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            {
                void * t77 = gm_l0;
                gm_t88rcucg1b7uk t78 = gm_l2;
                uint64_t t79 = gm_l9;
                gm_f_word_1sfojus((void *)&gm_l13, (void *)NULL, cx, NULL, t77, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)2ULL));
            if (!t81) {
                goto gm_lb9;
            }
            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)t32) + 16));
            gm_l10 = t82;
            void * t83 = gm_l0;
            gm_t88rcucg1b7uk t84 = gm_l2;
            uint8_t t85 = gm_l10;
            if (t85) {
                gm_l16 = ((uint64_t)1ULL);
            } else {
                gm_l16 = ((uint64_t)0ULL);
            }
            uint64_t t86 = gm_l16;
            gm_f_word_1sfojus((void *)&gm_l13, (void *)NULL, cx, NULL, t83, t84, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)1ULL));
            if (!t88) {
                goto gm_lb10;
            }
            double t89 = GM_LD(double, (((uint8_t *)t32) + 16));
            gm_l11 = t89;
            {
                void * t90 = gm_l0;
                void * t91 = GM_LD(void *, ((uint8_t *)t90));
                void * t92 = (void *)(((uint8_t *)t91) + 8);
                gm_t88rcucg1b7uk t93 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t92, GM_CONV(gm_csguankko4lmhd, t93));
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)3ULL));
                    if (!t95) {
                        goto gm_lb12;
                    }
                    uint16_t t96 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t97 = ((t96 == ((uint16_t)32ULL)));
                    if (!t97) {
                        goto gm_lb12;
                    }
                    {
                        gm_t88rcucg1b7uk t98 = gm_l2;
                        double t99 = gm_l11;
                        float t100 = (float)((double)t99);
                        uint32_t t101;
                        memset(&t101, 0, sizeof t101); memcpy(&t101, ((uint8_t *)&t100), sizeof t101 < 4 ? sizeof t101 : 4);
                        uint64_t t102 = (uint64_t)t101;
                        gm_tfbnciphf3261 t103;
                        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t103 + 0), t98);
                        GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                        gm_t7b7esi3n9r90 t104;
                        GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t104 + 16), t103);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t104);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
                    if (!t106) {
                        goto gm_lb13;
                    }
                    uint16_t t107 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t108 = ((t107 == ((uint16_t)64ULL)));
                    if (!t108) {
                        goto gm_lb13;
                    }
                    {
                        gm_t88rcucg1b7uk t109 = gm_l2;
                        double t110 = gm_l11;
                        uint64_t t111;
                        memset(&t111, 0, sizeof t111); memcpy(&t111, ((uint8_t *)&t110), sizeof t111 < 8 ? sizeof t111 : 8);
                        gm_tfbnciphf3261 t112;
                        GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t109);
                        GM_ST(uint64_t, ((uint8_t *)&t112 + 8), t111);
                        gm_t7b7esi3n9r90 t113;
                        GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t113);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb13:;
                {
                    memset(&gm_l17, 0, sizeof gm_l17);
                    goto gm_lb11;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 187, 22);
            }
gm_lb11:;
            {
                memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l17), 64);
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            memset(&gm_l13, 0, sizeof gm_l13);
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 172, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l13), 64);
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
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_word_jjfe4s1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    unsigned __int128 gm_l5; /* x */
    uint8_t gm_l6; /* sg */
    uint8_t gm_l7; /* signed */
    uint32_t gm_l8; /* w */
    uint64_t gm_l9; /* bits */
    uint8_t gm_l10; /* b */
    double gm_l11; /* x */
    GM_STACK_CHECK(&F, 933u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l12;
    gm_tf8kfhcnval78 gm_l13;
    gm_tlehlk3mrhb8h gm_l14;
    gm_tbccvikg6b96e gm_l15;
    uint64_t gm_l16;
    gm_tf8kfhcnval78 gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    gm_tl874t2atnlh3 t19 = gm_l1;
    gm_t88rcucg1b7uk t20 = gm_l2;
    gm_t9805qtonbsag t21 = gm_f_const_id_2mlh0og(t18, GM_CONV(gm_cseahvg8v7p0vs, t19), GM_CONV(gm_csguankko4lmhd, t20));
    gm_l12 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
        gm_l3 = t23;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 2232));
    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 2232) + 8));
    uint32_t t28 = gm_l3;
    uint64_t t29 = (uint64_t)t28;
    if ((uintptr_t)t29 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t29, t27, gm_srccujoh2vgr9aq, 171, 13);
    uint8_t t30 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80)) != 0);
    if (t30) {
        void * t31 = GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80));
        gm_l4 = t31;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t32 = gm_l4;
    {
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
            if (!t34) {
                goto gm_lb2;
            }
            unsigned __int128 t35 = GM_LD(unsigned __int128, (((uint8_t *)t32) + 16));
            gm_l5 = t35;
            {
                void * t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)t36));
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                gm_t88rcucg1b7uk t39 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t38, GM_CONV(gm_csguankko4lmhd, t39));
            }
            {
                {
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)0ULL));
                    if (!t41) {
                        goto gm_lb4;
                    }
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l6 = t42;
                    uint8_t t43 = gm_l6;
                    gm_l7 = t43;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                    if (!t45) {
                        goto gm_lb5;
                    }
                    gm_l7 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 175, 23);
            }
gm_lb3:;
            {
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, ((uint8_t *)t46));
                gm_t88rcucg1b7uk t48 = gm_l2;
                gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
            uint64_t r50; bool o51 = __builtin_mul_overflow(((uint64_t)8ULL), t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srccujoh2vgr9aq, 180, 19);
            uint64_t t52 = r50;
            if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 180, 18);
            uint32_t t53 = (uint32_t)t52;
            gm_l8 = t53;
            uint32_t t54 = gm_l8;
            uint8_t t55 = (t54 > ((uint32_t)64ULL));
            if (t55) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            unsigned __int128 t56 = gm_l5;
            uint64_t t57 = (uint64_t)t56;
            gm_l9 = t57;
            {
                {
                    uint8_t t58 = gm_l7;
                    if (!t58) {
                        goto gm_lb8;
                    }
                    uint32_t t59 = gm_l8;
                    uint8_t t60 = (t59 < ((uint32_t)64ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    uint64_t t61 = gm_l9;
                    uint32_t t62 = gm_l8;
                    uint32_t x65 = t62;
                    uint32_t r63 = (uint32_t)(x65 - ((uint32_t)1ULL)); bool o64 = r63 > x65;
                    if (o64) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 183, 48);
                    uint32_t t66 = r63;
                    unsigned __int128 n67 = (unsigned __int128)t66;
                    if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srccujoh2vgr9aq, 183, 39);
                    uint64_t t68 = (uint64_t)(t61 >> (int)n67);
                    uint64_t t69 = (uint64_t)(t68 & ((uint64_t)1ULL));
                    uint8_t t70 = ((t69 == ((uint64_t)1ULL)));
                    if (!t70) {
                        goto gm_lb8;
                    }
                    uint64_t t71 = gm_l9;
                    uint64_t t72 = (uint64_t)~((uint64_t)0ULL);
                    uint32_t t73 = gm_l8;
                    unsigned __int128 n74 = (unsigned __int128)t73;
                    if (n74 >= 64) gm_trap_shift((uint64_t)n74, "u64", gm_srccujoh2vgr9aq, 183, 75);
                    uint64_t t75 = (uint64_t)((uint64_t)t72 << (int)n74);
                    uint64_t t76 = (uint64_t)(t71 | t75);
                    gm_l9 = t76;
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            {
                void * t77 = gm_l0;
                gm_t88rcucg1b7uk t78 = gm_l2;
                uint64_t t79 = gm_l9;
                gm_f_word_1sfojus_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t77, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)2ULL));
            if (!t81) {
                goto gm_lb9;
            }
            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)t32) + 16));
            gm_l10 = t82;
            void * t83 = gm_l0;
            gm_t88rcucg1b7uk t84 = gm_l2;
            uint8_t t85 = gm_l10;
            if (t85) {
                gm_l16 = ((uint64_t)1ULL);
            } else {
                gm_l16 = ((uint64_t)0ULL);
            }
            uint64_t t86 = gm_l16;
            gm_f_word_1sfojus_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t83, t84, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)1ULL));
            if (!t88) {
                goto gm_lb10;
            }
            double t89 = GM_LD(double, (((uint8_t *)t32) + 16));
            gm_l11 = t89;
            {
                void * t90 = gm_l0;
                void * t91 = GM_LD(void *, ((uint8_t *)t90));
                void * t92 = (void *)(((uint8_t *)t91) + 8);
                gm_t88rcucg1b7uk t93 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t92, GM_CONV(gm_csguankko4lmhd, t93));
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)3ULL));
                    if (!t95) {
                        goto gm_lb12;
                    }
                    uint16_t t96 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t97 = ((t96 == ((uint16_t)32ULL)));
                    if (!t97) {
                        goto gm_lb12;
                    }
                    {
                        gm_t88rcucg1b7uk t98 = gm_l2;
                        double t99 = gm_l11;
                        float t100 = (float)((double)t99);
                        uint32_t t101;
                        memset(&t101, 0, sizeof t101); memcpy(&t101, ((uint8_t *)&t100), sizeof t101 < 4 ? sizeof t101 : 4);
                        uint64_t t102 = (uint64_t)t101;
                        gm_tfbnciphf3261 t103;
                        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t103 + 0), t98);
                        GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                        gm_t7b7esi3n9r90 t104;
                        GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t104 + 16), t103);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t104);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
                    if (!t106) {
                        goto gm_lb13;
                    }
                    uint16_t t107 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t108 = ((t107 == ((uint16_t)64ULL)));
                    if (!t108) {
                        goto gm_lb13;
                    }
                    {
                        gm_t88rcucg1b7uk t109 = gm_l2;
                        double t110 = gm_l11;
                        uint64_t t111;
                        memset(&t111, 0, sizeof t111); memcpy(&t111, ((uint8_t *)&t110), sizeof t111 < 8 ? sizeof t111 : 8);
                        gm_tfbnciphf3261 t112;
                        GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t109);
                        GM_ST(uint64_t, ((uint8_t *)&t112 + 8), t111);
                        gm_t7b7esi3n9r90 t113;
                        GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t113);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb13:;
                {
                    memset(&gm_l17, 0, sizeof gm_l17);
                    goto gm_lb11;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 187, 22);
            }
gm_lb11:;
            {
                memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l17), 64);
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            memset(&gm_l13, 0, sizeof gm_l13);
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 172, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l13), 64);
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
inline __attribute__((aligned(4))) void gm_f_context_l4fgtfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_context_l4fgtfp F;
    void * gm_l0; /* s */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* g */
    uint32_t gm_l7; /* p */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t14 = gm_l0;
        gm_trqfvmjtt4sij t15;
        gm_f_list_urufktd((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tig4i22alq15r t16;
        GM_ST(void *, ((uint8_t *)&t16 + 0), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 8), t15);
        F.l1 = t16;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 480) + 8));
    gm_l2 = t18;
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = gm_l2;
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t22 = (void *)(((uint8_t *)&F.l1) + 8);
                        gm_trqfvmjtt4sij t23;
                        gm_f_list_go2qg0b((void *)&t23, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t24 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t22, &t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 15, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l3;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t26;
        }
    }
gm_lb1:;
    gm_l5 = ((uint64_t)0ULL);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 480) + 8));
    gm_l4 = t28;
    {
        for (;;) {
            uint64_t t29 = gm_l5;
            uint64_t t30 = gm_l4;
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t32 = gm_l5;
                        gm_l6 = t32;
                        {
                            {
                                void * t33 = gm_l0;
                                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 480));
                                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 480) + 8));
                                uint64_t t36 = gm_l6;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srccujoh2vgr9aq, 17, 17);
                                uint8_t t37 = (uint8_t)((((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48))[4] != 0);
                                if (!t37) {
                                    goto gm_lb12;
                                }
                                uint32_t t38 = GM_LD(uint32_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48));
                                gm_l7 = t38;
                                void * t39 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
                                uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
                                uint32_t t41 = gm_l7;
                                if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srccujoh2vgr9aq, 17, 36);
                                void * t42 = (void *)(((uint8_t *)t39) + (uintptr_t)t41 * 40);
                                uint64_t t43 = gm_l6;
                                if (!((uint64_t)(t43) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 17, 54);
                                uint32_t t44 = (uint32_t)t43;
                                gm_b0_1 t45 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t42, t44);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 16, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t46 = gm_l5;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t47;
        }
    }
gm_lb6:;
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
inline __attribute__((aligned(4))) void gm_f_context_l4fgtfp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_context_l4fgtfp F;
    void * gm_l0; /* s */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* g */
    uint32_t gm_l7; /* p */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t14 = gm_l0;
        gm_trqfvmjtt4sij t15;
        gm_f_list_urufktd_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tig4i22alq15r t16;
        GM_ST(void *, ((uint8_t *)&t16 + 0), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 8), t15);
        F.l1 = t16;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 480) + 8));
    gm_l2 = t18;
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = gm_l2;
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t22 = (void *)(((uint8_t *)&F.l1) + 8);
                        gm_trqfvmjtt4sij t23;
                        gm_f_list_go2qg0b_sso7d0d((void *)&t23, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t24 = gm_f_push_u46i39f_sso7d0d((void *)NULL, cx, NULL, t22, &t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 15, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l3;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t26;
        }
    }
gm_lb1:;
    gm_l5 = ((uint64_t)0ULL);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 480) + 8));
    gm_l4 = t28;
    {
        for (;;) {
            uint64_t t29 = gm_l5;
            uint64_t t30 = gm_l4;
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t32 = gm_l5;
                        gm_l6 = t32;
                        {
                            {
                                void * t33 = gm_l0;
                                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 480));
                                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 480) + 8));
                                uint64_t t36 = gm_l6;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srccujoh2vgr9aq, 17, 17);
                                uint8_t t37 = (uint8_t)((((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48))[4] != 0);
                                if (!t37) {
                                    goto gm_lb12;
                                }
                                uint32_t t38 = GM_LD(uint32_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48));
                                gm_l7 = t38;
                                void * t39 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
                                uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
                                uint32_t t41 = gm_l7;
                                if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srccujoh2vgr9aq, 17, 36);
                                void * t42 = (void *)(((uint8_t *)t39) + (uintptr_t)t41 * 40);
                                uint64_t t43 = gm_l6;
                                if (!((uint64_t)(t43) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 17, 54);
                                uint32_t t44 = (uint32_t)t43;
                                gm_b0_1 t45 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t42, t44);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 16, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t46 = gm_l5;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t47;
        }
    }
gm_lb6:;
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
extern __attribute__((aligned(4))) uint8_t gm_f_diverges_p3okmol(void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_escape_avsr9t6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_escape_avsr9t6 F;
    void * gm_l1; /* e */
    uint32_t gm_l2; /* d */
    GM_STACK_CHECK(&F, 736u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_tbccvikg6b96e gm_l4;
    void * t2 = F.l0;
    void * t3 = F.l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 184));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 132, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 184), t7);
    void * t8 = gm_l1;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_7n9e1gg, (void *)&F.h, cx});
    gm_f_visit_terhk74(t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t10 = F.l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = gm_l1;
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
        gm_f_layout_a5ovnrm((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
    if (t15) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t16 = F.l0;
        void * t17 = gm_l1;
        uint8_t t18 = gm_f_diverges_p3okmol(t16, t17);
        gm_l3 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        {
            void * t20 = F.l0;
            gm_t9805qtonbsag t21;
            memset(&t21, 0, sizeof t21);
            void * t22 = gm_l1;
            gm_t12ib7gg43lh0 t23;
            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t23 + 0), t21);
            GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
            void * t24 = gm_l1;
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 72));
            gm_t9i5p4vfocfbn t26;
            memset(&t26, 0, sizeof t26);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)45ULL));
            GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t26 + 16), t23);
            gm_b0_1 t27 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t20, &t26, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t28 = gm_l1;
            gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t29));
            goto gm_fdone;
        }
    }
    void * t30 = F.l0;
    void * t31 = gm_l1;
    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t31));
    uint32_t t33 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t30, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t33;
    {
        void * t34 = F.l0;
        uint32_t t35 = gm_l2;
        gm_t9805qtonbsag t36;
        GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t36), t35);
        ((uint8_t *)&t36)[4] = 1;
        void * t37 = gm_l1;
        gm_t12ib7gg43lh0 t38;
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t38 + 0), t36);
        GM_ST(void *, ((uint8_t *)&t38 + 8), t37);
        void * t39 = gm_l1;
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
        gm_t9i5p4vfocfbn t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)45ULL));
        GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t41 + 16), t38);
        gm_b0_1 t42 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t34, &t41, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t43 = gm_l2;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t43);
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
inline __attribute__((aligned(4))) void gm_f_escape_avsr9t6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_escape_avsr9t6 F;
    void * gm_l1; /* e */
    uint32_t gm_l2; /* d */
    GM_STACK_CHECK(&F, 736u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_tbccvikg6b96e gm_l4;
    void * t2 = F.l0;
    void * t3 = F.l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 184));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 132, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 184), t7);
    void * t8 = gm_l1;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_7n9e1gg, (void *)&F.h, cx});
    gm_f_visit_terhk74(t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t10 = F.l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = gm_l1;
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
    if (t15) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t16 = F.l0;
        void * t17 = gm_l1;
        uint8_t t18 = gm_f_diverges_p3okmol(t16, t17);
        gm_l3 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        {
            void * t20 = F.l0;
            gm_t9805qtonbsag t21;
            memset(&t21, 0, sizeof t21);
            void * t22 = gm_l1;
            gm_t12ib7gg43lh0 t23;
            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t23 + 0), t21);
            GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
            void * t24 = gm_l1;
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 72));
            gm_t9i5p4vfocfbn t26;
            memset(&t26, 0, sizeof t26);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)45ULL));
            GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t26 + 16), t23);
            gm_b0_1 t27 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t20, &t26, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t28 = gm_l1;
            gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t29));
            goto gm_fdone;
        }
    }
    void * t30 = F.l0;
    void * t31 = gm_l1;
    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t31));
    uint32_t t33 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t30, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t33;
    {
        void * t34 = F.l0;
        uint32_t t35 = gm_l2;
        gm_t9805qtonbsag t36;
        GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t36), t35);
        ((uint8_t *)&t36)[4] = 1;
        void * t37 = gm_l1;
        gm_t12ib7gg43lh0 t38;
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t38 + 0), t36);
        GM_ST(void *, ((uint8_t *)&t38 + 8), t37);
        void * t39 = gm_l1;
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
        gm_t9i5p4vfocfbn t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)45ULL));
        GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t41 + 16), t38);
        gm_b0_1 t42 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t34, &t41, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t43 = gm_l2;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t43);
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
__attribute__((aligned(4))) void gm_f_expr_tp86bm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expr_tp86bm9 F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* bytes */
    gm_b16_8 gm_l6; /* bytes */
    uint32_t gm_l7; /* d */
    void * gm_l8; /* x */
    uint32_t gm_l10; /* d */
    gm_tao63pk3r18v5 gm_l11; /* sl */
    gm_t3dcoc7077t1q gm_l12; /* x */
    void * gm_l13; /* x */
    uint8_t gm_l14; /* is_result */
    uint32_t gm_l16; /* present */
    gm_t083kd7b1kkag gm_l17; /* x */
    void * gm_l18; /* t */
    uint32_t gm_l19; /* d */
    void * gm_l20; /* x */
    void * gm_l21; /* x */
    uint32_t gm_l23; /* l */
    uint32_t gm_l24; /* d */
    void * gm_l25; /* elem */
    void * gm_l26; /* container */
    uint8_t gm_l27; /* negated */
    uint32_t gm_l30; /* d */
    void * gm_l31; /* k */
    void * gm_l32; /* v */
    void * gm_l35; /* k */
    void * gm_l38; /* w */
    gm_tiilmfd16v3fc gm_l39; /* eff */
    uint32_t gm_l40; /* op */
    void * gm_l41; /* f */
    void * gm_l44; /* t */
    gm_b16_8 gm_l45; /* args */
    double gm_l46; /* x */
    uint8_t gm_l47; /* b */
    uint32_t gm_l49; /* d */
    gm_tl874t2atnlh3 gm_l50; /* span */
    gm_tl874t2atnlh3 gm_l52; /* span */
    uint32_t gm_l53; /* f */
    uint32_t gm_l54; /* d */
    void * gm_l55; /* base */
    uint32_t gm_l56; /* index */
    uint32_t gm_l58; /* d */
    void * gm_l60; /* x */
    void * gm_l62; /* x */
    void * gm_l64; /* x */
    uint32_t gm_l66; /* d */
    uint32_t gm_l67; /* f */
    uint32_t gm_l68; /* d */
    uint32_t gm_l69; /* f */
    uint32_t gm_l70; /* d */
    uint32_t gm_l71; /* h */
    uint32_t gm_l72; /* d */
    gm_t9qkh0rsooc8d gm_l73; /* op */
    void * gm_l74; /* x */
    uint32_t gm_l76; /* d */
    gm_ts6oqppjh0ba3 gm_l77; /* op */
    void * gm_l78; /* l */
    void * gm_l79; /* r */
    uint32_t gm_l82; /* d */
    void * gm_l83; /* l */
    void * gm_l84; /* r */
    uint8_t gm_l85; /* negated */
    uint32_t gm_l88; /* d */
    uint8_t gm_l89; /* is_and */
    void * gm_l90; /* l */
    void * gm_l91; /* r */
    gm_tmn7n0n9raou5 gm_l92; /* kind */
    void * gm_l93; /* x */
    uint32_t gm_l95; /* d */
    gm_t15hmfia7l7vj gm_l96; /* op */
    gm_b16_8 gm_l97; /* args */
    gm_b16_8 gm_l98; /* vals */
    uint32_t gm_l99; /* d */
    gm_b16_8 gm_l101; /* args */
    uint32_t gm_l102; /* f */
    gm_tiilmfd16v3fc gm_l103; /* eff */
    uint32_t gm_l104; /* op */
    void * gm_l105; /* x */
    gm_b16_8 gm_l107; /* vals */
    uint32_t gm_l108; /* d */
    gm_b16_8 gm_l109; /* xs */
    gm_b16_8 gm_l110; /* xs */
    gm_b16_8 gm_l111; /* vals */
    uint32_t gm_l112; /* d */
    gm_ttggq7ng4kp3p gm_l113; /* v */
    void * gm_l115; /* p */
    uint32_t gm_l116; /* d */
    void * gm_l117; /* x */
    uint32_t gm_l119; /* d */
    void * gm_l120; /* b */
    gm_trl2khmuphncd gm_l121; /* x */
    gm_teo9d4mncjfdu gm_l123; /* x */
    void * gm_l125; /* y */
    gm_tp4rm55bg84ue gm_l127; /* labels */
    uint32_t gm_l128; /* tl */
    void * gm_l129; /* v */
    uint32_t gm_l131; /* r */
    gm_te9hrk0u35rev gm_l132; /* t */
    gm_tp4rm55bg84ue gm_l133; /* labels */
    uint32_t gm_l134; /* levels */
    void * gm_l135; /* x */
    void * gm_l138; /* x */
    void * gm_l140; /* scrutinee */
    gm_b16_8 gm_l141; /* arms */
    GM_STACK_CHECK(&F, 20870u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7b7esi3n9r90 gm_l142;
    gm_tlehlk3mrhb8h gm_l143;
    gm_tbccvikg6b96e gm_l144;
    gm_tf5srh4mp4b3i gm_l145;
    gm_t7b7esi3n9r90 gm_l146;
    gm_tf8kfhcnval78 gm_l147;
    uint8_t gm_l148;
    gm_tfonjjajjj3jq gm_l149;
    gm_tbccvikg6b96e gm_l150;
    uint64_t gm_l151;
    gm_tf8kfhcnval78 gm_l152;
    gm_tf8kfhcnval78 gm_l153;
    gm_t9805qtonbsag gm_l154;
    gm_tfonjjajjj3jq gm_l155;
    gm_tbccvikg6b96e gm_l156;
    gm_tfonjjajjj3jq gm_l157;
    gm_tfonjjajjj3jq gm_l158;
    gm_tfonjjajjj3jq gm_l159;
    uint8_t gm_l160;
    gm_tlehlk3mrhb8h gm_l161;
    uint8_t gm_l162;
    gm_tbccvikg6b96e gm_l163;
    uint8_t gm_l164;
    gm_tbccvikg6b96e gm_l165;
    gm_t7isn7qnmqh8i gm_l166;
    gm_tbccvikg6b96e gm_l167;
    gm_t9805qtonbsag gm_l168;
    gm_t7isn7qnmqh8i gm_l169;
    gm_tbccvikg6b96e gm_l170;
    {
        void * t113 = gm_l0;
        void * t114 = GM_LD(void *, ((uint8_t *)t113));
        gm_l2 = t114;
        void * t115 = gm_l1;
        {
            {
                {
                    uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)0ULL));
                    if (!t117) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t115) + 8) + 8), 48);
                    }
                    {
                        void * t118 = gm_l2;
                        void * t119 = (void *)(((uint8_t *)t118) + 8);
                        void * t120 = gm_l1;
                        gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t120));
                        gm_f_kind_jcnt4hm((void *)&gm_l143, t119, GM_CONV(gm_csguankko4lmhd, t121));
                    }
                    {
                        {
                            uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l143) + 0));
                            uint8_t t123 = (uint8_t)(t122 == ((uint8_t)3ULL));
                            if (!t123) {
                                goto gm_lb4;
                            }
                            {
                                void * t124 = gm_l0;
                                void * t125 = gm_l1;
                                gm_t5sshbe29di0m t126;
                                gm_f_from_int_ofjuoqh((void *)&t126, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                double t127 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &t126);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_float_value_o4b87lc((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t124, t125, t127);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb4:;
                        {
                            goto gm_lb3;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 216, 13);
                    }
gm_lb3:;
                    void * t128 = gm_l2;
                    void * t129 = (void *)(((uint8_t *)t128) + 8);
                    void * t130 = gm_l1;
                    gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t130));
                    uint8_t t132 = gm_f_is_integer_8d4f9ek(t129, GM_CONV(gm_csguankko4lmhd, t131));
                    uint8_t t133 = (uint8_t)!t132;
                    if (t133) {
                        void * t134 = gm_l0;
                        void * t135 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t134, t135);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t136 = gm_l2;
                        void * t137 = gm_l1;
                        gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                        gm_f_layout_a5ovnrm((void *)&gm_l144, (void *)NULL, cx, NULL, t136, t138);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t139 = GM_LD(uint64_t, ((uint8_t *)&gm_l144));
                    uint8_t t140 = (t139 > ((uint64_t)8ULL));
                    if (t140) {
                        void * t141 = gm_l1;
                        gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t141));
                        unsigned __int128 t143 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                        gm_tl5jbgvjjt15g t144;
                        GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 8, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t144 + 0), t142);
                        GM_ST(unsigned __int128, ((uint8_t *)&t144 + 16), t143);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tl5jbgvjjt15g, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t144);
                        goto gm_fdone;
                    }
                    {
                        gm_tf5srh4mp4b3i t145 = gm_f_int_bits_6bio9a8(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                        gm_l145 = t145;
                    }
                    uint8_t t146 = (uint8_t)((((uint8_t *)&gm_l145))[8] != 0);
                    if (t146) {
                        uint64_t t147 = GM_LD(uint64_t, ((uint8_t *)&gm_l145));
                        gm_l4 = t147;
                    } else {
                        void * t148 = gm_l0;
                        void * t149 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t150 = gm_l0;
                        void * t151 = gm_l1;
                        gm_t88rcucg1b7uk t152 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t151));
                        uint64_t t153 = gm_l4;
                        gm_f_word_1sfojus((void *)&gm_l147, (void *)NULL, cx, NULL, t150, t152, t153);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t154 = (uint8_t)((((uint8_t *)&gm_l147))[48] != 0);
                    if (t154) {
                        memmove(((uint8_t *)&gm_l146), ((uint8_t *)&gm_l147), 48);
                    } else {
                        void * t155 = gm_l0;
                        void * t156 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&gm_l146, (void *)NULL, cx, NULL, t155, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l142), ((uint8_t *)&gm_l146), 48);
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t157 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t158 = (uint8_t)(t157 == ((uint8_t)4ULL));
                            if (!t158) {
                                goto gm_lb8;
                            }
                            gm_b16_8 t159 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l5 = t159;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t160 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)5ULL));
                            if (!t161) {
                                goto gm_lb9;
                            }
                            gm_b16_8 t162 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l5 = t162;
                            goto gm_lb7;
                        }
gm_lb9:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    void * t163 = gm_l0;
                    void * t164 = gm_l1;
                    gm_t88rcucg1b7uk t165 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t164));
                    uint32_t t166 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t163, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t166;
                    {
                        void * t167 = gm_l0;
                        uint32_t t168 = gm_l7;
                        gm_b16_8 t169 = gm_l5;
                        void * t170 = gm_l1;
                        {
                            {
                                uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t170) + 8) + 0));
                                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)5ULL));
                                if (!t172) {
                                    goto gm_lb11;
                                }
                                gm_l148 = ((uint8_t)1);
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                gm_l148 = ((uint8_t)0);
                                goto gm_lb10;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 227, 36);
                        }
gm_lb10:;
                        uint8_t t173 = gm_l148;
                        gm_trt0mvq732stt t174;
                        GM_ST(uint32_t, (uint8_t *)&t174 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t174 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t174 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t174 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t174 + 0), t168);
                        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 8), t169);
                        GM_ST(uint8_t, ((uint8_t *)&t174 + 24), t173);
                        void * t175 = gm_l1;
                        gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t175) + 72));
                        gm_t9i5p4vfocfbn t177;
                        memset(&t177, 0, sizeof t177);
                        GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_trt0mvq732stt, ((uint8_t *)&t177 + 16), t174);
                        gm_b0_1 t178 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t167, &t177, t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t179 = gm_l7;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t179);
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t180 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t181 = (uint8_t)(t180 == ((uint8_t)7ULL));
                    if (!t181) {
                        goto gm_lb13;
                    }
                    void * t182 = gm_l1;
                    gm_t88rcucg1b7uk t183 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t182));
                    memset(&gm_l142, 0, sizeof gm_l142);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)4ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l142 + 16), t183);
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t184 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)38ULL));
                    if (!t185) {
                        goto gm_lb14;
                    }
                    void * t186 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l8 = t186;
                    {
                        void * t187 = gm_l0;
                        void * t188 = gm_l8;
                        gm_f_expr_tp86bm9((void *)&F.l9, (void *)NULL, cx, NULL, t187, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t189 = gm_l0;
                    void * t190 = gm_l1;
                    gm_t88rcucg1b7uk t191 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t190));
                    uint32_t t192 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t189, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t192;
                    {
                        void * t193 = gm_l0;
                        uint32_t t194 = gm_l10;
                        gm_t7b7esi3n9r90 t195 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l9));
                        gm_tf4lk4crue8vt t196;
                        GM_ST(uint32_t, (uint8_t *)&t196 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t196 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t196 + 0), t194);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t196 + 16), t195);
                        void * t197 = gm_l1;
                        gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t197) + 72));
                        gm_t9i5p4vfocfbn t199;
                        memset(&t199, 0, sizeof t199);
                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)11ULL));
                        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t199 + 16), t196);
                        gm_b0_1 t200 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t193, &t199, t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t201 = gm_l10;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t201);
                    }
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t202 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t203 = (uint8_t)(t202 == ((uint8_t)21ULL));
                    if (!t203) {
                        goto gm_lb15;
                    }
                    {
                        memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t115) + 8) + 8), 32);
                    }
                    {
                        void * t204 = gm_l0;
                        void * t205 = gm_l1;
                        gm_tao63pk3r18v5 t206 = GM_LD(gm_tao63pk3r18v5, ((uint8_t *)&gm_l11));
                        gm_f_slice_dup5j25((void *)&gm_l142, (void *)NULL, cx, NULL, t204, t205, &t206);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t207 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t208 = (uint8_t)(t207 == ((uint8_t)42ULL));
                    if (!t208) {
                        goto gm_lb16;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t115) + 8) + 8), 24);
                    }
                    {
                        void * t209 = gm_l0;
                        void * t210 = gm_l1;
                        gm_t3dcoc7077t1q t211 = GM_LD(gm_t3dcoc7077t1q, ((uint8_t *)&gm_l12));
                        gm_f_else_expr_lrum9ir((void *)&gm_l142, (void *)NULL, cx, NULL, t209, t210, &t211);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)41ULL));
                    if (!t213) {
                        goto gm_lb17;
                    }
                    void * t214 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l13 = t214;
                    uint8_t t215 = GM_LD(uint8_t, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l14 = t215;
                    {
                        void * t216 = gm_l0;
                        void * t217 = gm_l13;
                        gm_f_operand_place_cdle4ls((void *)&gm_l149, (void *)NULL, cx, NULL, t216, t217);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t218 = (uint8_t)((((uint8_t *)&gm_l149))[56] != 0);
                    if (t218) {
                        memmove(((uint8_t *)&F.l15), ((uint8_t *)&gm_l149), 56);
                    } else {
                        void * t219 = gm_l0;
                        void * t220 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t219, t220);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t221 = gm_l0;
                    void * t222 = gm_l2;
                    void * t223 = (void *)(((uint8_t *)t222) + 8);
                    gm_t88rcucg1b7uk t224 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t225 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t221, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t225;
                    {
                        void * t226 = gm_l0;
                        uint32_t t227 = gm_l16;
                        uint8_t t228 = gm_l14;
                        gm_tlg23kb3oj23s t229 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t3349g713hmcr t230;
                        GM_ST(uint32_t, (uint8_t *)&t230 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t230 + 65, 0);
                        GM_ST(uint16_t, (uint8_t *)&t230 + 66, 0);
                        GM_ST(uint32_t, (uint8_t *)&t230 + 68, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t230 + 0), t227);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t230 + 8), t229);
                        GM_ST(uint8_t, ((uint8_t *)&t230 + 64), t228);
                        void * t231 = gm_l1;
                        gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t231) + 72));
                        gm_t9i5p4vfocfbn t233;
                        memset(&t233, 0, sizeof t233);
                        GM_ST(uint8_t, ((uint8_t *)&t233 + 0), ((uint8_t)23ULL));
                        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t233 + 16), t230);
                        gm_b0_1 t234 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t226, &t233, t232);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t235 = gm_l0;
                        uint32_t t236 = gm_l16;
                        uint8_t t237 = gm_l14;
                        gm_t7b7esi3n9r90 t238;
                        memset(&t238, 0, sizeof t238);
                        GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t238 + 16), t236);
                        gm_tlg23kb3oj23s t239 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t6j9ipvj0d6k5 t240;
                        GM_ST(uint8_t, (uint8_t *)&t240 + 105, 0);
                        GM_ST(uint16_t, (uint8_t *)&t240 + 106, 0);
                        GM_ST(uint32_t, (uint8_t *)&t240 + 108, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t240 + 0), t238);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t240 + 48), t239);
                        GM_ST(uint8_t, ((uint8_t *)&t240 + 104), t237);
                        gm_tkj0hg83g38nr t241;
                        memset(&t241, 0, sizeof t241);
                        GM_ST(uint8_t, ((uint8_t *)&t241 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t6j9ipvj0d6k5, ((uint8_t *)&t241 + 16), t240);
                        void * t242 = gm_l1;
                        gm_tl874t2atnlh3 t243 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t242) + 72));
                        gm_t9i5p4vfocfbn t244;
                        GM_ST(uint8_t, (uint8_t *)&t244 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t244 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t244 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t244 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)26ULL));
                        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t244 + 16), t241);
                        gm_b0_1 t245 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t235, &t244, t243);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t246 = gm_l2;
                        void * t247 = gm_l1;
                        gm_t88rcucg1b7uk t248 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t247));
                        gm_f_layout_a5ovnrm((void *)&gm_l150, (void *)NULL, cx, NULL, t246, t248);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t249 = GM_LD(uint64_t, ((uint8_t *)&gm_l150));
                    uint8_t t250 = ((t249 == ((uint64_t)0ULL)));
                    if (t250) {
                        void * t251 = gm_l1;
                        gm_t88rcucg1b7uk t252 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t251));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t252));
                        goto gm_fdone;
                    }
                    {
                        void * t253 = gm_l0;
                        void * t254 = gm_l0;
                        void * t255 = gm_l13;
                        gm_t88rcucg1b7uk t256 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t255));
                        gm_tlg23kb3oj23s t257 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        uint64_t t258 = gm_f_payload_off_o6q9s7n((void *)NULL, cx, NULL, t254, t256);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t259 = gm_l1;
                        gm_t88rcucg1b7uk t260 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t259));
                        gm_tlcm4lvu3g1a8 t261;
                        GM_ST(uint32_t, (uint8_t *)&t261 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t261 + 0), t258);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t261 + 8), t260);
                        gm_tfqmtuprvunod t262;
                        memset(&t262, 0, sizeof t262);
                        GM_ST(uint8_t, ((uint8_t *)&t262 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t262 + 16), t261);
                        gm_tlg23kb3oj23s t263;
                        gm_f_project_6hpd48e((void *)&t263, (void *)NULL, cx, NULL, &t257, &t262);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t264 = gm_l1;
                        gm_t88rcucg1b7uk t265 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t264));
                        void * t266 = gm_l1;
                        gm_tl874t2atnlh3 t267 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t266) + 72));
                        gm_f_load_go4fgkp((void *)&gm_l142, (void *)NULL, cx, NULL, t253, &t263, t265, t267);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t268 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t269 = (uint8_t)(t268 == ((uint8_t)43ULL));
                    if (!t269) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&gm_l17), ((((uint8_t *)t115) + 8) + 8), 24);
                    }
                    {
                        void * t270 = gm_l0;
                        void * t271 = gm_l1;
                        gm_t083kd7b1kkag t272 = GM_LD(gm_t083kd7b1kkag, ((uint8_t *)&gm_l17));
                        gm_f_try_expr_2gjs5f7((void *)&gm_l142, (void *)NULL, cx, NULL, t270, t271, &t272);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t273 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)58ULL));
                    if (!t274) {
                        goto gm_lb19;
                    }
                    void * t275 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l18 = t275;
                    void * t276 = gm_l0;
                    void * t277 = gm_l1;
                    gm_t88rcucg1b7uk t278 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t277));
                    uint32_t t279 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t276, t278);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t279;
                    {
                        void * t280 = gm_l0;
                        uint32_t t281 = gm_l19;
                        void * t282 = gm_l18;
                        gm_ttggq7ng4kp3p t283;
                        GM_ST(uint32_t, (uint8_t *)&t283 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t283 + 0), t281);
                        GM_ST(void *, ((uint8_t *)&t283 + 8), t282);
                        void * t284 = gm_l1;
                        gm_tl874t2atnlh3 t285 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t284) + 72));
                        gm_t9i5p4vfocfbn t286;
                        memset(&t286, 0, sizeof t286);
                        GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t286 + 16), t283);
                        gm_b0_1 t287 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t280, &t286, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t288 = gm_l19;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t288);
                    }
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    {
                        {
                            uint8_t t289 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t290 = (uint8_t)(t289 == ((uint8_t)25ULL));
                            if (!t290) {
                                goto gm_lb22;
                            }
                            void * t291 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                            gm_l20 = t291;
                            goto gm_lb21;
                        }
gm_lb22:;
                        {
                            uint8_t t292 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t293 = (uint8_t)(t292 == ((uint8_t)26ULL));
                            if (!t293) {
                                goto gm_lb23;
                            }
                            void * t294 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                            gm_l20 = t294;
                            goto gm_lb21;
                        }
gm_lb23:;
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        void * t295 = gm_l0;
                        void * t296 = gm_l20;
                        gm_f_expr_tp86bm9((void *)&F.l22, (void *)NULL, cx, NULL, t295, t296);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t297 = gm_l0;
                    void * t298 = gm_l20;
                    gm_t88rcucg1b7uk t299 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t298));
                    uint32_t t300 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t297, t299);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t300;
                    void * t301 = gm_l0;
                    void * t302 = GM_LD(void *, (((uint8_t *)t301) + 16));
                    uint64_t t303 = GM_LD(uint64_t, ((((uint8_t *)t301) + 16) + 8));
                    uint32_t t304 = gm_l23;
                    if ((uintptr_t)t304 >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)t304, t303, gm_srccujoh2vgr9aq, 256, 13);
                    GM_ST(uint8_t, ((((uint8_t *)t302) + (uintptr_t)t304 * 32) + 25), ((uint8_t)1));
                    {
                        void * t305 = gm_l0;
                        uint32_t t306 = gm_l23;
                        gm_tlg23kb3oj23s t307;
                        gm_f_local_place_qnf3mb2((void *)&t307, t306);
                        gm_t7b7esi3n9r90 t308 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l22));
                        gm_t6fp3q71vjrmk t309;
                        GM_ST(uint64_t, (uint8_t *)&t309 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t309 + 0), t307);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t309 + 64), t308);
                        void * t310 = gm_l20;
                        gm_tl874t2atnlh3 t311 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t310) + 72));
                        gm_t9i5p4vfocfbn t312;
                        memset(&t312, 0, sizeof t312);
                        GM_ST(uint8_t, ((uint8_t *)&t312 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t312 + 16), t309);
                        gm_b0_1 t313 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t305, &t312, t311);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t314 = gm_l0;
                    void * t315 = gm_l1;
                    gm_t88rcucg1b7uk t316 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t315));
                    uint32_t t317 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t314, t316);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t317;
                    {
                        void * t318 = gm_l0;
                        uint32_t t319 = gm_l24;
                        uint32_t t320 = gm_l23;
                        gm_tlg23kb3oj23s t321;
                        gm_f_local_place_qnf3mb2((void *)&t321, t320);
                        gm_tlpcrb3vu6o2d t322;
                        GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t322 + 0), t319);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t322 + 8), t321);
                        void * t323 = gm_l1;
                        gm_tl874t2atnlh3 t324 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t323) + 72));
                        gm_t9i5p4vfocfbn t325;
                        memset(&t325, 0, sizeof t325);
                        GM_ST(uint8_t, ((uint8_t *)&t325 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t325 + 16), t322);
                        gm_b0_1 t326 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t318, &t325, t324);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t327 = gm_l24;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t327);
                    }
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t328 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t329 = (uint8_t)(t328 == ((uint8_t)46ULL));
                    if (!t329) {
                        goto gm_lb24;
                    }
                    void * t330 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l25 = t330;
                    void * t331 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l26 = t331;
                    uint8_t t332 = GM_LD(uint8_t, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l27 = t332;
                    {
                        void * t333 = gm_l0;
                        void * t334 = gm_l25;
                        gm_f_expr_tp86bm9((void *)&F.l28, (void *)NULL, cx, NULL, t333, t334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t335 = gm_l0;
                        void * t336 = gm_l26;
                        gm_f_expr_tp86bm9((void *)&F.l29, (void *)NULL, cx, NULL, t335, t336);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t337 = gm_l0;
                    void * t338 = gm_l1;
                    gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t338));
                    uint32_t t340 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t337, t339);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t340;
                    {
                        void * t341 = gm_l0;
                        uint32_t t342 = gm_l30;
                        uint8_t t343 = gm_l27;
                        gm_t7b7esi3n9r90 t344 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l28));
                        gm_t7b7esi3n9r90 t345 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l29));
                        gm_tr6ll1dg9imrl t346;
                        GM_ST(uint8_t, (uint8_t *)&t346 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t346 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t346 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t346 + 0), t342);
                        GM_ST(uint8_t, ((uint8_t *)&t346 + 4), t343);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t346 + 16), t344);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t346 + 64), t345);
                        void * t347 = gm_l1;
                        gm_tl874t2atnlh3 t348 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t347) + 72));
                        gm_t9i5p4vfocfbn t349;
                        memset(&t349, 0, sizeof t349);
                        GM_ST(uint8_t, ((uint8_t *)&t349 + 0), ((uint8_t)20ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t349 + 16), t346);
                        gm_b0_1 t350 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t341, &t349, t348);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t351 = gm_l30;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t351);
                    }
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t352 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t353 = (uint8_t)(t352 == ((uint8_t)54ULL));
                    if (!t353) {
                        goto gm_lb25;
                    }
                    void * t354 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l31 = t354;
                    void * t355 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l32 = t355;
                    {
                        void * t356 = gm_l0;
                        void * t357 = gm_l31;
                        gm_f_expr_tp86bm9((void *)&F.l33, (void *)NULL, cx, NULL, t356, t357);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t358 = gm_l0;
                        void * t359 = gm_l32;
                        gm_f_expr_tp86bm9((void *)&F.l34, (void *)NULL, cx, NULL, t358, t359);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t360 = gm_l0;
                        gm_t7b7esi3n9r90 t361 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l33));
                        gm_t7b7esi3n9r90 t362 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l34));
                        gm_tthvfhsvm2g0s t363;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t363 + 0), t361);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t363 + 48), t362);
                        void * t364 = gm_l1;
                        gm_tl874t2atnlh3 t365 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t364) + 72));
                        gm_t9i5p4vfocfbn t366;
                        memset(&t366, 0, sizeof t366);
                        GM_ST(uint8_t, ((uint8_t *)&t366 + 0), ((uint8_t)40ULL));
                        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t366 + 16), t363);
                        gm_b0_1 t367 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t360, &t366, t365);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t368 = gm_l1;
                        gm_t88rcucg1b7uk t369 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t368));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t369));
                    }
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t370 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t371 = (uint8_t)(t370 == ((uint8_t)55ULL));
                    if (!t371) {
                        goto gm_lb26;
                    }
                    void * t372 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l35 = t372;
                    {
                        void * t373 = gm_l0;
                        void * t374 = gm_l35;
                        gm_f_expr_tp86bm9((void *)&F.l36, (void *)NULL, cx, NULL, t373, t374);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t375 = gm_l0;
                        gm_t7b7esi3n9r90 t376 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l36));
                        void * t377 = gm_l1;
                        gm_tl874t2atnlh3 t378 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t377) + 72));
                        gm_t9i5p4vfocfbn t379;
                        memset(&t379, 0, sizeof t379);
                        GM_ST(uint8_t, ((uint8_t *)&t379 + 0), ((uint8_t)41ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t379 + 16), t376);
                        gm_b0_1 t380 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t375, &t379, t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t381 = gm_l1;
                        gm_t88rcucg1b7uk t382 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t381));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t382));
                    }
                    goto gm_lb1;
                }
gm_lb26:;
                {
                    uint8_t t383 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t384 = (uint8_t)(t383 == ((uint8_t)60ULL));
                    if (!t384) {
                        goto gm_lb27;
                    }
                    {
                        memmove(((uint8_t *)&F.l37), ((((uint8_t *)t115) + 8) + 8), 40);
                    }
                    {
                        void * t385 = gm_l0;
                        void * t386 = gm_l1;
                        gm_t710lsrq1m8gk t387 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l37));
                        gm_f_with_expr_g16bcnu((void *)&gm_l142, (void *)NULL, cx, NULL, t385, t386, &t387);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t388 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t389 = (uint8_t)(t388 == ((uint8_t)56ULL));
                    if (!t389) {
                        goto gm_lb28;
                    }
                    void * t390 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l38 = t390;
                    void * t391 = gm_l38;
                    {
                        {
                            uint8_t t392 = GM_LD(uint8_t, (((uint8_t *)t391) + 0));
                            uint8_t t393 = (uint8_t)(t392 == ((uint8_t)0ULL));
                            if (!t393) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&gm_l39), (((uint8_t *)t391) + 8), 24);
                            }
                            uint32_t t394 = GM_LD(uint32_t, ((((uint8_t *)t391) + 8) + 24));
                            gm_l40 = t394;
                            {
                                uint32_t t395 = gm_l40;
                                gm_tiilmfd16v3fc t396 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l39));
                                gm_t419mo45g7j0a t397;
                                GM_ST(uint32_t, (uint8_t *)&t397 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t397 + 0), t396);
                                GM_ST(uint32_t, ((uint8_t *)&t397 + 24), t395);
                                GM_ST(uint8_t, (uint8_t *)&F.l42 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l42 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l42 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l42 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l42 + 16), t397);
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)t391) + 0));
                            uint8_t t399 = (uint8_t)(t398 == ((uint8_t)1ULL));
                            if (!t399) {
                                goto gm_lb31;
                            }
                            void * t400 = GM_LD(void *, (((uint8_t *)t391) + 8));
                            gm_l41 = t400;
                            {
                                void * t401 = gm_l0;
                                void * t402 = gm_l41;
                                gm_t7b7esi3n9r90 t403;
                                gm_f_expr_tp86bm9((void *)&t403, (void *)NULL, cx, NULL, t401, t402);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l42 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l42 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l42 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l42 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l42 + 16), t403);
                            }
                            goto gm_lb29;
                        }
gm_lb31:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 282, 26);
                    }
gm_lb29:;
                    {
                        memset(&F.l43, 0, sizeof F.l43);
                    }
                    {
                        {
                            void * t404 = gm_l38;
                            uint8_t t405 = (uint8_t)(GM_LD(void *, (((uint8_t *)t404) + 88)) != 0);
                            if (!t405) {
                                goto gm_lb33;
                            }
                            void * t406 = GM_LD(void *, (((uint8_t *)t404) + 88));
                            gm_l44 = t406;
                            {
                                void * t407 = gm_l0;
                                void * t408 = gm_l44;
                                gm_t7b7esi3n9r90 t409;
                                gm_f_expr_tp86bm9((void *)&t409, (void *)NULL, cx, NULL, t407, t408);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l43 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l43 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l43 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l43 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l43), t409);
                                ((uint8_t *)&F.l43)[48] = 1;
                            }
                            goto gm_lb32;
                        }
gm_lb33:;
                    }
gm_lb32:;
                    void * t410 = gm_l0;
                    void * t411 = gm_l38;
                    gm_b16_8 t412 = GM_LD(gm_b16_8, (((uint8_t *)t411) + 72));
                    gm_b16_8 t413 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t410, t412);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l45 = t413;
                    {
                        void * t414 = gm_l0;
                        void * t415 = gm_l38;
                        gm_b16_8 t416 = GM_LD(gm_b16_8, (((uint8_t *)t415) + 40));
                        void * t417 = gm_l38;
                        gm_b16_8 t418 = GM_LD(gm_b16_8, (((uint8_t *)t417) + 56));
                        gm_b16_8 t419 = gm_l45;
                        gm_t9i04n6j2d1gi t420 = GM_LD(gm_t9i04n6j2d1gi, ((uint8_t *)&F.l42));
                        gm_tf8kfhcnval78 t421 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l43));
                        gm_tihh2qes0hpd4 t422;
                        GM_ST(gm_t9i04n6j2d1gi, ((uint8_t *)&t422 + 0), t420);
                        GM_ST(gm_b16_8, ((uint8_t *)&t422 + 64), t416);
                        GM_ST(gm_b16_8, ((uint8_t *)&t422 + 80), t418);
                        GM_ST(gm_b16_8, ((uint8_t *)&t422 + 96), t419);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t422 + 112), t421);
                        void * t423 = gm_l1;
                        gm_tl874t2atnlh3 t424 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t423) + 72));
                        gm_t9i5p4vfocfbn t425;
                        GM_ST(uint8_t, (uint8_t *)&t425 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t425 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t425 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t425 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t425 + 192, 0);
                        GM_ST(uint64_t, (uint8_t *)&t425 + 200, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t425 + 0), ((uint8_t)13ULL));
                        GM_ST(gm_tihh2qes0hpd4, ((uint8_t *)&t425 + 16), t422);
                        gm_b0_1 t426 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t414, &t425, t424);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t427 = gm_l1;
                        gm_t88rcucg1b7uk t428 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t427));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t428));
                    }
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t429 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t430 = (uint8_t)(t429 == ((uint8_t)1ULL));
                    if (!t430) {
                        goto gm_lb34;
                    }
                    double t431 = GM_LD(double, ((((uint8_t *)t115) + 8) + 8));
                    gm_l46 = t431;
                    void * t432 = gm_l0;
                    void * t433 = gm_l1;
                    double t434 = gm_l46;
                    gm_f_float_value_o4b87lc((void *)&gm_l142, (void *)NULL, cx, NULL, t432, t433, t434);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t435 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t436 = (uint8_t)(t435 == ((uint8_t)3ULL));
                    if (!t436) {
                        goto gm_lb35;
                    }
                    uint8_t t437 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l47 = t437;
                    void * t438 = gm_l1;
                    gm_t88rcucg1b7uk t439 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t438));
                    uint8_t t440 = gm_l47;
                    if (t440) {
                        gm_l151 = ((uint64_t)1ULL);
                    } else {
                        gm_l151 = ((uint64_t)0ULL);
                    }
                    uint64_t t441 = gm_l151;
                    gm_tfbnciphf3261 t442;
                    GM_ST(uint32_t, (uint8_t *)&t442 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t442 + 0), t439);
                    GM_ST(uint64_t, ((uint8_t *)&t442 + 8), t441);
                    GM_ST(uint8_t, (uint8_t *)&gm_l142 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l142 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l142 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l142 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l142 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l142 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l142 + 16), t442);
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t443 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t444 = (uint8_t)(t443 == ((uint8_t)6ULL));
                    if (!t444) {
                        goto gm_lb36;
                    }
                    {
                        {
                            {
                                void * t445 = gm_l0;
                                void * t446 = gm_l1;
                                gm_t88rcucg1b7uk t447 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t446));
                                gm_f_word_1sfojus((void *)&gm_l152, (void *)NULL, cx, NULL, t445, t447, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t448 = (uint8_t)((((uint8_t *)&gm_l152))[48] != 0);
                            if (!t448) {
                                goto gm_lb38;
                            }
                            {
                                memmove(((uint8_t *)&F.l48), ((uint8_t *)&gm_l152), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l48), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb38:;
                    }
gm_lb37:;
                    void * t449 = gm_l0;
                    void * t450 = gm_l1;
                    gm_t88rcucg1b7uk t451 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t450));
                    uint32_t t452 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t449, t451);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l49 = t452;
                    {
                        void * t453 = gm_l0;
                        uint32_t t454 = gm_l49;
                        gm_tf8kfhcnval78 t455;
                        memset(&t455, 0, sizeof t455);
                        gm_t9qkh0rsooc8d t456;
                        GM_ST(uint8_t, ((uint8_t *)&t456 + 0), ((uint8_t)0ULL));
                        gm_tg85uffmq8b38 t457;
                        GM_ST(uint8_t, (uint8_t *)&t457 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t457 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t457 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t457 + 0), t454);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t457 + 4), t456);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t457 + 16), t455);
                        void * t458 = gm_l1;
                        gm_tl874t2atnlh3 t459 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t458) + 72));
                        gm_t9i5p4vfocfbn t460;
                        memset(&t460, 0, sizeof t460);
                        GM_ST(uint8_t, ((uint8_t *)&t460 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t460 + 16), t457);
                        gm_b0_1 t461 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t453, &t460, t459);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t462 = gm_l49;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t462);
                    }
                    goto gm_lb1;
                }
gm_lb36:;
                {
                    {
                        {
                            uint8_t t463 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t464 = (uint8_t)(t463 == ((uint8_t)15ULL));
                            if (!t464) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            uint8_t t465 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t466 = (uint8_t)(t465 == ((uint8_t)16ULL));
                            if (!t466) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        {
                            uint8_t t467 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t468 = (uint8_t)(t467 == ((uint8_t)17ULL));
                            if (!t468) {
                                goto gm_lb43;
                            }
                            goto gm_lb40;
                        }
gm_lb43:;
                        {
                            uint8_t t469 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t470 = (uint8_t)(t469 == ((uint8_t)14ULL));
                            if (!t470) {
                                goto gm_lb44;
                            }
                            goto gm_lb40;
                        }
gm_lb44:;
                        {
                            uint8_t t471 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t472 = (uint8_t)(t471 == ((uint8_t)18ULL));
                            if (!t472) {
                                goto gm_lb45;
                            }
                            goto gm_lb40;
                        }
gm_lb45:;
                        {
                            uint8_t t473 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t474 = (uint8_t)(t473 == ((uint8_t)19ULL));
                            if (!t474) {
                                goto gm_lb46;
                            }
                            goto gm_lb40;
                        }
gm_lb46:;
                        {
                            uint8_t t475 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t476 = (uint8_t)(t475 == ((uint8_t)20ULL));
                            if (!t476) {
                                goto gm_lb47;
                            }
                            goto gm_lb40;
                        }
gm_lb47:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    {
                        {
                            void * t477 = gm_l1;
                            uint8_t t478 = GM_LD(uint8_t, ((((uint8_t *)t477) + 8) + 0));
                            uint8_t t479 = (uint8_t)(t478 == ((uint8_t)14ULL));
                            if (!t479) {
                                goto gm_lb49;
                            }
                            gm_tl874t2atnlh3 t480 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t477) + 8) + 8) + 16));
                            gm_l50 = t480;
                            {
                                void * t481 = gm_l0;
                                gm_tl874t2atnlh3 t482 = gm_l50;
                                void * t483 = gm_l1;
                                gm_t88rcucg1b7uk t484 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t483));
                                gm_f_const_word_jjfe4s1((void *)&gm_l153, (void *)NULL, cx, NULL, t481, t482, t484);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t485 = (uint8_t)((((uint8_t *)&gm_l153))[48] != 0);
                            if (!t485) {
                                goto gm_lb49;
                            }
                            {
                                memmove(((uint8_t *)&F.l51), ((uint8_t *)&gm_l153), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l51), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb49:;
                    }
gm_lb48:;
                    {
                        {
                            void * t486 = gm_l1;
                            uint8_t t487 = GM_LD(uint8_t, ((((uint8_t *)t486) + 8) + 0));
                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)14ULL));
                            if (!t488) {
                                goto gm_lb51;
                            }
                            gm_tl874t2atnlh3 t489 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t486) + 8) + 8) + 16));
                            gm_l52 = t489;
                            void * t490 = gm_l0;
                            gm_tl874t2atnlh3 t491 = gm_l52;
                            void * t492 = gm_l1;
                            gm_t88rcucg1b7uk t493 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t492));
                            gm_t9805qtonbsag t494 = gm_f_const_fn_dkpfs93((void *)NULL, cx, NULL, t490, t491, t493);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l154 = t494;
                            uint8_t t495 = (uint8_t)((((uint8_t *)&gm_l154))[4] != 0);
                            if (!t495) {
                                goto gm_lb51;
                            }
                            uint32_t t496 = GM_LD(uint32_t, ((uint8_t *)&gm_l154));
                            gm_l53 = t496;
                            void * t497 = gm_l0;
                            void * t498 = gm_l1;
                            gm_t88rcucg1b7uk t499 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t498));
                            uint32_t t500 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t497, t499);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l54 = t500;
                            {
                                void * t501 = gm_l0;
                                uint32_t t502 = gm_l54;
                                uint32_t t503 = gm_l53;
                                gm_tilqfqdpj446h t504;
                                GM_ST(uint8_t, (uint8_t *)&t504 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t504 + 10, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t504 + 0), t502);
                                GM_ST(uint32_t, ((uint8_t *)&t504 + 4), t503);
                                GM_ST(uint8_t, ((uint8_t *)&t504 + 8), ((uint8_t)1));
                                void * t505 = gm_l1;
                                gm_tl874t2atnlh3 t506 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t505) + 72));
                                gm_t9i5p4vfocfbn t507;
                                memset(&t507, 0, sizeof t507);
                                GM_ST(uint8_t, ((uint8_t *)&t507 + 0), ((uint8_t)16ULL));
                                GM_ST(gm_tilqfqdpj446h, ((uint8_t *)&t507 + 16), t504);
                                gm_b0_1 t508 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t501, &t507, t506);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                uint32_t t509 = gm_l54;
                                memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t509);
                                goto gm_fdone;
                            }
                        }
gm_lb51:;
                    }
gm_lb50:;
                    {
                        {
                            void * t510 = gm_l1;
                            uint8_t t511 = GM_LD(uint8_t, ((((uint8_t *)t510) + 8) + 0));
                            uint8_t t512 = (uint8_t)(t511 == ((uint8_t)19ULL));
                            if (!t512) {
                                goto gm_lb53;
                            }
                            void * t513 = GM_LD(void *, ((((uint8_t *)t510) + 8) + 8));
                            gm_l55 = t513;
                            uint32_t t514 = GM_LD(uint32_t, (((((uint8_t *)t510) + 8) + 8) + 8));
                            gm_l56 = t514;
                            void * t515 = gm_l0;
                            void * t516 = gm_l55;
                            gm_t88rcucg1b7uk t517 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t516));
                            uint8_t t518 = gm_f_is_bits_pbijkuf(t515, GM_CONV(gm_csguankko4lmhd, t517));
                            if (!t518) {
                                goto gm_lb53;
                            }
                            {
                                void * t519 = gm_l0;
                                void * t520 = gm_l55;
                                gm_f_expr_tp86bm9((void *)&F.l57, (void *)NULL, cx, NULL, t519, t520);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t521 = gm_l0;
                            void * t522 = gm_l1;
                            gm_t88rcucg1b7uk t523 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t522));
                            uint32_t t524 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t521, t523);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l58 = t524;
                            {
                                void * t525 = gm_l0;
                                uint32_t t526 = gm_l58;
                                uint32_t t527 = gm_l56;
                                gm_t7b7esi3n9r90 t528 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l57));
                                gm_tcpisgbff1dqv t529;
                                GM_ST(uint32_t, (uint8_t *)&t529 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t529 + 8, 0);
                                GM_ST(uint32_t, (uint8_t *)&t529 + 68, 0);
                                GM_ST(uint64_t, (uint8_t *)&t529 + 72, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t529 + 0), t526);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t529 + 16), t528);
                                GM_ST(uint32_t, ((uint8_t *)&t529 + 64), t527);
                                void * t530 = gm_l1;
                                gm_tl874t2atnlh3 t531 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t530) + 72));
                                gm_t9i5p4vfocfbn t532;
                                memset(&t532, 0, sizeof t532);
                                GM_ST(uint8_t, ((uint8_t *)&t532 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tcpisgbff1dqv, ((uint8_t *)&t532 + 16), t529);
                                gm_b0_1 t533 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t525, &t532, t531);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                uint32_t t534 = gm_l58;
                                memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t534);
                                goto gm_fdone;
                            }
                        }
gm_lb53:;
                    }
gm_lb52:;
                    {
                        void * t535 = gm_l0;
                        void * t536 = gm_l1;
                        gm_f_place_oohr45n((void *)&gm_l155, (void *)NULL, cx, NULL, t535, t536);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t537 = (uint8_t)((((uint8_t *)&gm_l155))[56] != 0);
                    if (t537) {
                        memmove(((uint8_t *)&F.l59), ((uint8_t *)&gm_l155), 56);
                    } else {
                        void * t538 = gm_l0;
                        void * t539 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t538, t539);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t540 = gm_l2;
                        void * t541 = gm_l1;
                        gm_t88rcucg1b7uk t542 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t541));
                        gm_f_layout_a5ovnrm((void *)&gm_l156, (void *)NULL, cx, NULL, t540, t542);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t543 = GM_LD(uint64_t, ((uint8_t *)&gm_l156));
                    uint8_t t544 = ((t543 == ((uint64_t)0ULL)));
                    if (t544) {
                        void * t545 = gm_l1;
                        gm_t88rcucg1b7uk t546 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t545));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t546));
                        goto gm_fdone;
                    }
                    {
                        void * t547 = gm_l0;
                        void * t548 = gm_l1;
                        gm_t88rcucg1b7uk t549 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t548));
                        void * t550 = gm_l1;
                        gm_tl874t2atnlh3 t551 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t550) + 72));
                        gm_tlg23kb3oj23s t552 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l59));
                        gm_f_load_go4fgkp((void *)&gm_l142, (void *)NULL, cx, NULL, t547, &t552, t549, t551);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb39:;
            }
            {
                {
                    uint8_t t553 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t554 = (uint8_t)(t553 == ((uint8_t)22ULL));
                    if (!t554) {
                        goto gm_lb54;
                    }
                    void * t555 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l60 = t555;
                    {
                        void * t556 = gm_l0;
                        void * t557 = gm_l60;
                        gm_f_operand_place_cdle4ls((void *)&gm_l157, (void *)NULL, cx, NULL, t556, t557);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t558 = (uint8_t)((((uint8_t *)&gm_l157))[56] != 0);
                    if (t558) {
                        memmove(((uint8_t *)&F.l61), ((uint8_t *)&gm_l157), 56);
                    } else {
                        void * t559 = gm_l0;
                        void * t560 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t559, t560);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t561 = gm_l0;
                        void * t562 = gm_l0;
                        gm_tlg23kb3oj23s t563 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l61));
                        uint64_t t564 = gm_f_ptr_size_lig81gu((void *)NULL, cx, NULL, t562);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tb31k5l794t7p t565;
                        GM_ST(uint32_t, (uint8_t *)&t565 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t565 + 0), ((uint32_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t565 + 8), t564);
                        gm_tfqmtuprvunod t566;
                        memset(&t566, 0, sizeof t566);
                        GM_ST(uint8_t, ((uint8_t *)&t566 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t566 + 16), t565);
                        gm_tlg23kb3oj23s t567;
                        gm_f_project_6hpd48e((void *)&t567, (void *)NULL, cx, NULL, &t563, &t566);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t568 = gm_l1;
                        gm_t88rcucg1b7uk t569 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t568));
                        void * t570 = gm_l1;
                        gm_tl874t2atnlh3 t571 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t570) + 72));
                        gm_f_load_go4fgkp((void *)&gm_l142, (void *)NULL, cx, NULL, t561, &t567, t569, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t572 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t573 = (uint8_t)(t572 == ((uint8_t)23ULL));
                    if (!t573) {
                        goto gm_lb55;
                    }
                    void * t574 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l62 = t574;
                    {
                        void * t575 = gm_l0;
                        void * t576 = gm_l62;
                        gm_f_operand_place_cdle4ls((void *)&gm_l158, (void *)NULL, cx, NULL, t575, t576);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t577 = (uint8_t)((((uint8_t *)&gm_l158))[56] != 0);
                    if (t577) {
                        memmove(((uint8_t *)&F.l63), ((uint8_t *)&gm_l158), 56);
                    } else {
                        void * t578 = gm_l0;
                        void * t579 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t578, t579);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t580 = gm_l0;
                        gm_tb31k5l794t7p t581;
                        GM_ST(uint32_t, (uint8_t *)&t581 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t581 + 0), ((uint32_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t581 + 8), ((uint64_t)0ULL));
                        gm_tfqmtuprvunod t582;
                        memset(&t582, 0, sizeof t582);
                        GM_ST(uint8_t, ((uint8_t *)&t582 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t582 + 16), t581);
                        gm_tlg23kb3oj23s t583;
                        gm_f_project_6hpd48e((void *)&t583, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l63)), &t582);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t584 = gm_l1;
                        gm_t88rcucg1b7uk t585 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t584));
                        void * t586 = gm_l1;
                        gm_tl874t2atnlh3 t587 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t586) + 72));
                        gm_f_load_go4fgkp((void *)&gm_l142, (void *)NULL, cx, NULL, t580, &t583, t585, t587);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    uint8_t t588 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t589 = (uint8_t)(t588 == ((uint8_t)24ULL));
                    if (!t589) {
                        goto gm_lb56;
                    }
                    void * t590 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l64 = t590;
                    {
                        void * t591 = gm_l0;
                        void * t592 = gm_l64;
                        gm_f_place_oohr45n((void *)&gm_l159, (void *)NULL, cx, NULL, t591, t592);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t593 = (uint8_t)((((uint8_t *)&gm_l159))[56] != 0);
                    if (t593) {
                        memmove(((uint8_t *)&F.l65), ((uint8_t *)&gm_l159), 56);
                    } else {
                        void * t594 = gm_l0;
                        void * t595 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t594, t595);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t596 = gm_l0;
                    void * t597 = (void *)((uint8_t *)&F.l65);
                    gm_f_mark_addressed_t8qojin(t596, t597);
                    void * t598 = gm_l0;
                    void * t599 = gm_l1;
                    gm_t88rcucg1b7uk t600 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t599));
                    uint32_t t601 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t598, t600);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l66 = t601;
                    {
                        void * t602 = gm_l0;
                        uint32_t t603 = gm_l66;
                        gm_tlg23kb3oj23s t604 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l65));
                        gm_tlpcrb3vu6o2d t605;
                        GM_ST(uint32_t, (uint8_t *)&t605 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t605 + 0), t603);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t605 + 8), t604);
                        void * t606 = gm_l1;
                        gm_tl874t2atnlh3 t607 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t606) + 72));
                        gm_t9i5p4vfocfbn t608;
                        memset(&t608, 0, sizeof t608);
                        GM_ST(uint8_t, ((uint8_t *)&t608 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t608 + 16), t605);
                        gm_b0_1 t609 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t602, &t608, t607);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t610 = gm_l66;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t610);
                    }
                    goto gm_lb1;
                }
gm_lb56:;
            }
            {
                {
                    uint8_t t611 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t612 = (uint8_t)(t611 == ((uint8_t)27ULL));
                    if (!t612) {
                        goto gm_lb57;
                    }
                    uint32_t t613 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l67 = t613;
                    void * t614 = gm_l0;
                    void * t615 = gm_l1;
                    gm_t88rcucg1b7uk t616 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t615));
                    uint32_t t617 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t614, t616);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l68 = t617;
                    {
                        void * t618 = gm_l0;
                        uint32_t t619 = gm_l68;
                        uint32_t t620 = gm_l67;
                        void * t621 = gm_l2;
                        void * t622 = (void *)(((uint8_t *)t621) + 8);
                        void * t623 = gm_l1;
                        gm_t88rcucg1b7uk t624 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t623));
                        gm_f_kind_jcnt4hm((void *)&gm_l161, t622, GM_CONV(gm_csguankko4lmhd, t624));
                        {
                            {
                                uint8_t t625 = GM_LD(uint8_t, (((uint8_t *)&gm_l161) + 0));
                                uint8_t t626 = (uint8_t)(t625 == ((uint8_t)15ULL));
                                if (!t626) {
                                    goto gm_lb59;
                                }
                                gm_l160 = ((uint8_t)1);
                                goto gm_lb58;
                            }
gm_lb59:;
                            {
                                gm_l160 = ((uint8_t)0);
                                goto gm_lb58;
                            }
gm_lb60:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 336, 34);
                        }
gm_lb58:;
                        uint8_t t627 = gm_l160;
                        gm_tilqfqdpj446h t628;
                        GM_ST(uint8_t, (uint8_t *)&t628 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t628 + 10, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t628 + 0), t619);
                        GM_ST(uint32_t, ((uint8_t *)&t628 + 4), t620);
                        GM_ST(uint8_t, ((uint8_t *)&t628 + 8), t627);
                        void * t629 = gm_l1;
                        gm_tl874t2atnlh3 t630 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t629) + 72));
                        gm_t9i5p4vfocfbn t631;
                        memset(&t631, 0, sizeof t631);
                        GM_ST(uint8_t, ((uint8_t *)&t631 + 0), ((uint8_t)16ULL));
                        GM_ST(gm_tilqfqdpj446h, ((uint8_t *)&t631 + 16), t628);
                        gm_b0_1 t632 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t618, &t631, t630);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t633 = gm_l68;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t633);
                    }
                    goto gm_lb1;
                }
gm_lb57:;
                {
                    uint8_t t634 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t635 = (uint8_t)(t634 == ((uint8_t)28ULL));
                    if (!t635) {
                        goto gm_lb61;
                    }
                    uint32_t t636 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l69 = t636;
                    void * t637 = gm_l0;
                    void * t638 = gm_l1;
                    gm_t88rcucg1b7uk t639 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t638));
                    uint32_t t640 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t637, t639);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l70 = t640;
                    {
                        void * t641 = gm_l0;
                        uint32_t t642 = gm_l70;
                        uint32_t t643 = gm_l69;
                        gm_tcc1rq4n1avb2 t644;
                        GM_ST(uint32_t, ((uint8_t *)&t644 + 0), t642);
                        GM_ST(uint32_t, ((uint8_t *)&t644 + 4), t643);
                        void * t645 = gm_l1;
                        gm_tl874t2atnlh3 t646 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t645) + 72));
                        gm_t9i5p4vfocfbn t647;
                        memset(&t647, 0, sizeof t647);
                        GM_ST(uint8_t, ((uint8_t *)&t647 + 0), ((uint8_t)17ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t647 + 16), t644);
                        gm_b0_1 t648 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t641, &t647, t646);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t649 = gm_l70;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t649);
                    }
                    goto gm_lb1;
                }
gm_lb61:;
                {
                    uint8_t t650 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t651 = (uint8_t)(t650 == ((uint8_t)29ULL));
                    if (!t651) {
                        goto gm_lb62;
                    }
                    uint32_t t652 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l71 = t652;
                    void * t653 = gm_l0;
                    void * t654 = gm_l1;
                    gm_t88rcucg1b7uk t655 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t654));
                    uint32_t t656 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t653, t655);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l72 = t656;
                    {
                        void * t657 = gm_l0;
                        uint32_t t658 = gm_l72;
                        uint32_t t659 = gm_l71;
                        gm_tcc1rq4n1avb2 t660;
                        GM_ST(uint32_t, ((uint8_t *)&t660 + 0), t658);
                        GM_ST(uint32_t, ((uint8_t *)&t660 + 4), t659);
                        void * t661 = gm_l1;
                        gm_tl874t2atnlh3 t662 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t661) + 72));
                        gm_t9i5p4vfocfbn t663;
                        memset(&t663, 0, sizeof t663);
                        GM_ST(uint8_t, ((uint8_t *)&t663 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t663 + 16), t660);
                        gm_b0_1 t664 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t657, &t663, t662);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t665 = gm_l72;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t665);
                    }
                    goto gm_lb1;
                }
gm_lb62:;
            }
            {
                {
                    uint8_t t666 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t667 = (uint8_t)(t666 == ((uint8_t)30ULL));
                    if (!t667) {
                        goto gm_lb63;
                    }
                    gm_t9qkh0rsooc8d t668 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t115) + 8) + 8));
                    gm_l73 = t668;
                    void * t669 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l74 = t669;
                    {
                        void * t670 = gm_l0;
                        void * t671 = gm_l74;
                        gm_f_expr_tp86bm9((void *)&F.l75, (void *)NULL, cx, NULL, t670, t671);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t672 = gm_l0;
                    void * t673 = gm_l1;
                    gm_t88rcucg1b7uk t674 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t673));
                    uint32_t t675 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t672, t674);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l76 = t675;
                    {
                        void * t676 = gm_l0;
                        uint32_t t677 = gm_l76;
                        gm_t9qkh0rsooc8d t678 = gm_l73;
                        gm_t7b7esi3n9r90 t679 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l75));
                        gm_tbto4k5jg9fve t680;
                        GM_ST(uint8_t, (uint8_t *)&t680 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t680 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t680 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t680 + 0), t677);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t680 + 4), t678);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t680 + 16), t679);
                        void * t681 = gm_l1;
                        gm_tl874t2atnlh3 t682 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t681) + 72));
                        gm_t9i5p4vfocfbn t683;
                        memset(&t683, 0, sizeof t683);
                        GM_ST(uint8_t, ((uint8_t *)&t683 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tbto4k5jg9fve, ((uint8_t *)&t683 + 16), t680);
                        gm_b0_1 t684 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t676, &t683, t682);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t685 = gm_l76;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t685);
                    }
                    goto gm_lb1;
                }
gm_lb63:;
                {
                    uint8_t t686 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t687 = (uint8_t)(t686 == ((uint8_t)31ULL));
                    if (!t687) {
                        goto gm_lb64;
                    }
                    gm_ts6oqppjh0ba3 t688 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t115) + 8) + 8));
                    gm_l77 = t688;
                    void * t689 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l78 = t689;
                    void * t690 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l79 = t690;
                    {
                        void * t691 = gm_l0;
                        void * t692 = gm_l78;
                        gm_f_expr_tp86bm9((void *)&F.l80, (void *)NULL, cx, NULL, t691, t692);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t693 = gm_l0;
                        void * t694 = gm_l79;
                        gm_f_expr_tp86bm9((void *)&F.l81, (void *)NULL, cx, NULL, t693, t694);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t695 = gm_l0;
                    void * t696 = gm_l1;
                    gm_t88rcucg1b7uk t697 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t696));
                    uint32_t t698 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t695, t697);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l82 = t698;
                    {
                        void * t699 = gm_l0;
                        uint32_t t700 = gm_l82;
                        gm_ts6oqppjh0ba3 t701 = gm_l77;
                        gm_t7b7esi3n9r90 t702 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l80));
                        gm_t7b7esi3n9r90 t703 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l81));
                        gm_t1ctgp8j1v2as t704;
                        GM_ST(uint16_t, (uint8_t *)&t704 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t704 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t704 + 0), t700);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t704 + 4), t701);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t704 + 16), t702);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t704 + 64), t703);
                        void * t705 = gm_l1;
                        gm_tl874t2atnlh3 t706 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t705) + 72));
                        gm_t9i5p4vfocfbn t707;
                        memset(&t707, 0, sizeof t707);
                        GM_ST(uint8_t, ((uint8_t *)&t707 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t707 + 16), t704);
                        gm_b0_1 t708 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t699, &t707, t706);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t709 = gm_l82;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t709);
                    }
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    uint8_t t710 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t711 = (uint8_t)(t710 == ((uint8_t)44ULL));
                    if (!t711) {
                        goto gm_lb65;
                    }
                    void * t712 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l83 = t712;
                    void * t713 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l84 = t713;
                    uint8_t t714 = GM_LD(uint8_t, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l85 = t714;
                    {
                        void * t715 = gm_l0;
                        void * t716 = gm_l83;
                        gm_f_expr_tp86bm9((void *)&F.l86, (void *)NULL, cx, NULL, t715, t716);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t717 = gm_l0;
                        void * t718 = gm_l84;
                        gm_f_expr_tp86bm9((void *)&F.l87, (void *)NULL, cx, NULL, t717, t718);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t719 = gm_l0;
                    void * t720 = gm_l1;
                    gm_t88rcucg1b7uk t721 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t720));
                    uint32_t t722 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t719, t721);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l88 = t722;
                    {
                        void * t723 = gm_l0;
                        uint32_t t724 = gm_l88;
                        uint8_t t725 = gm_l85;
                        gm_t7b7esi3n9r90 t726 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l86));
                        gm_t7b7esi3n9r90 t727 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l87));
                        gm_tr6ll1dg9imrl t728;
                        GM_ST(uint8_t, (uint8_t *)&t728 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t728 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t728 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t728 + 0), t724);
                        GM_ST(uint8_t, ((uint8_t *)&t728 + 4), t725);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t728 + 16), t726);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t728 + 64), t727);
                        void * t729 = gm_l1;
                        gm_tl874t2atnlh3 t730 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t729) + 72));
                        gm_t9i5p4vfocfbn t731;
                        memset(&t731, 0, sizeof t731);
                        GM_ST(uint8_t, ((uint8_t *)&t731 + 0), ((uint8_t)5ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t731 + 16), t728);
                        gm_b0_1 t732 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t723, &t731, t730);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t733 = gm_l88;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t733);
                    }
                    goto gm_lb1;
                }
gm_lb65:;
                {
                    uint8_t t734 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t735 = (uint8_t)(t734 == ((uint8_t)32ULL));
                    if (!t735) {
                        goto gm_lb66;
                    }
                    uint8_t t736 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l89 = t736;
                    void * t737 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l90 = t737;
                    void * t738 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l91 = t738;
                    void * t739 = gm_l0;
                    void * t740 = gm_l1;
                    uint8_t t741 = gm_l89;
                    void * t742 = gm_l90;
                    void * t743 = gm_l91;
                    gm_f_logic_9o6bp90((void *)&gm_l142, (void *)NULL, cx, NULL, t739, t740, t741, t742, t743);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb66:;
                {
                    uint8_t t744 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t745 = (uint8_t)(t744 == ((uint8_t)33ULL));
                    if (!t745) {
                        goto gm_lb67;
                    }
                    gm_tmn7n0n9raou5 t746 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t115) + 8) + 8));
                    gm_l92 = t746;
                    void * t747 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l93 = t747;
                    gm_tmn7n0n9raou5 t748 = gm_l92;
                    uint8_t t749 = GM_LD(uint8_t, (((uint8_t *)&t748) + 0));
                    uint8_t t750 = (uint8_t)((t749 == ((uint8_t)15ULL)));
                    gm_tmn7n0n9raou5 t751;
                    GM_ST(uint8_t, (uint8_t *)&t751 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t751 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t751 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t751 + 0), ((uint8_t)15ULL));
                    if (t750) {
                        void * t752 = gm_l0;
                        void * t753 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t752, t753);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t754 = gm_l0;
                        void * t755 = gm_l93;
                        gm_f_expr_tp86bm9((void *)&F.l94, (void *)NULL, cx, NULL, t754, t755);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_tmn7n0n9raou5 t756 = gm_l92;
                    uint8_t t757 = GM_LD(uint8_t, (((uint8_t *)&t756) + 0));
                    uint8_t t758 = (uint8_t)((t757 == ((uint8_t)8ULL)));
                    gm_tmn7n0n9raou5 t759;
                    GM_ST(uint8_t, (uint8_t *)&t759 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t759 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t759 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t759 + 0), ((uint8_t)8ULL));
                    if (t758) {
                        void * t760 = gm_l1;
                        gm_t88rcucg1b7uk t761 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t760));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t761));
                        goto gm_fdone;
                    }
                    void * t762 = gm_l0;
                    void * t763 = gm_l1;
                    gm_t88rcucg1b7uk t764 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t763));
                    uint32_t t765 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t762, t764);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l95 = t765;
                    {
                        void * t766 = gm_l0;
                        uint32_t t767 = gm_l95;
                        gm_tmn7n0n9raou5 t768 = gm_l92;
                        gm_t7b7esi3n9r90 t769 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l94));
                        gm_t5hdm76ui2uro t770;
                        GM_ST(uint32_t, (uint8_t *)&t770 + 12, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t770 + 0), t767);
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t770 + 4), t768);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t770 + 16), t769);
                        void * t771 = gm_l1;
                        gm_tl874t2atnlh3 t772 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t771) + 72));
                        gm_t9i5p4vfocfbn t773;
                        memset(&t773, 0, sizeof t773);
                        GM_ST(uint8_t, ((uint8_t *)&t773 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_t5hdm76ui2uro, ((uint8_t *)&t773 + 16), t770);
                        gm_b0_1 t774 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t766, &t773, t772);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t775 = gm_l95;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t775);
                    }
                    goto gm_lb1;
                }
gm_lb67:;
            }
            {
                {
                    uint8_t t776 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t777 = (uint8_t)(t776 == ((uint8_t)34ULL));
                    if (!t777) {
                        goto gm_lb68;
                    }
                    gm_t15hmfia7l7vj t778 = GM_LD(gm_t15hmfia7l7vj, ((((uint8_t *)t115) + 8) + 8));
                    gm_l96 = t778;
                    gm_b16_8 t779 = GM_LD(gm_b16_8, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l97 = t779;
                    {
                        {
                            uint8_t t780 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                            uint8_t t781 = (uint8_t)(t780 == ((uint8_t)65ULL));
                            if (!t781) {
                                goto gm_lb70;
                            }
                            void * t782 = gm_l0;
                            void * t783 = gm_l1;
                            gm_b16_8 t784 = gm_l97;
                            gm_b0_1 t785 = gm_f_assert__nol4kp3((void *)NULL, cx, NULL, t782, t783, t784);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t786 = gm_l1;
                            gm_t88rcucg1b7uk t787 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t786));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t787));
                            goto gm_fdone;
                        }
gm_lb70:;
                        {
                            uint8_t t788 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                            uint8_t t789 = (uint8_t)(t788 == ((uint8_t)88ULL));
                            if (!t789) {
                                goto gm_lb71;
                            }
                            void * t790 = gm_l1;
                            gm_t88rcucg1b7uk t791 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t790));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t791));
                            goto gm_fdone;
                        }
gm_lb71:;
                        {
                            uint8_t t792 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                            uint8_t t793 = (uint8_t)(t792 == ((uint8_t)89ULL));
                            if (!t793) {
                                goto gm_lb72;
                            }
                            void * t794 = gm_l0;
                            void * t795 = GM_LD(void *, ((uint8_t *)&gm_l97));
                            uint64_t t796 = GM_LD(uint64_t, (((uint8_t *)&gm_l97) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t796)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t796, gm_srccujoh2vgr9aq, 386, 56);
                            void * t797 = (void *)(((uint8_t *)t795) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_expr_tp86bm9((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t794, t797);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb72:;
                        {
                            {
                                {
                                    uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t799 = (uint8_t)(t798 == ((uint8_t)37ULL));
                                    if (!t799) {
                                        goto gm_lb75;
                                    }
                                    goto gm_lb74;
                                }
gm_lb75:;
                                {
                                    uint8_t t800 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t801 = (uint8_t)(t800 == ((uint8_t)38ULL));
                                    if (!t801) {
                                        goto gm_lb76;
                                    }
                                    goto gm_lb74;
                                }
gm_lb76:;
                                {
                                    uint8_t t802 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t803 = (uint8_t)(t802 == ((uint8_t)39ULL));
                                    if (!t803) {
                                        goto gm_lb77;
                                    }
                                    goto gm_lb74;
                                }
gm_lb77:;
                                {
                                    uint8_t t804 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t805 = (uint8_t)(t804 == ((uint8_t)40ULL));
                                    if (!t805) {
                                        goto gm_lb78;
                                    }
                                    goto gm_lb74;
                                }
gm_lb78:;
                                goto gm_lb73;
                            }
gm_lb74:;
                            void * t806 = gm_l0;
                            void * t807 = gm_l1;
                            gm_t15hmfia7l7vj t808 = gm_l96;
                            gm_b16_8 t809 = gm_l97;
                            gm_f_get_d0bmskj((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t806, t807, t808, t809);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb73:;
                        {
                            goto gm_lb69;
                        }
gm_lb79:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 379, 13);
                    }
gm_lb69:;
                    void * t810 = gm_l0;
                    gm_b16_8 t811 = gm_l97;
                    gm_b16_8 t812 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t810, t811);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l98 = t812;
                    {
                        void * t813 = gm_l2;
                        void * t814 = gm_l1;
                        gm_t88rcucg1b7uk t815 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t814));
                        gm_f_layout_a5ovnrm((void *)&gm_l163, (void *)NULL, cx, NULL, t813, t815);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t816 = GM_LD(uint64_t, ((uint8_t *)&gm_l163));
                    uint8_t t817 = ((t816 == ((uint64_t)0ULL)));
                    if (t817) {
                        gm_l162 = ((uint8_t)1);
                    } else {
                        void * t818 = gm_l0;
                        void * t819 = gm_l1;
                        uint8_t t820 = gm_f_diverges_p3okmol(t818, t819);
                        gm_l162 = t820;
                    }
                    uint8_t t821 = gm_l162;
                    if (t821) {
                        {
                            void * t822 = gm_l0;
                            gm_t9805qtonbsag t823;
                            memset(&t823, 0, sizeof t823);
                            gm_t15hmfia7l7vj t824 = gm_l96;
                            gm_b16_8 t825 = gm_l98;
                            gm_tqkqc96a8t66p t826;
                            GM_ST(uint32_t, (uint8_t *)&t826 + 20, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t826 + 0), t823);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t826 + 8), t824);
                            GM_ST(gm_b16_8, ((uint8_t *)&t826 + 24), t825);
                            void * t827 = gm_l1;
                            gm_tl874t2atnlh3 t828 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t827) + 72));
                            gm_t9i5p4vfocfbn t829;
                            memset(&t829, 0, sizeof t829);
                            GM_ST(uint8_t, ((uint8_t *)&t829 + 0), ((uint8_t)7ULL));
                            GM_ST(gm_tqkqc96a8t66p, ((uint8_t *)&t829 + 16), t826);
                            gm_b0_1 t830 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t822, &t829, t828);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t831 = gm_l1;
                            gm_t88rcucg1b7uk t832 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t831));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t832));
                            goto gm_fdone;
                        }
                    }
                    void * t833 = gm_l0;
                    void * t834 = gm_l1;
                    gm_t88rcucg1b7uk t835 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t834));
                    uint32_t t836 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t833, t835);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l99 = t836;
                    {
                        void * t837 = gm_l0;
                        uint32_t t838 = gm_l99;
                        gm_t9805qtonbsag t839;
                        GM_ST(uint8_t, (uint8_t *)&t839 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t839 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t839), t838);
                        ((uint8_t *)&t839)[4] = 1;
                        gm_t15hmfia7l7vj t840 = gm_l96;
                        gm_b16_8 t841 = gm_l98;
                        gm_tqkqc96a8t66p t842;
                        GM_ST(uint32_t, (uint8_t *)&t842 + 20, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t842 + 0), t839);
                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t842 + 8), t840);
                        GM_ST(gm_b16_8, ((uint8_t *)&t842 + 24), t841);
                        void * t843 = gm_l1;
                        gm_tl874t2atnlh3 t844 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t843) + 72));
                        gm_t9i5p4vfocfbn t845;
                        memset(&t845, 0, sizeof t845);
                        GM_ST(uint8_t, ((uint8_t *)&t845 + 0), ((uint8_t)7ULL));
                        GM_ST(gm_tqkqc96a8t66p, ((uint8_t *)&t845 + 16), t842);
                        gm_b0_1 t846 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t837, &t845, t844);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t847 = gm_l99;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t847);
                    }
                    goto gm_lb1;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t848 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t849 = (uint8_t)(t848 == ((uint8_t)35ULL));
                    if (!t849) {
                        goto gm_lb80;
                    }
                    {
                        memmove(((uint8_t *)&F.l100), ((((uint8_t *)t115) + 8) + 8), 40);
                    }
                    gm_b16_8 t850 = GM_LD(gm_b16_8, (((((uint8_t *)t115) + 8) + 8) + 40));
                    gm_l101 = t850;
                    {
                        {
                            uint8_t t851 = GM_LD(uint8_t, (((uint8_t *)&F.l100) + 0));
                            uint8_t t852 = (uint8_t)(t851 == ((uint8_t)0ULL));
                            if (!t852) {
                                goto gm_lb82;
                            }
                            uint32_t t853 = GM_LD(uint32_t, (((uint8_t *)&F.l100) + 8));
                            gm_l102 = t853;
                            uint32_t t854 = gm_l102;
                            memset(&F.l106, 0, sizeof F.l106);
                            GM_ST(uint8_t, ((uint8_t *)&F.l106 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&F.l106 + 16), t854);
                            goto gm_lb81;
                        }
gm_lb82:;
                        {
                            uint8_t t855 = GM_LD(uint8_t, (((uint8_t *)&F.l100) + 0));
                            uint8_t t856 = (uint8_t)(t855 == ((uint8_t)1ULL));
                            if (!t856) {
                                goto gm_lb83;
                            }
                            {
                                memmove(((uint8_t *)&gm_l103), (((uint8_t *)&F.l100) + 8), 24);
                            }
                            uint32_t t857 = GM_LD(uint32_t, ((((uint8_t *)&F.l100) + 8) + 24));
                            gm_l104 = t857;
                            {
                                uint32_t t858 = gm_l104;
                                gm_tiilmfd16v3fc t859 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l103));
                                gm_t419mo45g7j0a t860;
                                GM_ST(uint32_t, (uint8_t *)&t860 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t860 + 0), t859);
                                GM_ST(uint32_t, ((uint8_t *)&t860 + 24), t858);
                                GM_ST(uint8_t, (uint8_t *)&F.l106 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l106 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l106 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l106 + 0), ((uint8_t)2ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l106 + 16), t860);
                            }
                            goto gm_lb81;
                        }
gm_lb83:;
                        {
                            uint8_t t861 = GM_LD(uint8_t, (((uint8_t *)&F.l100) + 0));
                            uint8_t t862 = (uint8_t)(t861 == ((uint8_t)2ULL));
                            if (!t862) {
                                goto gm_lb84;
                            }
                            void * t863 = GM_LD(void *, (((uint8_t *)&F.l100) + 8));
                            gm_l105 = t863;
                            {
                                void * t864 = gm_l0;
                                void * t865 = gm_l105;
                                gm_t7b7esi3n9r90 t866;
                                gm_f_expr_tp86bm9((void *)&t866, (void *)NULL, cx, NULL, t864, t865);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l106 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l106 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l106 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l106 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l106 + 16), t866);
                            }
                            goto gm_lb81;
                        }
gm_lb84:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 400, 25);
                    }
gm_lb81:;
                    void * t867 = gm_l0;
                    gm_b16_8 t868 = gm_l101;
                    gm_b16_8 t869 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t867, t868);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l107 = t869;
                    {
                        void * t870 = gm_l2;
                        void * t871 = gm_l1;
                        gm_t88rcucg1b7uk t872 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t871));
                        gm_f_layout_a5ovnrm((void *)&gm_l165, (void *)NULL, cx, NULL, t870, t872);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t873 = GM_LD(uint64_t, ((uint8_t *)&gm_l165));
                    uint8_t t874 = ((t873 == ((uint64_t)0ULL)));
                    if (t874) {
                        gm_l164 = ((uint8_t)1);
                    } else {
                        void * t875 = gm_l0;
                        void * t876 = gm_l1;
                        uint8_t t877 = gm_f_diverges_p3okmol(t875, t876);
                        gm_l164 = t877;
                    }
                    uint8_t t878 = gm_l164;
                    if (t878) {
                        {
                            void * t879 = gm_l0;
                            gm_t9805qtonbsag t880;
                            memset(&t880, 0, sizeof t880);
                            gm_b16_8 t881 = gm_l107;
                            gm_tllthq21h2f0k t882 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l106));
                            gm_t116nudii5c54 t883;
                            GM_ST(uint64_t, (uint8_t *)&t883 + 8, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t883 + 0), t880);
                            GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t883 + 16), t882);
                            GM_ST(gm_b16_8, ((uint8_t *)&t883 + 80), t881);
                            void * t884 = gm_l1;
                            gm_tl874t2atnlh3 t885 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t884) + 72));
                            gm_t9i5p4vfocfbn t886;
                            memset(&t886, 0, sizeof t886);
                            GM_ST(uint8_t, ((uint8_t *)&t886 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t116nudii5c54, ((uint8_t *)&t886 + 16), t883);
                            gm_b0_1 t887 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t879, &t886, t885);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t888 = gm_l0;
                        void * t889 = gm_l1;
                        uint8_t t890 = gm_f_diverges_p3okmol(t888, t889);
                        if (t890) {
                            void * t891 = gm_l0;
                            void * t892 = gm_l1;
                            gm_tl874t2atnlh3 t893 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t892) + 72));
                            gm_t9i5p4vfocfbn t894;
                            memset(&t894, 0, sizeof t894);
                            GM_ST(uint8_t, ((uint8_t *)&t894 + 0), ((uint8_t)44ULL));
                            gm_b0_1 t895 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t891, &t894, t893);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t896 = gm_l1;
                            gm_t88rcucg1b7uk t897 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t896));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t897));
                            goto gm_fdone;
                        }
                    }
                    void * t898 = gm_l0;
                    void * t899 = gm_l1;
                    gm_t88rcucg1b7uk t900 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t899));
                    uint32_t t901 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t898, t900);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l108 = t901;
                    {
                        void * t902 = gm_l0;
                        uint32_t t903 = gm_l108;
                        gm_t9805qtonbsag t904;
                        GM_ST(uint8_t, (uint8_t *)&t904 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t904 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t904), t903);
                        ((uint8_t *)&t904)[4] = 1;
                        gm_b16_8 t905 = gm_l107;
                        gm_tllthq21h2f0k t906 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l106));
                        gm_t116nudii5c54 t907;
                        GM_ST(uint64_t, (uint8_t *)&t907 + 8, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t907 + 0), t904);
                        GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t907 + 16), t906);
                        GM_ST(gm_b16_8, ((uint8_t *)&t907 + 80), t905);
                        void * t908 = gm_l1;
                        gm_tl874t2atnlh3 t909 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t908) + 72));
                        gm_t9i5p4vfocfbn t910;
                        memset(&t910, 0, sizeof t910);
                        GM_ST(uint8_t, ((uint8_t *)&t910 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t116nudii5c54, ((uint8_t *)&t910 + 16), t907);
                        gm_b0_1 t911 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t902, &t910, t909);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t912 = gm_l108;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t912);
                    }
                    goto gm_lb1;
                }
gm_lb80:;
            }
            {
                {
                    {
                        {
                            uint8_t t913 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t914 = (uint8_t)(t913 == ((uint8_t)36ULL));
                            if (!t914) {
                                goto gm_lb87;
                            }
                            gm_b16_8 t915 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l109 = t915;
                            goto gm_lb86;
                        }
gm_lb87:;
                        {
                            uint8_t t916 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t917 = (uint8_t)(t916 == ((uint8_t)37ULL));
                            if (!t917) {
                                goto gm_lb88;
                            }
                            gm_b16_8 t918 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l109 = t918;
                            goto gm_lb86;
                        }
gm_lb88:;
                        goto gm_lb85;
                    }
gm_lb86:;
                    void * t919 = gm_l0;
                    gm_b16_8 t920 = gm_l109;
                    gm_b16_8 t921 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t919, t920);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l111 = t921;
                    void * t922 = gm_l0;
                    void * t923 = gm_l1;
                    gm_t88rcucg1b7uk t924 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t923));
                    uint32_t t925 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t922, t924);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l112 = t925;
                    {
                        void * t926 = gm_l0;
                        uint32_t t927 = gm_l112;
                        gm_b16_8 t928 = gm_l111;
                        gm_tiilmfd16v3fc t929;
                        GM_ST(uint32_t, (uint8_t *)&t929 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t929 + 0), t927);
                        GM_ST(gm_b16_8, ((uint8_t *)&t929 + 8), t928);
                        void * t930 = gm_l1;
                        gm_tl874t2atnlh3 t931 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t930) + 72));
                        gm_t9i5p4vfocfbn t932;
                        memset(&t932, 0, sizeof t932);
                        GM_ST(uint8_t, ((uint8_t *)&t932 + 0), ((uint8_t)9ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t932 + 16), t929);
                        gm_b0_1 t933 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t926, &t932, t931);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t934 = gm_l112;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t934);
                    }
                    goto gm_lb1;
                }
gm_lb85:;
                {
                    uint8_t t935 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t936 = (uint8_t)(t935 == ((uint8_t)39ULL));
                    if (!t936) {
                        goto gm_lb89;
                    }
                    gm_ttggq7ng4kp3p t937 = GM_LD(gm_ttggq7ng4kp3p, ((((uint8_t *)t115) + 8) + 8));
                    gm_l113 = t937;
                    {
                        memset(&F.l114, 0, sizeof F.l114);
                    }
                    {
                        {
                            uint8_t t938 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l113) + 8)) != 0);
                            if (!t938) {
                                goto gm_lb91;
                            }
                            void * t939 = GM_LD(void *, (((uint8_t *)&gm_l113) + 8));
                            gm_l115 = t939;
                            {
                                void * t940 = gm_l0;
                                void * t941 = gm_l115;
                                gm_t7b7esi3n9r90 t942;
                                gm_f_expr_tp86bm9((void *)&t942, (void *)NULL, cx, NULL, t940, t941);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l114 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l114 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l114 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l114 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l114), t942);
                                ((uint8_t *)&F.l114)[48] = 1;
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                    }
gm_lb90:;
                    void * t943 = gm_l0;
                    void * t944 = gm_l1;
                    gm_t88rcucg1b7uk t945 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t944));
                    uint32_t t946 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t943, t945);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l116 = t946;
                    {
                        void * t947 = gm_l0;
                        uint32_t t948 = gm_l116;
                        uint32_t t949 = GM_LD(uint32_t, ((uint8_t *)&gm_l113));
                        gm_tf8kfhcnval78 t950 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l114));
                        gm_tvv8lnu6a3ppj t951;
                        GM_ST(uint64_t, (uint8_t *)&t951 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t951 + 0), t948);
                        GM_ST(uint32_t, ((uint8_t *)&t951 + 4), t949);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t951 + 16), t950);
                        void * t952 = gm_l1;
                        gm_tl874t2atnlh3 t953 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t952) + 72));
                        gm_t9i5p4vfocfbn t954;
                        memset(&t954, 0, sizeof t954);
                        GM_ST(uint8_t, ((uint8_t *)&t954 + 0), ((uint8_t)14ULL));
                        GM_ST(gm_tvv8lnu6a3ppj, ((uint8_t *)&t954 + 16), t951);
                        gm_b0_1 t955 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t947, &t954, t953);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t956 = gm_l116;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t956);
                    }
                    goto gm_lb1;
                }
gm_lb89:;
            }
            {
                {
                    uint8_t t957 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t958 = (uint8_t)(t957 == ((uint8_t)40ULL));
                    if (!t958) {
                        goto gm_lb92;
                    }
                    void * t959 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l117 = t959;
                    {
                        void * t960 = gm_l0;
                        void * t961 = gm_l117;
                        gm_f_expr_tp86bm9((void *)&F.l118, (void *)NULL, cx, NULL, t960, t961);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t962 = gm_l0;
                    void * t963 = gm_l1;
                    gm_t88rcucg1b7uk t964 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t963));
                    uint32_t t965 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t962, t964);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l119 = t965;
                    {
                        void * t966 = gm_l0;
                        uint32_t t967 = gm_l119;
                        gm_t7b7esi3n9r90 t968 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l118));
                        gm_tf8kfhcnval78 t969;
                        GM_ST(uint8_t, (uint8_t *)&t969 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t969 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t969 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t969 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t969), t968);
                        ((uint8_t *)&t969)[48] = 1;
                        gm_t9qkh0rsooc8d t970;
                        GM_ST(uint8_t, ((uint8_t *)&t970 + 0), ((uint8_t)3ULL));
                        gm_tg85uffmq8b38 t971;
                        GM_ST(uint8_t, (uint8_t *)&t971 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t971 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t971 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t971 + 0), t967);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t971 + 4), t970);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t971 + 16), t969);
                        void * t972 = gm_l1;
                        gm_tl874t2atnlh3 t973 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t972) + 72));
                        gm_t9i5p4vfocfbn t974;
                        memset(&t974, 0, sizeof t974);
                        GM_ST(uint8_t, ((uint8_t *)&t974 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t974 + 16), t971);
                        gm_b0_1 t975 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t966, &t974, t973);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t976 = gm_l119;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t976);
                    }
                    goto gm_lb1;
                }
gm_lb92:;
                {
                    uint8_t t977 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t978 = (uint8_t)(t977 == ((uint8_t)47ULL));
                    if (!t978) {
                        goto gm_lb93;
                    }
                    void * t979 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l120 = t979;
                    void * t980 = gm_l0;
                    void * t981 = gm_l120;
                    void * t982 = gm_l1;
                    gm_t88rcucg1b7uk t983 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t982));
                    gm_f_block_iujbbjb((void *)&gm_l142, (void *)NULL, cx, NULL, t980, t981, t983);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb93:;
                {
                    uint8_t t984 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t985 = (uint8_t)(t984 == ((uint8_t)48ULL));
                    if (!t985) {
                        goto gm_lb94;
                    }
                    {
                        memmove(((uint8_t *)&gm_l121), ((((uint8_t *)t115) + 8) + 8), 32);
                    }
                    {
                        void * t986 = gm_l0;
                        void * t987 = gm_l1;
                        gm_trl2khmuphncd t988 = GM_LD(gm_trl2khmuphncd, ((uint8_t *)&gm_l121));
                        gm_f_if_expr_bsdi44h((void *)&gm_l142, (void *)NULL, cx, NULL, t986, t987, &t988);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb94:;
                {
                    uint8_t t989 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t990 = (uint8_t)(t989 == ((uint8_t)49ULL));
                    if (!t990) {
                        goto gm_lb95;
                    }
                    {
                        memmove(((uint8_t *)&F.l122), ((((uint8_t *)t115) + 8) + 8), 40);
                    }
                    {
                        void * t991 = gm_l0;
                        void * t992 = gm_l1;
                        gm_t710lsrq1m8gk t993 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l122));
                        gm_f_loop_expr_k6v92f2((void *)&gm_l142, (void *)NULL, cx, NULL, t991, t992, &t993);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb95:;
                {
                    uint8_t t994 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t995 = (uint8_t)(t994 == ((uint8_t)50ULL));
                    if (!t995) {
                        goto gm_lb96;
                    }
                    {
                        memmove(((uint8_t *)&gm_l123), ((((uint8_t *)t115) + 8) + 8), 24);
                    }
                    {
                        void * t996 = gm_l0;
                        gm_te9hrk0u35rev t997 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l123));
                        gm_f_local_target_vvq8lnf((void *)&gm_l166, t996, t997);
                    }
                    uint8_t t998 = (uint8_t)((((uint8_t *)&gm_l166))[20] != 0);
                    if (t998) {
                        memmove(((uint8_t *)&gm_l127), ((uint8_t *)&gm_l166), 20);
                    } else {
                        {
                            memset(&F.l124, 0, sizeof F.l124);
                        }
                        {
                            {
                                uint8_t t999 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l123) + 16)) != 0);
                                if (!t999) {
                                    goto gm_lb98;
                                }
                                void * t1000 = GM_LD(void *, (((uint8_t *)&gm_l123) + 16));
                                gm_l125 = t1000;
                                void * t1001 = gm_l0;
                                void * t1002 = gm_l125;
                                gm_f_expr_tp86bm9((void *)&F.l126, (void *)NULL, cx, NULL, t1001, t1002);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        {
                                            void * t1003 = gm_l2;
                                            void * t1004 = gm_l125;
                                            gm_t88rcucg1b7uk t1005 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1004));
                                            gm_f_layout_a5ovnrm((void *)&gm_l167, (void *)NULL, cx, NULL, t1003, t1005);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t1006 = GM_LD(uint64_t, ((uint8_t *)&gm_l167));
                                        uint8_t t1007 = (t1006 > ((uint64_t)0ULL));
                                        if (!t1007) {
                                            goto gm_lb100;
                                        }
                                        void * t1008 = gm_l0;
                                        void * t1009 = gm_l125;
                                        uint8_t t1010 = gm_f_diverges_p3okmol(t1008, t1009);
                                        uint8_t t1011 = (uint8_t)!t1010;
                                        if (!t1011) {
                                            goto gm_lb100;
                                        }
                                        {
                                            gm_t7b7esi3n9r90 t1012 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l126));
                                            GM_ST(uint8_t, (uint8_t *)&F.l124 + 49, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l124 + 50, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l124 + 52, 0);
                                            GM_ST(uint64_t, (uint8_t *)&F.l124 + 56, 0);
                                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l124), t1012);
                                            ((uint8_t *)&F.l124)[48] = 1;
                                        }
                                        goto gm_lb99;
                                    }
gm_lb100:;
                                }
gm_lb99:;
                                goto gm_lb97;
                            }
gm_lb98:;
                        }
gm_lb97:;
                        {
                            void * t1013 = gm_l0;
                            gm_te9hrk0u35rev t1014 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l123));
                            gm_t7pnmbsgd9mnq t1015;
                            GM_ST(uint8_t, (uint8_t *)&t1015 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1015 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1015 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t1015 + 4), t1014);
                            gm_tf8kfhcnval78 t1016 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l124));
                            gm_t7dcjsiqi95h3 t1017;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1017 + 0), t1015);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1017 + 16), t1016);
                            void * t1018 = gm_l1;
                            gm_tl874t2atnlh3 t1019 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1018) + 72));
                            gm_t9i5p4vfocfbn t1020;
                            memset(&t1020, 0, sizeof t1020);
                            GM_ST(uint8_t, ((uint8_t *)&t1020 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1020 + 16), t1017);
                            gm_b0_1 t1021 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1013, &t1020, t1019);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1022 = gm_l1;
                            gm_t88rcucg1b7uk t1023 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1022));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1023));
                            goto gm_fdone;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l127), ((uint8_t *)&gm_l127), 20);
                    }
                    uint32_t t1024 = GM_LD(uint32_t, ((uint8_t *)&gm_l127));
                    gm_l128 = t1024;
                    {
                        {
                            uint8_t t1025 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l123) + 16)) != 0);
                            if (!t1025) {
                                goto gm_lb102;
                            }
                            void * t1026 = GM_LD(void *, (((uint8_t *)&gm_l123) + 16));
                            gm_l129 = t1026;
                            void * t1027 = gm_l0;
                            void * t1028 = gm_l129;
                            gm_f_expr_tp86bm9((void *)&F.l130, (void *)NULL, cx, NULL, t1027, t1028);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    void * t1029 = gm_l0;
                                    uint32_t t1030 = gm_l128;
                                    gm_t9805qtonbsag t1031 = gm_f_result_of_9m0s9vd(t1029, t1030);
                                    gm_l168 = t1031;
                                    uint8_t t1032 = (uint8_t)((((uint8_t *)&gm_l168))[4] != 0);
                                    if (!t1032) {
                                        goto gm_lb104;
                                    }
                                    uint32_t t1033 = GM_LD(uint32_t, ((uint8_t *)&gm_l168));
                                    gm_l131 = t1033;
                                    {
                                        void * t1034 = gm_l0;
                                        uint32_t t1035 = gm_l131;
                                        gm_tlg23kb3oj23s t1036;
                                        gm_f_local_place_qnf3mb2((void *)&t1036, t1035);
                                        gm_t7b7esi3n9r90 t1037 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l130));
                                        gm_t6fp3q71vjrmk t1038;
                                        GM_ST(uint64_t, (uint8_t *)&t1038 + 56, 0);
                                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t1038 + 0), t1036);
                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1038 + 64), t1037);
                                        void * t1039 = gm_l1;
                                        gm_tl874t2atnlh3 t1040 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1039) + 72));
                                        gm_t9i5p4vfocfbn t1041;
                                        memset(&t1041, 0, sizeof t1041);
                                        GM_ST(uint8_t, ((uint8_t *)&t1041 + 0), ((uint8_t)25ULL));
                                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t1041 + 16), t1038);
                                        gm_b0_1 t1042 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1034, &t1041, t1040);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb103;
                                }
gm_lb104:;
                            }
gm_lb103:;
                            goto gm_lb101;
                        }
gm_lb102:;
                    }
gm_lb101:;
                    {
                        void * t1043 = gm_l0;
                        uint32_t t1044 = GM_LD(uint32_t, (((uint8_t *)&gm_l127) + 4));
                        void * t1045 = gm_l1;
                        gm_tl874t2atnlh3 t1046 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1045) + 72));
                        gm_t9i5p4vfocfbn t1047;
                        memset(&t1047, 0, sizeof t1047);
                        GM_ST(uint8_t, ((uint8_t *)&t1047 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1047 + 16), t1044);
                        gm_b0_1 t1048 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1043, &t1047, t1046);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1049 = gm_l1;
                        gm_t88rcucg1b7uk t1050 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1049));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1050));
                    }
                    goto gm_lb1;
                }
gm_lb96:;
            }
            {
                {
                    uint8_t t1051 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1052 = (uint8_t)(t1051 == ((uint8_t)51ULL));
                    if (!t1052) {
                        goto gm_lb105;
                    }
                    gm_te9hrk0u35rev t1053 = GM_LD(gm_te9hrk0u35rev, ((((uint8_t *)t115) + 8) + 8));
                    gm_l132 = t1053;
                    {
                        void * t1054 = gm_l0;
                        gm_te9hrk0u35rev t1055 = gm_l132;
                        gm_f_local_target_vvq8lnf((void *)&gm_l169, t1054, t1055);
                    }
                    uint8_t t1056 = (uint8_t)((((uint8_t *)&gm_l169))[20] != 0);
                    if (t1056) {
                        memmove(((uint8_t *)&gm_l133), ((uint8_t *)&gm_l169), 20);
                    } else {
                        {
                            void * t1057 = gm_l0;
                            gm_te9hrk0u35rev t1058 = gm_l132;
                            gm_tf8kfhcnval78 t1059;
                            memset(&t1059, 0, sizeof t1059);
                            gm_t7pnmbsgd9mnq t1060;
                            GM_ST(uint8_t, (uint8_t *)&t1060 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1060 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1060 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t1060 + 4), t1058);
                            gm_t7dcjsiqi95h3 t1061;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1061 + 0), t1060);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1061 + 16), t1059);
                            void * t1062 = gm_l1;
                            gm_tl874t2atnlh3 t1063 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1062) + 72));
                            gm_t9i5p4vfocfbn t1064;
                            memset(&t1064, 0, sizeof t1064);
                            GM_ST(uint8_t, ((uint8_t *)&t1064 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1064 + 16), t1061);
                            gm_b0_1 t1065 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1057, &t1064, t1063);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1066 = gm_l1;
                            gm_t88rcucg1b7uk t1067 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1066));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1067));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1068 = gm_l0;
                        uint32_t t1069 = GM_LD(uint32_t, (((uint8_t *)&gm_l133) + 8));
                        void * t1070 = gm_l1;
                        gm_tl874t2atnlh3 t1071 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1070) + 72));
                        gm_t9i5p4vfocfbn t1072;
                        memset(&t1072, 0, sizeof t1072);
                        GM_ST(uint8_t, ((uint8_t *)&t1072 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1072 + 16), t1069);
                        gm_b0_1 t1073 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1068, &t1072, t1071);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1074 = gm_l1;
                        gm_t88rcucg1b7uk t1075 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1074));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1075));
                    }
                    goto gm_lb1;
                }
gm_lb105:;
                {
                    uint8_t t1076 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1077 = (uint8_t)(t1076 == ((uint8_t)52ULL));
                    if (!t1077) {
                        goto gm_lb106;
                    }
                    uint32_t t1078 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l134 = t1078;
                    void * t1079 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l135 = t1079;
                    {
                        void * t1080 = gm_l0;
                        void * t1081 = gm_l135;
                        gm_f_expr_tp86bm9((void *)&F.l136, (void *)NULL, cx, NULL, t1080, t1081);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint32_t t1082 = gm_l134;
                    uint8_t t1083 = (!(t1082 == ((uint32_t)0ULL)));
                    if (t1083) {
                        {
                            {
                                {
                                    void * t1084 = gm_l2;
                                    void * t1085 = gm_l135;
                                    gm_t88rcucg1b7uk t1086 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1085));
                                    gm_f_layout_a5ovnrm((void *)&gm_l170, (void *)NULL, cx, NULL, t1084, t1086);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t1087 = GM_LD(uint64_t, ((uint8_t *)&gm_l170));
                                uint8_t t1088 = (t1087 > ((uint64_t)0ULL));
                                if (!t1088) {
                                    goto gm_lb108;
                                }
                                void * t1089 = gm_l0;
                                void * t1090 = gm_l135;
                                uint8_t t1091 = gm_f_diverges_p3okmol(t1089, t1090);
                                uint8_t t1092 = (uint8_t)!t1091;
                                if (!t1092) {
                                    goto gm_lb108;
                                }
                                {
                                    gm_t7b7esi3n9r90 t1093 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l136));
                                    GM_ST(uint8_t, (uint8_t *)&F.l137 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l137 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l137 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l137 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l137), t1093);
                                    ((uint8_t *)&F.l137)[48] = 1;
                                }
                                goto gm_lb107;
                            }
gm_lb108:;
                            memset(&F.l137, 0, sizeof F.l137);
                        }
gm_lb107:;
                        {
                            void * t1094 = gm_l0;
                            uint32_t t1095 = gm_l134;
                            gm_t7pnmbsgd9mnq t1096;
                            GM_ST(uint8_t, (uint8_t *)&t1096 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1096 + 2, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1096 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1096 + 0), ((uint8_t)2ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t1096 + 4), t1095);
                            gm_tf8kfhcnval78 t1097 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l137));
                            gm_t7dcjsiqi95h3 t1098;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1098 + 0), t1096);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1098 + 16), t1097);
                            void * t1099 = gm_l1;
                            gm_tl874t2atnlh3 t1100 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1099) + 72));
                            gm_t9i5p4vfocfbn t1101;
                            memset(&t1101, 0, sizeof t1101);
                            GM_ST(uint8_t, ((uint8_t *)&t1101 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1101 + 16), t1098);
                            gm_b0_1 t1102 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1094, &t1101, t1100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1103 = gm_l1;
                            gm_t88rcucg1b7uk t1104 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1103));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1104));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1105 = gm_l0;
                        gm_t7b7esi3n9r90 t1106 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l136));
                        gm_tf8kfhcnval78 t1107;
                        GM_ST(uint8_t, (uint8_t *)&t1107 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1107 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1107 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t1107 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1107), t1106);
                        ((uint8_t *)&t1107)[48] = 1;
                        void * t1108 = gm_l1;
                        gm_tl874t2atnlh3 t1109 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1108) + 72));
                        gm_t9i5p4vfocfbn t1110;
                        memset(&t1110, 0, sizeof t1110);
                        GM_ST(uint8_t, ((uint8_t *)&t1110 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1110 + 16), t1107);
                        gm_b0_1 t1111 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1105, &t1110, t1109);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1112 = gm_l1;
                        gm_t88rcucg1b7uk t1113 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1112));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1113));
                    }
                    goto gm_lb1;
                }
gm_lb106:;
            }
            {
                {
                    uint8_t t1114 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1115 = (uint8_t)(t1114 == ((uint8_t)53ULL));
                    if (!t1115) {
                        goto gm_lb109;
                    }
                    void * t1116 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l138 = t1116;
                    {
                        void * t1117 = gm_l0;
                        void * t1118 = gm_l138;
                        gm_f_expr_tp86bm9((void *)&F.l139, (void *)NULL, cx, NULL, t1117, t1118);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1119 = gm_l0;
                        gm_t7b7esi3n9r90 t1120 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l139));
                        void * t1121 = gm_l1;
                        gm_tl874t2atnlh3 t1122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1121) + 72));
                        gm_t9i5p4vfocfbn t1123;
                        memset(&t1123, 0, sizeof t1123);
                        GM_ST(uint8_t, ((uint8_t *)&t1123 + 0), ((uint8_t)34ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1123 + 16), t1120);
                        gm_b0_1 t1124 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1119, &t1123, t1122);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1125 = gm_l1;
                        gm_t88rcucg1b7uk t1126 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1125));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1126));
                    }
                    goto gm_lb1;
                }
gm_lb109:;
                {
                    uint8_t t1127 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1128 = (uint8_t)(t1127 == ((uint8_t)45ULL));
                    if (!t1128) {
                        goto gm_lb110;
                    }
                    void * t1129 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l140 = t1129;
                    gm_b16_8 t1130 = GM_LD(gm_b16_8, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l141 = t1130;
                    void * t1131 = gm_l0;
                    void * t1132 = gm_l1;
                    void * t1133 = gm_l140;
                    gm_b16_8 t1134 = gm_l141;
                    gm_f_match_expr_rfas5u2((void *)&gm_l142, (void *)NULL, cx, NULL, t1131, t1132, t1133, t1134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb110:;
                {
                    void * t1135 = gm_l0;
                    void * t1136 = gm_l1;
                    gm_f_escape_avsr9t6((void *)&gm_l142, (void *)NULL, cx, NULL, t1135, t1136);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb111:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 214, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l142), 48);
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
__attribute__((aligned(4))) void gm_f_expr_tp86bm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expr_tp86bm9 F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* bytes */
    gm_b16_8 gm_l6; /* bytes */
    uint32_t gm_l7; /* d */
    void * gm_l8; /* x */
    uint32_t gm_l10; /* d */
    gm_tao63pk3r18v5 gm_l11; /* sl */
    gm_t3dcoc7077t1q gm_l12; /* x */
    void * gm_l13; /* x */
    uint8_t gm_l14; /* is_result */
    uint32_t gm_l16; /* present */
    gm_t083kd7b1kkag gm_l17; /* x */
    void * gm_l18; /* t */
    uint32_t gm_l19; /* d */
    void * gm_l20; /* x */
    void * gm_l21; /* x */
    uint32_t gm_l23; /* l */
    uint32_t gm_l24; /* d */
    void * gm_l25; /* elem */
    void * gm_l26; /* container */
    uint8_t gm_l27; /* negated */
    uint32_t gm_l30; /* d */
    void * gm_l31; /* k */
    void * gm_l32; /* v */
    void * gm_l35; /* k */
    void * gm_l38; /* w */
    gm_tiilmfd16v3fc gm_l39; /* eff */
    uint32_t gm_l40; /* op */
    void * gm_l41; /* f */
    void * gm_l44; /* t */
    gm_b16_8 gm_l45; /* args */
    double gm_l46; /* x */
    uint8_t gm_l47; /* b */
    uint32_t gm_l49; /* d */
    gm_tl874t2atnlh3 gm_l50; /* span */
    gm_tl874t2atnlh3 gm_l52; /* span */
    uint32_t gm_l53; /* f */
    uint32_t gm_l54; /* d */
    void * gm_l55; /* base */
    uint32_t gm_l56; /* index */
    uint32_t gm_l58; /* d */
    void * gm_l60; /* x */
    void * gm_l62; /* x */
    void * gm_l64; /* x */
    uint32_t gm_l66; /* d */
    uint32_t gm_l67; /* f */
    uint32_t gm_l68; /* d */
    uint32_t gm_l69; /* f */
    uint32_t gm_l70; /* d */
    uint32_t gm_l71; /* h */
    uint32_t gm_l72; /* d */
    gm_t9qkh0rsooc8d gm_l73; /* op */
    void * gm_l74; /* x */
    uint32_t gm_l76; /* d */
    gm_ts6oqppjh0ba3 gm_l77; /* op */
    void * gm_l78; /* l */
    void * gm_l79; /* r */
    uint32_t gm_l82; /* d */
    void * gm_l83; /* l */
    void * gm_l84; /* r */
    uint8_t gm_l85; /* negated */
    uint32_t gm_l88; /* d */
    uint8_t gm_l89; /* is_and */
    void * gm_l90; /* l */
    void * gm_l91; /* r */
    gm_tmn7n0n9raou5 gm_l92; /* kind */
    void * gm_l93; /* x */
    uint32_t gm_l95; /* d */
    gm_t15hmfia7l7vj gm_l96; /* op */
    gm_b16_8 gm_l97; /* args */
    gm_b16_8 gm_l98; /* vals */
    uint32_t gm_l99; /* d */
    gm_b16_8 gm_l101; /* args */
    uint32_t gm_l102; /* f */
    gm_tiilmfd16v3fc gm_l103; /* eff */
    uint32_t gm_l104; /* op */
    void * gm_l105; /* x */
    gm_b16_8 gm_l107; /* vals */
    uint32_t gm_l108; /* d */
    gm_b16_8 gm_l109; /* xs */
    gm_b16_8 gm_l110; /* xs */
    gm_b16_8 gm_l111; /* vals */
    uint32_t gm_l112; /* d */
    gm_ttggq7ng4kp3p gm_l113; /* v */
    void * gm_l115; /* p */
    uint32_t gm_l116; /* d */
    void * gm_l117; /* x */
    uint32_t gm_l119; /* d */
    void * gm_l120; /* b */
    gm_trl2khmuphncd gm_l121; /* x */
    gm_teo9d4mncjfdu gm_l123; /* x */
    void * gm_l125; /* y */
    gm_tp4rm55bg84ue gm_l127; /* labels */
    uint32_t gm_l128; /* tl */
    void * gm_l129; /* v */
    uint32_t gm_l131; /* r */
    gm_te9hrk0u35rev gm_l132; /* t */
    gm_tp4rm55bg84ue gm_l133; /* labels */
    uint32_t gm_l134; /* levels */
    void * gm_l135; /* x */
    void * gm_l138; /* x */
    void * gm_l140; /* scrutinee */
    gm_b16_8 gm_l141; /* arms */
    GM_STACK_CHECK(&F, 20870u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7b7esi3n9r90 gm_l142;
    gm_tlehlk3mrhb8h gm_l143;
    gm_tbccvikg6b96e gm_l144;
    gm_tf5srh4mp4b3i gm_l145;
    gm_t7b7esi3n9r90 gm_l146;
    gm_tf8kfhcnval78 gm_l147;
    uint8_t gm_l148;
    gm_tfonjjajjj3jq gm_l149;
    gm_tbccvikg6b96e gm_l150;
    uint64_t gm_l151;
    gm_tf8kfhcnval78 gm_l152;
    gm_tf8kfhcnval78 gm_l153;
    gm_t9805qtonbsag gm_l154;
    gm_tfonjjajjj3jq gm_l155;
    gm_tbccvikg6b96e gm_l156;
    gm_tfonjjajjj3jq gm_l157;
    gm_tfonjjajjj3jq gm_l158;
    gm_tfonjjajjj3jq gm_l159;
    uint8_t gm_l160;
    gm_tlehlk3mrhb8h gm_l161;
    uint8_t gm_l162;
    gm_tbccvikg6b96e gm_l163;
    uint8_t gm_l164;
    gm_tbccvikg6b96e gm_l165;
    gm_t7isn7qnmqh8i gm_l166;
    gm_tbccvikg6b96e gm_l167;
    gm_t9805qtonbsag gm_l168;
    gm_t7isn7qnmqh8i gm_l169;
    gm_tbccvikg6b96e gm_l170;
    {
        void * t113 = gm_l0;
        void * t114 = GM_LD(void *, ((uint8_t *)t113));
        gm_l2 = t114;
        void * t115 = gm_l1;
        {
            {
                {
                    uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)0ULL));
                    if (!t117) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t115) + 8) + 8), 48);
                    }
                    {
                        void * t118 = gm_l2;
                        void * t119 = (void *)(((uint8_t *)t118) + 8);
                        void * t120 = gm_l1;
                        gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t120));
                        gm_f_kind_jcnt4hm((void *)&gm_l143, t119, GM_CONV(gm_csguankko4lmhd, t121));
                    }
                    {
                        {
                            uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l143) + 0));
                            uint8_t t123 = (uint8_t)(t122 == ((uint8_t)3ULL));
                            if (!t123) {
                                goto gm_lb4;
                            }
                            {
                                void * t124 = gm_l0;
                                void * t125 = gm_l1;
                                gm_t5sshbe29di0m t126;
                                gm_f_from_int_ofjuoqh_sso7d0d((void *)&t126, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                double t127 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &t126);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_float_value_o4b87lc_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t124, t125, t127);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb4:;
                        {
                            goto gm_lb3;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 216, 13);
                    }
gm_lb3:;
                    void * t128 = gm_l2;
                    void * t129 = (void *)(((uint8_t *)t128) + 8);
                    void * t130 = gm_l1;
                    gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t130));
                    uint8_t t132 = gm_f_is_integer_8d4f9ek(t129, GM_CONV(gm_csguankko4lmhd, t131));
                    uint8_t t133 = (uint8_t)!t132;
                    if (t133) {
                        void * t134 = gm_l0;
                        void * t135 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t134, t135);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t136 = gm_l2;
                        void * t137 = gm_l1;
                        gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l144, (void *)NULL, cx, NULL, t136, t138);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t139 = GM_LD(uint64_t, ((uint8_t *)&gm_l144));
                    uint8_t t140 = (t139 > ((uint64_t)8ULL));
                    if (t140) {
                        void * t141 = gm_l1;
                        gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t141));
                        unsigned __int128 t143 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                        gm_tl5jbgvjjt15g t144;
                        GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 8, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t144 + 0), t142);
                        GM_ST(unsigned __int128, ((uint8_t *)&t144 + 16), t143);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tl5jbgvjjt15g, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t144);
                        goto gm_fdone;
                    }
                    {
                        gm_tf5srh4mp4b3i t145 = gm_f_int_bits_6bio9a8(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                        gm_l145 = t145;
                    }
                    uint8_t t146 = (uint8_t)((((uint8_t *)&gm_l145))[8] != 0);
                    if (t146) {
                        uint64_t t147 = GM_LD(uint64_t, ((uint8_t *)&gm_l145));
                        gm_l4 = t147;
                    } else {
                        void * t148 = gm_l0;
                        void * t149 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t150 = gm_l0;
                        void * t151 = gm_l1;
                        gm_t88rcucg1b7uk t152 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t151));
                        uint64_t t153 = gm_l4;
                        gm_f_word_1sfojus_sso7d0d((void *)&gm_l147, (void *)NULL, cx, NULL, t150, t152, t153);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t154 = (uint8_t)((((uint8_t *)&gm_l147))[48] != 0);
                    if (t154) {
                        memmove(((uint8_t *)&gm_l146), ((uint8_t *)&gm_l147), 48);
                    } else {
                        void * t155 = gm_l0;
                        void * t156 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&gm_l146, (void *)NULL, cx, NULL, t155, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l142), ((uint8_t *)&gm_l146), 48);
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t157 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t158 = (uint8_t)(t157 == ((uint8_t)4ULL));
                            if (!t158) {
                                goto gm_lb8;
                            }
                            gm_b16_8 t159 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l5 = t159;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t160 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)5ULL));
                            if (!t161) {
                                goto gm_lb9;
                            }
                            gm_b16_8 t162 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l5 = t162;
                            goto gm_lb7;
                        }
gm_lb9:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    void * t163 = gm_l0;
                    void * t164 = gm_l1;
                    gm_t88rcucg1b7uk t165 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t164));
                    uint32_t t166 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t163, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t166;
                    {
                        void * t167 = gm_l0;
                        uint32_t t168 = gm_l7;
                        gm_b16_8 t169 = gm_l5;
                        void * t170 = gm_l1;
                        {
                            {
                                uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t170) + 8) + 0));
                                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)5ULL));
                                if (!t172) {
                                    goto gm_lb11;
                                }
                                gm_l148 = ((uint8_t)1);
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                gm_l148 = ((uint8_t)0);
                                goto gm_lb10;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 227, 36);
                        }
gm_lb10:;
                        uint8_t t173 = gm_l148;
                        gm_trt0mvq732stt t174;
                        GM_ST(uint32_t, (uint8_t *)&t174 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t174 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t174 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t174 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t174 + 0), t168);
                        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 8), t169);
                        GM_ST(uint8_t, ((uint8_t *)&t174 + 24), t173);
                        void * t175 = gm_l1;
                        gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t175) + 72));
                        gm_t9i5p4vfocfbn t177;
                        memset(&t177, 0, sizeof t177);
                        GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_trt0mvq732stt, ((uint8_t *)&t177 + 16), t174);
                        gm_b0_1 t178 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t167, &t177, t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t179 = gm_l7;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t179);
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t180 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t181 = (uint8_t)(t180 == ((uint8_t)7ULL));
                    if (!t181) {
                        goto gm_lb13;
                    }
                    void * t182 = gm_l1;
                    gm_t88rcucg1b7uk t183 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t182));
                    memset(&gm_l142, 0, sizeof gm_l142);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)4ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l142 + 16), t183);
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t184 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)38ULL));
                    if (!t185) {
                        goto gm_lb14;
                    }
                    void * t186 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l8 = t186;
                    {
                        void * t187 = gm_l0;
                        void * t188 = gm_l8;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l9, (void *)NULL, cx, NULL, t187, t188);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t189 = gm_l0;
                    void * t190 = gm_l1;
                    gm_t88rcucg1b7uk t191 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t190));
                    uint32_t t192 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t189, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t192;
                    {
                        void * t193 = gm_l0;
                        uint32_t t194 = gm_l10;
                        gm_t7b7esi3n9r90 t195 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l9));
                        gm_tf4lk4crue8vt t196;
                        GM_ST(uint32_t, (uint8_t *)&t196 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t196 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t196 + 0), t194);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t196 + 16), t195);
                        void * t197 = gm_l1;
                        gm_tl874t2atnlh3 t198 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t197) + 72));
                        gm_t9i5p4vfocfbn t199;
                        memset(&t199, 0, sizeof t199);
                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)11ULL));
                        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t199 + 16), t196);
                        gm_b0_1 t200 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t193, &t199, t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t201 = gm_l10;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t201);
                    }
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t202 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t203 = (uint8_t)(t202 == ((uint8_t)21ULL));
                    if (!t203) {
                        goto gm_lb15;
                    }
                    {
                        memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t115) + 8) + 8), 32);
                    }
                    {
                        void * t204 = gm_l0;
                        void * t205 = gm_l1;
                        gm_tao63pk3r18v5 t206 = GM_LD(gm_tao63pk3r18v5, ((uint8_t *)&gm_l11));
                        gm_f_slice_dup5j25_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t204, t205, &t206);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t207 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t208 = (uint8_t)(t207 == ((uint8_t)42ULL));
                    if (!t208) {
                        goto gm_lb16;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t115) + 8) + 8), 24);
                    }
                    {
                        void * t209 = gm_l0;
                        void * t210 = gm_l1;
                        gm_t3dcoc7077t1q t211 = GM_LD(gm_t3dcoc7077t1q, ((uint8_t *)&gm_l12));
                        gm_f_else_expr_lrum9ir_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t209, t210, &t211);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t213 = (uint8_t)(t212 == ((uint8_t)41ULL));
                    if (!t213) {
                        goto gm_lb17;
                    }
                    void * t214 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l13 = t214;
                    uint8_t t215 = GM_LD(uint8_t, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l14 = t215;
                    {
                        void * t216 = gm_l0;
                        void * t217 = gm_l13;
                        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l149, (void *)NULL, cx, NULL, t216, t217);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t218 = (uint8_t)((((uint8_t *)&gm_l149))[56] != 0);
                    if (t218) {
                        memmove(((uint8_t *)&F.l15), ((uint8_t *)&gm_l149), 56);
                    } else {
                        void * t219 = gm_l0;
                        void * t220 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t219, t220);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t221 = gm_l0;
                    void * t222 = gm_l2;
                    void * t223 = (void *)(((uint8_t *)t222) + 8);
                    gm_t88rcucg1b7uk t224 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t225 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t221, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t225;
                    {
                        void * t226 = gm_l0;
                        uint32_t t227 = gm_l16;
                        uint8_t t228 = gm_l14;
                        gm_tlg23kb3oj23s t229 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t3349g713hmcr t230;
                        GM_ST(uint32_t, (uint8_t *)&t230 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t230 + 65, 0);
                        GM_ST(uint16_t, (uint8_t *)&t230 + 66, 0);
                        GM_ST(uint32_t, (uint8_t *)&t230 + 68, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t230 + 0), t227);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t230 + 8), t229);
                        GM_ST(uint8_t, ((uint8_t *)&t230 + 64), t228);
                        void * t231 = gm_l1;
                        gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t231) + 72));
                        gm_t9i5p4vfocfbn t233;
                        memset(&t233, 0, sizeof t233);
                        GM_ST(uint8_t, ((uint8_t *)&t233 + 0), ((uint8_t)23ULL));
                        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t233 + 16), t230);
                        gm_b0_1 t234 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t226, &t233, t232);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t235 = gm_l0;
                        uint32_t t236 = gm_l16;
                        uint8_t t237 = gm_l14;
                        gm_t7b7esi3n9r90 t238;
                        memset(&t238, 0, sizeof t238);
                        GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t238 + 16), t236);
                        gm_tlg23kb3oj23s t239 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t6j9ipvj0d6k5 t240;
                        GM_ST(uint8_t, (uint8_t *)&t240 + 105, 0);
                        GM_ST(uint16_t, (uint8_t *)&t240 + 106, 0);
                        GM_ST(uint32_t, (uint8_t *)&t240 + 108, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t240 + 0), t238);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t240 + 48), t239);
                        GM_ST(uint8_t, ((uint8_t *)&t240 + 104), t237);
                        gm_tkj0hg83g38nr t241;
                        memset(&t241, 0, sizeof t241);
                        GM_ST(uint8_t, ((uint8_t *)&t241 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t6j9ipvj0d6k5, ((uint8_t *)&t241 + 16), t240);
                        void * t242 = gm_l1;
                        gm_tl874t2atnlh3 t243 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t242) + 72));
                        gm_t9i5p4vfocfbn t244;
                        GM_ST(uint8_t, (uint8_t *)&t244 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t244 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t244 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t244 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t244 + 0), ((uint8_t)26ULL));
                        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t244 + 16), t241);
                        gm_b0_1 t245 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t235, &t244, t243);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t246 = gm_l2;
                        void * t247 = gm_l1;
                        gm_t88rcucg1b7uk t248 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t247));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l150, (void *)NULL, cx, NULL, t246, t248);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t249 = GM_LD(uint64_t, ((uint8_t *)&gm_l150));
                    uint8_t t250 = ((t249 == ((uint64_t)0ULL)));
                    if (t250) {
                        void * t251 = gm_l1;
                        gm_t88rcucg1b7uk t252 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t251));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t252));
                        goto gm_fdone;
                    }
                    {
                        void * t253 = gm_l0;
                        void * t254 = gm_l0;
                        void * t255 = gm_l13;
                        gm_t88rcucg1b7uk t256 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t255));
                        gm_tlg23kb3oj23s t257 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        uint64_t t258 = gm_f_payload_off_o6q9s7n_sso7d0d((void *)NULL, cx, NULL, t254, t256);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t259 = gm_l1;
                        gm_t88rcucg1b7uk t260 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t259));
                        gm_tlcm4lvu3g1a8 t261;
                        GM_ST(uint32_t, (uint8_t *)&t261 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t261 + 0), t258);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t261 + 8), t260);
                        gm_tfqmtuprvunod t262;
                        memset(&t262, 0, sizeof t262);
                        GM_ST(uint8_t, ((uint8_t *)&t262 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t262 + 16), t261);
                        gm_tlg23kb3oj23s t263;
                        gm_f_project_6hpd48e_sso7d0d((void *)&t263, (void *)NULL, cx, NULL, &t257, &t262);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t264 = gm_l1;
                        gm_t88rcucg1b7uk t265 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t264));
                        void * t266 = gm_l1;
                        gm_tl874t2atnlh3 t267 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t266) + 72));
                        gm_f_load_go4fgkp_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t253, &t263, t265, t267);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t268 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t269 = (uint8_t)(t268 == ((uint8_t)43ULL));
                    if (!t269) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&gm_l17), ((((uint8_t *)t115) + 8) + 8), 24);
                    }
                    {
                        void * t270 = gm_l0;
                        void * t271 = gm_l1;
                        gm_t083kd7b1kkag t272 = GM_LD(gm_t083kd7b1kkag, ((uint8_t *)&gm_l17));
                        gm_f_try_expr_2gjs5f7_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t270, t271, &t272);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t273 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)58ULL));
                    if (!t274) {
                        goto gm_lb19;
                    }
                    void * t275 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l18 = t275;
                    void * t276 = gm_l0;
                    void * t277 = gm_l1;
                    gm_t88rcucg1b7uk t278 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t277));
                    uint32_t t279 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t276, t278);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t279;
                    {
                        void * t280 = gm_l0;
                        uint32_t t281 = gm_l19;
                        void * t282 = gm_l18;
                        gm_ttggq7ng4kp3p t283;
                        GM_ST(uint32_t, (uint8_t *)&t283 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t283 + 0), t281);
                        GM_ST(void *, ((uint8_t *)&t283 + 8), t282);
                        void * t284 = gm_l1;
                        gm_tl874t2atnlh3 t285 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t284) + 72));
                        gm_t9i5p4vfocfbn t286;
                        memset(&t286, 0, sizeof t286);
                        GM_ST(uint8_t, ((uint8_t *)&t286 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t286 + 16), t283);
                        gm_b0_1 t287 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t280, &t286, t285);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t288 = gm_l19;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t288);
                    }
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    {
                        {
                            uint8_t t289 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t290 = (uint8_t)(t289 == ((uint8_t)25ULL));
                            if (!t290) {
                                goto gm_lb22;
                            }
                            void * t291 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                            gm_l20 = t291;
                            goto gm_lb21;
                        }
gm_lb22:;
                        {
                            uint8_t t292 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t293 = (uint8_t)(t292 == ((uint8_t)26ULL));
                            if (!t293) {
                                goto gm_lb23;
                            }
                            void * t294 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                            gm_l20 = t294;
                            goto gm_lb21;
                        }
gm_lb23:;
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        void * t295 = gm_l0;
                        void * t296 = gm_l20;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l22, (void *)NULL, cx, NULL, t295, t296);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t297 = gm_l0;
                    void * t298 = gm_l20;
                    gm_t88rcucg1b7uk t299 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t298));
                    uint32_t t300 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t297, t299);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t300;
                    void * t301 = gm_l0;
                    void * t302 = GM_LD(void *, (((uint8_t *)t301) + 16));
                    uint64_t t303 = GM_LD(uint64_t, ((((uint8_t *)t301) + 16) + 8));
                    uint32_t t304 = gm_l23;
                    if ((uintptr_t)t304 >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)t304, t303, gm_srccujoh2vgr9aq, 256, 13);
                    GM_ST(uint8_t, ((((uint8_t *)t302) + (uintptr_t)t304 * 32) + 25), ((uint8_t)1));
                    {
                        void * t305 = gm_l0;
                        uint32_t t306 = gm_l23;
                        gm_tlg23kb3oj23s t307;
                        gm_f_local_place_qnf3mb2((void *)&t307, t306);
                        gm_t7b7esi3n9r90 t308 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l22));
                        gm_t6fp3q71vjrmk t309;
                        GM_ST(uint64_t, (uint8_t *)&t309 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t309 + 0), t307);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t309 + 64), t308);
                        void * t310 = gm_l20;
                        gm_tl874t2atnlh3 t311 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t310) + 72));
                        gm_t9i5p4vfocfbn t312;
                        memset(&t312, 0, sizeof t312);
                        GM_ST(uint8_t, ((uint8_t *)&t312 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t312 + 16), t309);
                        gm_b0_1 t313 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t305, &t312, t311);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t314 = gm_l0;
                    void * t315 = gm_l1;
                    gm_t88rcucg1b7uk t316 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t315));
                    uint32_t t317 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t314, t316);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l24 = t317;
                    {
                        void * t318 = gm_l0;
                        uint32_t t319 = gm_l24;
                        uint32_t t320 = gm_l23;
                        gm_tlg23kb3oj23s t321;
                        gm_f_local_place_qnf3mb2((void *)&t321, t320);
                        gm_tlpcrb3vu6o2d t322;
                        GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t322 + 0), t319);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t322 + 8), t321);
                        void * t323 = gm_l1;
                        gm_tl874t2atnlh3 t324 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t323) + 72));
                        gm_t9i5p4vfocfbn t325;
                        memset(&t325, 0, sizeof t325);
                        GM_ST(uint8_t, ((uint8_t *)&t325 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t325 + 16), t322);
                        gm_b0_1 t326 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t318, &t325, t324);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t327 = gm_l24;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t327);
                    }
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t328 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t329 = (uint8_t)(t328 == ((uint8_t)46ULL));
                    if (!t329) {
                        goto gm_lb24;
                    }
                    void * t330 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l25 = t330;
                    void * t331 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l26 = t331;
                    uint8_t t332 = GM_LD(uint8_t, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l27 = t332;
                    {
                        void * t333 = gm_l0;
                        void * t334 = gm_l25;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l28, (void *)NULL, cx, NULL, t333, t334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t335 = gm_l0;
                        void * t336 = gm_l26;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l29, (void *)NULL, cx, NULL, t335, t336);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t337 = gm_l0;
                    void * t338 = gm_l1;
                    gm_t88rcucg1b7uk t339 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t338));
                    uint32_t t340 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t337, t339);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l30 = t340;
                    {
                        void * t341 = gm_l0;
                        uint32_t t342 = gm_l30;
                        uint8_t t343 = gm_l27;
                        gm_t7b7esi3n9r90 t344 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l28));
                        gm_t7b7esi3n9r90 t345 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l29));
                        gm_tr6ll1dg9imrl t346;
                        GM_ST(uint8_t, (uint8_t *)&t346 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t346 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t346 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t346 + 0), t342);
                        GM_ST(uint8_t, ((uint8_t *)&t346 + 4), t343);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t346 + 16), t344);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t346 + 64), t345);
                        void * t347 = gm_l1;
                        gm_tl874t2atnlh3 t348 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t347) + 72));
                        gm_t9i5p4vfocfbn t349;
                        memset(&t349, 0, sizeof t349);
                        GM_ST(uint8_t, ((uint8_t *)&t349 + 0), ((uint8_t)20ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t349 + 16), t346);
                        gm_b0_1 t350 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t341, &t349, t348);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t351 = gm_l30;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t351);
                    }
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t352 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t353 = (uint8_t)(t352 == ((uint8_t)54ULL));
                    if (!t353) {
                        goto gm_lb25;
                    }
                    void * t354 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l31 = t354;
                    void * t355 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l32 = t355;
                    {
                        void * t356 = gm_l0;
                        void * t357 = gm_l31;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l33, (void *)NULL, cx, NULL, t356, t357);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t358 = gm_l0;
                        void * t359 = gm_l32;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l34, (void *)NULL, cx, NULL, t358, t359);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t360 = gm_l0;
                        gm_t7b7esi3n9r90 t361 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l33));
                        gm_t7b7esi3n9r90 t362 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l34));
                        gm_tthvfhsvm2g0s t363;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t363 + 0), t361);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t363 + 48), t362);
                        void * t364 = gm_l1;
                        gm_tl874t2atnlh3 t365 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t364) + 72));
                        gm_t9i5p4vfocfbn t366;
                        memset(&t366, 0, sizeof t366);
                        GM_ST(uint8_t, ((uint8_t *)&t366 + 0), ((uint8_t)40ULL));
                        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t366 + 16), t363);
                        gm_b0_1 t367 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t360, &t366, t365);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t368 = gm_l1;
                        gm_t88rcucg1b7uk t369 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t368));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t369));
                    }
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t370 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t371 = (uint8_t)(t370 == ((uint8_t)55ULL));
                    if (!t371) {
                        goto gm_lb26;
                    }
                    void * t372 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l35 = t372;
                    {
                        void * t373 = gm_l0;
                        void * t374 = gm_l35;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l36, (void *)NULL, cx, NULL, t373, t374);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t375 = gm_l0;
                        gm_t7b7esi3n9r90 t376 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l36));
                        void * t377 = gm_l1;
                        gm_tl874t2atnlh3 t378 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t377) + 72));
                        gm_t9i5p4vfocfbn t379;
                        memset(&t379, 0, sizeof t379);
                        GM_ST(uint8_t, ((uint8_t *)&t379 + 0), ((uint8_t)41ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t379 + 16), t376);
                        gm_b0_1 t380 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t375, &t379, t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t381 = gm_l1;
                        gm_t88rcucg1b7uk t382 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t381));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t382));
                    }
                    goto gm_lb1;
                }
gm_lb26:;
                {
                    uint8_t t383 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t384 = (uint8_t)(t383 == ((uint8_t)60ULL));
                    if (!t384) {
                        goto gm_lb27;
                    }
                    {
                        memmove(((uint8_t *)&F.l37), ((((uint8_t *)t115) + 8) + 8), 40);
                    }
                    {
                        void * t385 = gm_l0;
                        void * t386 = gm_l1;
                        gm_t710lsrq1m8gk t387 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l37));
                        gm_f_with_expr_g16bcnu_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t385, t386, &t387);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t388 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t389 = (uint8_t)(t388 == ((uint8_t)56ULL));
                    if (!t389) {
                        goto gm_lb28;
                    }
                    void * t390 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l38 = t390;
                    void * t391 = gm_l38;
                    {
                        {
                            uint8_t t392 = GM_LD(uint8_t, (((uint8_t *)t391) + 0));
                            uint8_t t393 = (uint8_t)(t392 == ((uint8_t)0ULL));
                            if (!t393) {
                                goto gm_lb30;
                            }
                            {
                                memmove(((uint8_t *)&gm_l39), (((uint8_t *)t391) + 8), 24);
                            }
                            uint32_t t394 = GM_LD(uint32_t, ((((uint8_t *)t391) + 8) + 24));
                            gm_l40 = t394;
                            {
                                uint32_t t395 = gm_l40;
                                gm_tiilmfd16v3fc t396 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l39));
                                gm_t419mo45g7j0a t397;
                                GM_ST(uint32_t, (uint8_t *)&t397 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t397 + 0), t396);
                                GM_ST(uint32_t, ((uint8_t *)&t397 + 24), t395);
                                GM_ST(uint8_t, (uint8_t *)&F.l42 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l42 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l42 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l42 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l42 + 16), t397);
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                        {
                            uint8_t t398 = GM_LD(uint8_t, (((uint8_t *)t391) + 0));
                            uint8_t t399 = (uint8_t)(t398 == ((uint8_t)1ULL));
                            if (!t399) {
                                goto gm_lb31;
                            }
                            void * t400 = GM_LD(void *, (((uint8_t *)t391) + 8));
                            gm_l41 = t400;
                            {
                                void * t401 = gm_l0;
                                void * t402 = gm_l41;
                                gm_t7b7esi3n9r90 t403;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t403, (void *)NULL, cx, NULL, t401, t402);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l42 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l42 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l42 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l42 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l42 + 16), t403);
                            }
                            goto gm_lb29;
                        }
gm_lb31:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 282, 26);
                    }
gm_lb29:;
                    {
                        memset(&F.l43, 0, sizeof F.l43);
                    }
                    {
                        {
                            void * t404 = gm_l38;
                            uint8_t t405 = (uint8_t)(GM_LD(void *, (((uint8_t *)t404) + 88)) != 0);
                            if (!t405) {
                                goto gm_lb33;
                            }
                            void * t406 = GM_LD(void *, (((uint8_t *)t404) + 88));
                            gm_l44 = t406;
                            {
                                void * t407 = gm_l0;
                                void * t408 = gm_l44;
                                gm_t7b7esi3n9r90 t409;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t409, (void *)NULL, cx, NULL, t407, t408);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l43 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l43 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l43 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l43 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l43), t409);
                                ((uint8_t *)&F.l43)[48] = 1;
                            }
                            goto gm_lb32;
                        }
gm_lb33:;
                    }
gm_lb32:;
                    void * t410 = gm_l0;
                    void * t411 = gm_l38;
                    gm_b16_8 t412 = GM_LD(gm_b16_8, (((uint8_t *)t411) + 72));
                    gm_b16_8 t413 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t410, t412);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l45 = t413;
                    {
                        void * t414 = gm_l0;
                        void * t415 = gm_l38;
                        gm_b16_8 t416 = GM_LD(gm_b16_8, (((uint8_t *)t415) + 40));
                        void * t417 = gm_l38;
                        gm_b16_8 t418 = GM_LD(gm_b16_8, (((uint8_t *)t417) + 56));
                        gm_b16_8 t419 = gm_l45;
                        gm_t9i04n6j2d1gi t420 = GM_LD(gm_t9i04n6j2d1gi, ((uint8_t *)&F.l42));
                        gm_tf8kfhcnval78 t421 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l43));
                        gm_tihh2qes0hpd4 t422;
                        GM_ST(gm_t9i04n6j2d1gi, ((uint8_t *)&t422 + 0), t420);
                        GM_ST(gm_b16_8, ((uint8_t *)&t422 + 64), t416);
                        GM_ST(gm_b16_8, ((uint8_t *)&t422 + 80), t418);
                        GM_ST(gm_b16_8, ((uint8_t *)&t422 + 96), t419);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t422 + 112), t421);
                        void * t423 = gm_l1;
                        gm_tl874t2atnlh3 t424 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t423) + 72));
                        gm_t9i5p4vfocfbn t425;
                        GM_ST(uint8_t, (uint8_t *)&t425 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t425 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t425 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t425 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t425 + 192, 0);
                        GM_ST(uint64_t, (uint8_t *)&t425 + 200, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t425 + 0), ((uint8_t)13ULL));
                        GM_ST(gm_tihh2qes0hpd4, ((uint8_t *)&t425 + 16), t422);
                        gm_b0_1 t426 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t414, &t425, t424);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t427 = gm_l1;
                        gm_t88rcucg1b7uk t428 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t427));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t428));
                    }
                    goto gm_lb1;
                }
gm_lb28:;
            }
            {
                {
                    uint8_t t429 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t430 = (uint8_t)(t429 == ((uint8_t)1ULL));
                    if (!t430) {
                        goto gm_lb34;
                    }
                    double t431 = GM_LD(double, ((((uint8_t *)t115) + 8) + 8));
                    gm_l46 = t431;
                    void * t432 = gm_l0;
                    void * t433 = gm_l1;
                    double t434 = gm_l46;
                    gm_f_float_value_o4b87lc_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t432, t433, t434);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t435 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t436 = (uint8_t)(t435 == ((uint8_t)3ULL));
                    if (!t436) {
                        goto gm_lb35;
                    }
                    uint8_t t437 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l47 = t437;
                    void * t438 = gm_l1;
                    gm_t88rcucg1b7uk t439 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t438));
                    uint8_t t440 = gm_l47;
                    if (t440) {
                        gm_l151 = ((uint64_t)1ULL);
                    } else {
                        gm_l151 = ((uint64_t)0ULL);
                    }
                    uint64_t t441 = gm_l151;
                    gm_tfbnciphf3261 t442;
                    GM_ST(uint32_t, (uint8_t *)&t442 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t442 + 0), t439);
                    GM_ST(uint64_t, ((uint8_t *)&t442 + 8), t441);
                    GM_ST(uint8_t, (uint8_t *)&gm_l142 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l142 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l142 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l142 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l142 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l142 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l142 + 16), t442);
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t443 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t444 = (uint8_t)(t443 == ((uint8_t)6ULL));
                    if (!t444) {
                        goto gm_lb36;
                    }
                    {
                        {
                            {
                                void * t445 = gm_l0;
                                void * t446 = gm_l1;
                                gm_t88rcucg1b7uk t447 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t446));
                                gm_f_word_1sfojus_sso7d0d((void *)&gm_l152, (void *)NULL, cx, NULL, t445, t447, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t448 = (uint8_t)((((uint8_t *)&gm_l152))[48] != 0);
                            if (!t448) {
                                goto gm_lb38;
                            }
                            {
                                memmove(((uint8_t *)&F.l48), ((uint8_t *)&gm_l152), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l48), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb38:;
                    }
gm_lb37:;
                    void * t449 = gm_l0;
                    void * t450 = gm_l1;
                    gm_t88rcucg1b7uk t451 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t450));
                    uint32_t t452 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t449, t451);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l49 = t452;
                    {
                        void * t453 = gm_l0;
                        uint32_t t454 = gm_l49;
                        gm_tf8kfhcnval78 t455;
                        memset(&t455, 0, sizeof t455);
                        gm_t9qkh0rsooc8d t456;
                        GM_ST(uint8_t, ((uint8_t *)&t456 + 0), ((uint8_t)0ULL));
                        gm_tg85uffmq8b38 t457;
                        GM_ST(uint8_t, (uint8_t *)&t457 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t457 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t457 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t457 + 0), t454);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t457 + 4), t456);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t457 + 16), t455);
                        void * t458 = gm_l1;
                        gm_tl874t2atnlh3 t459 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t458) + 72));
                        gm_t9i5p4vfocfbn t460;
                        memset(&t460, 0, sizeof t460);
                        GM_ST(uint8_t, ((uint8_t *)&t460 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t460 + 16), t457);
                        gm_b0_1 t461 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t453, &t460, t459);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t462 = gm_l49;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t462);
                    }
                    goto gm_lb1;
                }
gm_lb36:;
                {
                    {
                        {
                            uint8_t t463 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t464 = (uint8_t)(t463 == ((uint8_t)15ULL));
                            if (!t464) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            uint8_t t465 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t466 = (uint8_t)(t465 == ((uint8_t)16ULL));
                            if (!t466) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        {
                            uint8_t t467 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t468 = (uint8_t)(t467 == ((uint8_t)17ULL));
                            if (!t468) {
                                goto gm_lb43;
                            }
                            goto gm_lb40;
                        }
gm_lb43:;
                        {
                            uint8_t t469 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t470 = (uint8_t)(t469 == ((uint8_t)14ULL));
                            if (!t470) {
                                goto gm_lb44;
                            }
                            goto gm_lb40;
                        }
gm_lb44:;
                        {
                            uint8_t t471 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t472 = (uint8_t)(t471 == ((uint8_t)18ULL));
                            if (!t472) {
                                goto gm_lb45;
                            }
                            goto gm_lb40;
                        }
gm_lb45:;
                        {
                            uint8_t t473 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t474 = (uint8_t)(t473 == ((uint8_t)19ULL));
                            if (!t474) {
                                goto gm_lb46;
                            }
                            goto gm_lb40;
                        }
gm_lb46:;
                        {
                            uint8_t t475 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t476 = (uint8_t)(t475 == ((uint8_t)20ULL));
                            if (!t476) {
                                goto gm_lb47;
                            }
                            goto gm_lb40;
                        }
gm_lb47:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    {
                        {
                            void * t477 = gm_l1;
                            uint8_t t478 = GM_LD(uint8_t, ((((uint8_t *)t477) + 8) + 0));
                            uint8_t t479 = (uint8_t)(t478 == ((uint8_t)14ULL));
                            if (!t479) {
                                goto gm_lb49;
                            }
                            gm_tl874t2atnlh3 t480 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t477) + 8) + 8) + 16));
                            gm_l50 = t480;
                            {
                                void * t481 = gm_l0;
                                gm_tl874t2atnlh3 t482 = gm_l50;
                                void * t483 = gm_l1;
                                gm_t88rcucg1b7uk t484 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t483));
                                gm_f_const_word_jjfe4s1_sso7d0d((void *)&gm_l153, (void *)NULL, cx, NULL, t481, t482, t484);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t485 = (uint8_t)((((uint8_t *)&gm_l153))[48] != 0);
                            if (!t485) {
                                goto gm_lb49;
                            }
                            {
                                memmove(((uint8_t *)&F.l51), ((uint8_t *)&gm_l153), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l51), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb49:;
                    }
gm_lb48:;
                    {
                        {
                            void * t486 = gm_l1;
                            uint8_t t487 = GM_LD(uint8_t, ((((uint8_t *)t486) + 8) + 0));
                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)14ULL));
                            if (!t488) {
                                goto gm_lb51;
                            }
                            gm_tl874t2atnlh3 t489 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t486) + 8) + 8) + 16));
                            gm_l52 = t489;
                            void * t490 = gm_l0;
                            gm_tl874t2atnlh3 t491 = gm_l52;
                            void * t492 = gm_l1;
                            gm_t88rcucg1b7uk t493 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t492));
                            gm_t9805qtonbsag t494 = gm_f_const_fn_dkpfs93_sso7d0d((void *)NULL, cx, NULL, t490, t491, t493);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l154 = t494;
                            uint8_t t495 = (uint8_t)((((uint8_t *)&gm_l154))[4] != 0);
                            if (!t495) {
                                goto gm_lb51;
                            }
                            uint32_t t496 = GM_LD(uint32_t, ((uint8_t *)&gm_l154));
                            gm_l53 = t496;
                            void * t497 = gm_l0;
                            void * t498 = gm_l1;
                            gm_t88rcucg1b7uk t499 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t498));
                            uint32_t t500 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t497, t499);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l54 = t500;
                            {
                                void * t501 = gm_l0;
                                uint32_t t502 = gm_l54;
                                uint32_t t503 = gm_l53;
                                gm_tilqfqdpj446h t504;
                                GM_ST(uint8_t, (uint8_t *)&t504 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t504 + 10, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t504 + 0), t502);
                                GM_ST(uint32_t, ((uint8_t *)&t504 + 4), t503);
                                GM_ST(uint8_t, ((uint8_t *)&t504 + 8), ((uint8_t)1));
                                void * t505 = gm_l1;
                                gm_tl874t2atnlh3 t506 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t505) + 72));
                                gm_t9i5p4vfocfbn t507;
                                memset(&t507, 0, sizeof t507);
                                GM_ST(uint8_t, ((uint8_t *)&t507 + 0), ((uint8_t)16ULL));
                                GM_ST(gm_tilqfqdpj446h, ((uint8_t *)&t507 + 16), t504);
                                gm_b0_1 t508 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t501, &t507, t506);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                uint32_t t509 = gm_l54;
                                memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t509);
                                goto gm_fdone;
                            }
                        }
gm_lb51:;
                    }
gm_lb50:;
                    {
                        {
                            void * t510 = gm_l1;
                            uint8_t t511 = GM_LD(uint8_t, ((((uint8_t *)t510) + 8) + 0));
                            uint8_t t512 = (uint8_t)(t511 == ((uint8_t)19ULL));
                            if (!t512) {
                                goto gm_lb53;
                            }
                            void * t513 = GM_LD(void *, ((((uint8_t *)t510) + 8) + 8));
                            gm_l55 = t513;
                            uint32_t t514 = GM_LD(uint32_t, (((((uint8_t *)t510) + 8) + 8) + 8));
                            gm_l56 = t514;
                            void * t515 = gm_l0;
                            void * t516 = gm_l55;
                            gm_t88rcucg1b7uk t517 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t516));
                            uint8_t t518 = gm_f_is_bits_pbijkuf(t515, GM_CONV(gm_csguankko4lmhd, t517));
                            if (!t518) {
                                goto gm_lb53;
                            }
                            {
                                void * t519 = gm_l0;
                                void * t520 = gm_l55;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l57, (void *)NULL, cx, NULL, t519, t520);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t521 = gm_l0;
                            void * t522 = gm_l1;
                            gm_t88rcucg1b7uk t523 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t522));
                            uint32_t t524 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t521, t523);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l58 = t524;
                            {
                                void * t525 = gm_l0;
                                uint32_t t526 = gm_l58;
                                uint32_t t527 = gm_l56;
                                gm_t7b7esi3n9r90 t528 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l57));
                                gm_tcpisgbff1dqv t529;
                                GM_ST(uint32_t, (uint8_t *)&t529 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t529 + 8, 0);
                                GM_ST(uint32_t, (uint8_t *)&t529 + 68, 0);
                                GM_ST(uint64_t, (uint8_t *)&t529 + 72, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t529 + 0), t526);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t529 + 16), t528);
                                GM_ST(uint32_t, ((uint8_t *)&t529 + 64), t527);
                                void * t530 = gm_l1;
                                gm_tl874t2atnlh3 t531 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t530) + 72));
                                gm_t9i5p4vfocfbn t532;
                                memset(&t532, 0, sizeof t532);
                                GM_ST(uint8_t, ((uint8_t *)&t532 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tcpisgbff1dqv, ((uint8_t *)&t532 + 16), t529);
                                gm_b0_1 t533 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t525, &t532, t531);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                uint32_t t534 = gm_l58;
                                memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t534);
                                goto gm_fdone;
                            }
                        }
gm_lb53:;
                    }
gm_lb52:;
                    {
                        void * t535 = gm_l0;
                        void * t536 = gm_l1;
                        gm_f_place_oohr45n_sso7d0d((void *)&gm_l155, (void *)NULL, cx, NULL, t535, t536);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t537 = (uint8_t)((((uint8_t *)&gm_l155))[56] != 0);
                    if (t537) {
                        memmove(((uint8_t *)&F.l59), ((uint8_t *)&gm_l155), 56);
                    } else {
                        void * t538 = gm_l0;
                        void * t539 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t538, t539);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t540 = gm_l2;
                        void * t541 = gm_l1;
                        gm_t88rcucg1b7uk t542 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t541));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l156, (void *)NULL, cx, NULL, t540, t542);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t543 = GM_LD(uint64_t, ((uint8_t *)&gm_l156));
                    uint8_t t544 = ((t543 == ((uint64_t)0ULL)));
                    if (t544) {
                        void * t545 = gm_l1;
                        gm_t88rcucg1b7uk t546 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t545));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t546));
                        goto gm_fdone;
                    }
                    {
                        void * t547 = gm_l0;
                        void * t548 = gm_l1;
                        gm_t88rcucg1b7uk t549 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t548));
                        void * t550 = gm_l1;
                        gm_tl874t2atnlh3 t551 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t550) + 72));
                        gm_tlg23kb3oj23s t552 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l59));
                        gm_f_load_go4fgkp_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t547, &t552, t549, t551);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb39:;
            }
            {
                {
                    uint8_t t553 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t554 = (uint8_t)(t553 == ((uint8_t)22ULL));
                    if (!t554) {
                        goto gm_lb54;
                    }
                    void * t555 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l60 = t555;
                    {
                        void * t556 = gm_l0;
                        void * t557 = gm_l60;
                        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l157, (void *)NULL, cx, NULL, t556, t557);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t558 = (uint8_t)((((uint8_t *)&gm_l157))[56] != 0);
                    if (t558) {
                        memmove(((uint8_t *)&F.l61), ((uint8_t *)&gm_l157), 56);
                    } else {
                        void * t559 = gm_l0;
                        void * t560 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t559, t560);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t561 = gm_l0;
                        void * t562 = gm_l0;
                        gm_tlg23kb3oj23s t563 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l61));
                        uint64_t t564 = gm_f_ptr_size_lig81gu_sso7d0d((void *)NULL, cx, NULL, t562);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tb31k5l794t7p t565;
                        GM_ST(uint32_t, (uint8_t *)&t565 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t565 + 0), ((uint32_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t565 + 8), t564);
                        gm_tfqmtuprvunod t566;
                        memset(&t566, 0, sizeof t566);
                        GM_ST(uint8_t, ((uint8_t *)&t566 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t566 + 16), t565);
                        gm_tlg23kb3oj23s t567;
                        gm_f_project_6hpd48e_sso7d0d((void *)&t567, (void *)NULL, cx, NULL, &t563, &t566);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t568 = gm_l1;
                        gm_t88rcucg1b7uk t569 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t568));
                        void * t570 = gm_l1;
                        gm_tl874t2atnlh3 t571 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t570) + 72));
                        gm_f_load_go4fgkp_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t561, &t567, t569, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    uint8_t t572 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t573 = (uint8_t)(t572 == ((uint8_t)23ULL));
                    if (!t573) {
                        goto gm_lb55;
                    }
                    void * t574 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l62 = t574;
                    {
                        void * t575 = gm_l0;
                        void * t576 = gm_l62;
                        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l158, (void *)NULL, cx, NULL, t575, t576);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t577 = (uint8_t)((((uint8_t *)&gm_l158))[56] != 0);
                    if (t577) {
                        memmove(((uint8_t *)&F.l63), ((uint8_t *)&gm_l158), 56);
                    } else {
                        void * t578 = gm_l0;
                        void * t579 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t578, t579);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t580 = gm_l0;
                        gm_tb31k5l794t7p t581;
                        GM_ST(uint32_t, (uint8_t *)&t581 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t581 + 0), ((uint32_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t581 + 8), ((uint64_t)0ULL));
                        gm_tfqmtuprvunod t582;
                        memset(&t582, 0, sizeof t582);
                        GM_ST(uint8_t, ((uint8_t *)&t582 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t582 + 16), t581);
                        gm_tlg23kb3oj23s t583;
                        gm_f_project_6hpd48e_sso7d0d((void *)&t583, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l63)), &t582);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t584 = gm_l1;
                        gm_t88rcucg1b7uk t585 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t584));
                        void * t586 = gm_l1;
                        gm_tl874t2atnlh3 t587 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t586) + 72));
                        gm_f_load_go4fgkp_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t580, &t583, t585, t587);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb55:;
                {
                    uint8_t t588 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t589 = (uint8_t)(t588 == ((uint8_t)24ULL));
                    if (!t589) {
                        goto gm_lb56;
                    }
                    void * t590 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l64 = t590;
                    {
                        void * t591 = gm_l0;
                        void * t592 = gm_l64;
                        gm_f_place_oohr45n_sso7d0d((void *)&gm_l159, (void *)NULL, cx, NULL, t591, t592);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t593 = (uint8_t)((((uint8_t *)&gm_l159))[56] != 0);
                    if (t593) {
                        memmove(((uint8_t *)&F.l65), ((uint8_t *)&gm_l159), 56);
                    } else {
                        void * t594 = gm_l0;
                        void * t595 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t594, t595);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t596 = gm_l0;
                    void * t597 = (void *)((uint8_t *)&F.l65);
                    gm_f_mark_addressed_t8qojin(t596, t597);
                    void * t598 = gm_l0;
                    void * t599 = gm_l1;
                    gm_t88rcucg1b7uk t600 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t599));
                    uint32_t t601 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t598, t600);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l66 = t601;
                    {
                        void * t602 = gm_l0;
                        uint32_t t603 = gm_l66;
                        gm_tlg23kb3oj23s t604 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l65));
                        gm_tlpcrb3vu6o2d t605;
                        GM_ST(uint32_t, (uint8_t *)&t605 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t605 + 0), t603);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t605 + 8), t604);
                        void * t606 = gm_l1;
                        gm_tl874t2atnlh3 t607 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t606) + 72));
                        gm_t9i5p4vfocfbn t608;
                        memset(&t608, 0, sizeof t608);
                        GM_ST(uint8_t, ((uint8_t *)&t608 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t608 + 16), t605);
                        gm_b0_1 t609 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t602, &t608, t607);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t610 = gm_l66;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t610);
                    }
                    goto gm_lb1;
                }
gm_lb56:;
            }
            {
                {
                    uint8_t t611 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t612 = (uint8_t)(t611 == ((uint8_t)27ULL));
                    if (!t612) {
                        goto gm_lb57;
                    }
                    uint32_t t613 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l67 = t613;
                    void * t614 = gm_l0;
                    void * t615 = gm_l1;
                    gm_t88rcucg1b7uk t616 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t615));
                    uint32_t t617 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t614, t616);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l68 = t617;
                    {
                        void * t618 = gm_l0;
                        uint32_t t619 = gm_l68;
                        uint32_t t620 = gm_l67;
                        void * t621 = gm_l2;
                        void * t622 = (void *)(((uint8_t *)t621) + 8);
                        void * t623 = gm_l1;
                        gm_t88rcucg1b7uk t624 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t623));
                        gm_f_kind_jcnt4hm((void *)&gm_l161, t622, GM_CONV(gm_csguankko4lmhd, t624));
                        {
                            {
                                uint8_t t625 = GM_LD(uint8_t, (((uint8_t *)&gm_l161) + 0));
                                uint8_t t626 = (uint8_t)(t625 == ((uint8_t)15ULL));
                                if (!t626) {
                                    goto gm_lb59;
                                }
                                gm_l160 = ((uint8_t)1);
                                goto gm_lb58;
                            }
gm_lb59:;
                            {
                                gm_l160 = ((uint8_t)0);
                                goto gm_lb58;
                            }
gm_lb60:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 336, 34);
                        }
gm_lb58:;
                        uint8_t t627 = gm_l160;
                        gm_tilqfqdpj446h t628;
                        GM_ST(uint8_t, (uint8_t *)&t628 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t628 + 10, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t628 + 0), t619);
                        GM_ST(uint32_t, ((uint8_t *)&t628 + 4), t620);
                        GM_ST(uint8_t, ((uint8_t *)&t628 + 8), t627);
                        void * t629 = gm_l1;
                        gm_tl874t2atnlh3 t630 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t629) + 72));
                        gm_t9i5p4vfocfbn t631;
                        memset(&t631, 0, sizeof t631);
                        GM_ST(uint8_t, ((uint8_t *)&t631 + 0), ((uint8_t)16ULL));
                        GM_ST(gm_tilqfqdpj446h, ((uint8_t *)&t631 + 16), t628);
                        gm_b0_1 t632 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t618, &t631, t630);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t633 = gm_l68;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t633);
                    }
                    goto gm_lb1;
                }
gm_lb57:;
                {
                    uint8_t t634 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t635 = (uint8_t)(t634 == ((uint8_t)28ULL));
                    if (!t635) {
                        goto gm_lb61;
                    }
                    uint32_t t636 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l69 = t636;
                    void * t637 = gm_l0;
                    void * t638 = gm_l1;
                    gm_t88rcucg1b7uk t639 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t638));
                    uint32_t t640 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t637, t639);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l70 = t640;
                    {
                        void * t641 = gm_l0;
                        uint32_t t642 = gm_l70;
                        uint32_t t643 = gm_l69;
                        gm_tcc1rq4n1avb2 t644;
                        GM_ST(uint32_t, ((uint8_t *)&t644 + 0), t642);
                        GM_ST(uint32_t, ((uint8_t *)&t644 + 4), t643);
                        void * t645 = gm_l1;
                        gm_tl874t2atnlh3 t646 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t645) + 72));
                        gm_t9i5p4vfocfbn t647;
                        memset(&t647, 0, sizeof t647);
                        GM_ST(uint8_t, ((uint8_t *)&t647 + 0), ((uint8_t)17ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t647 + 16), t644);
                        gm_b0_1 t648 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t641, &t647, t646);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t649 = gm_l70;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t649);
                    }
                    goto gm_lb1;
                }
gm_lb61:;
                {
                    uint8_t t650 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t651 = (uint8_t)(t650 == ((uint8_t)29ULL));
                    if (!t651) {
                        goto gm_lb62;
                    }
                    uint32_t t652 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l71 = t652;
                    void * t653 = gm_l0;
                    void * t654 = gm_l1;
                    gm_t88rcucg1b7uk t655 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t654));
                    uint32_t t656 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t653, t655);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l72 = t656;
                    {
                        void * t657 = gm_l0;
                        uint32_t t658 = gm_l72;
                        uint32_t t659 = gm_l71;
                        gm_tcc1rq4n1avb2 t660;
                        GM_ST(uint32_t, ((uint8_t *)&t660 + 0), t658);
                        GM_ST(uint32_t, ((uint8_t *)&t660 + 4), t659);
                        void * t661 = gm_l1;
                        gm_tl874t2atnlh3 t662 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t661) + 72));
                        gm_t9i5p4vfocfbn t663;
                        memset(&t663, 0, sizeof t663);
                        GM_ST(uint8_t, ((uint8_t *)&t663 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t663 + 16), t660);
                        gm_b0_1 t664 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t657, &t663, t662);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t665 = gm_l72;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t665);
                    }
                    goto gm_lb1;
                }
gm_lb62:;
            }
            {
                {
                    uint8_t t666 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t667 = (uint8_t)(t666 == ((uint8_t)30ULL));
                    if (!t667) {
                        goto gm_lb63;
                    }
                    gm_t9qkh0rsooc8d t668 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t115) + 8) + 8));
                    gm_l73 = t668;
                    void * t669 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l74 = t669;
                    {
                        void * t670 = gm_l0;
                        void * t671 = gm_l74;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l75, (void *)NULL, cx, NULL, t670, t671);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t672 = gm_l0;
                    void * t673 = gm_l1;
                    gm_t88rcucg1b7uk t674 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t673));
                    uint32_t t675 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t672, t674);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l76 = t675;
                    {
                        void * t676 = gm_l0;
                        uint32_t t677 = gm_l76;
                        gm_t9qkh0rsooc8d t678 = gm_l73;
                        gm_t7b7esi3n9r90 t679 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l75));
                        gm_tbto4k5jg9fve t680;
                        GM_ST(uint8_t, (uint8_t *)&t680 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t680 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t680 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t680 + 0), t677);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t680 + 4), t678);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t680 + 16), t679);
                        void * t681 = gm_l1;
                        gm_tl874t2atnlh3 t682 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t681) + 72));
                        gm_t9i5p4vfocfbn t683;
                        memset(&t683, 0, sizeof t683);
                        GM_ST(uint8_t, ((uint8_t *)&t683 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tbto4k5jg9fve, ((uint8_t *)&t683 + 16), t680);
                        gm_b0_1 t684 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t676, &t683, t682);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t685 = gm_l76;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t685);
                    }
                    goto gm_lb1;
                }
gm_lb63:;
                {
                    uint8_t t686 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t687 = (uint8_t)(t686 == ((uint8_t)31ULL));
                    if (!t687) {
                        goto gm_lb64;
                    }
                    gm_ts6oqppjh0ba3 t688 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t115) + 8) + 8));
                    gm_l77 = t688;
                    void * t689 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l78 = t689;
                    void * t690 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l79 = t690;
                    {
                        void * t691 = gm_l0;
                        void * t692 = gm_l78;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l80, (void *)NULL, cx, NULL, t691, t692);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t693 = gm_l0;
                        void * t694 = gm_l79;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l81, (void *)NULL, cx, NULL, t693, t694);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t695 = gm_l0;
                    void * t696 = gm_l1;
                    gm_t88rcucg1b7uk t697 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t696));
                    uint32_t t698 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t695, t697);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l82 = t698;
                    {
                        void * t699 = gm_l0;
                        uint32_t t700 = gm_l82;
                        gm_ts6oqppjh0ba3 t701 = gm_l77;
                        gm_t7b7esi3n9r90 t702 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l80));
                        gm_t7b7esi3n9r90 t703 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l81));
                        gm_t1ctgp8j1v2as t704;
                        GM_ST(uint16_t, (uint8_t *)&t704 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t704 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t704 + 0), t700);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t704 + 4), t701);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t704 + 16), t702);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t704 + 64), t703);
                        void * t705 = gm_l1;
                        gm_tl874t2atnlh3 t706 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t705) + 72));
                        gm_t9i5p4vfocfbn t707;
                        memset(&t707, 0, sizeof t707);
                        GM_ST(uint8_t, ((uint8_t *)&t707 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t707 + 16), t704);
                        gm_b0_1 t708 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t699, &t707, t706);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t709 = gm_l82;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t709);
                    }
                    goto gm_lb1;
                }
gm_lb64:;
            }
            {
                {
                    uint8_t t710 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t711 = (uint8_t)(t710 == ((uint8_t)44ULL));
                    if (!t711) {
                        goto gm_lb65;
                    }
                    void * t712 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l83 = t712;
                    void * t713 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l84 = t713;
                    uint8_t t714 = GM_LD(uint8_t, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l85 = t714;
                    {
                        void * t715 = gm_l0;
                        void * t716 = gm_l83;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l86, (void *)NULL, cx, NULL, t715, t716);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t717 = gm_l0;
                        void * t718 = gm_l84;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l87, (void *)NULL, cx, NULL, t717, t718);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t719 = gm_l0;
                    void * t720 = gm_l1;
                    gm_t88rcucg1b7uk t721 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t720));
                    uint32_t t722 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t719, t721);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l88 = t722;
                    {
                        void * t723 = gm_l0;
                        uint32_t t724 = gm_l88;
                        uint8_t t725 = gm_l85;
                        gm_t7b7esi3n9r90 t726 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l86));
                        gm_t7b7esi3n9r90 t727 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l87));
                        gm_tr6ll1dg9imrl t728;
                        GM_ST(uint8_t, (uint8_t *)&t728 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t728 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t728 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t728 + 0), t724);
                        GM_ST(uint8_t, ((uint8_t *)&t728 + 4), t725);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t728 + 16), t726);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t728 + 64), t727);
                        void * t729 = gm_l1;
                        gm_tl874t2atnlh3 t730 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t729) + 72));
                        gm_t9i5p4vfocfbn t731;
                        memset(&t731, 0, sizeof t731);
                        GM_ST(uint8_t, ((uint8_t *)&t731 + 0), ((uint8_t)5ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t731 + 16), t728);
                        gm_b0_1 t732 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t723, &t731, t730);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t733 = gm_l88;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t733);
                    }
                    goto gm_lb1;
                }
gm_lb65:;
                {
                    uint8_t t734 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t735 = (uint8_t)(t734 == ((uint8_t)32ULL));
                    if (!t735) {
                        goto gm_lb66;
                    }
                    uint8_t t736 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l89 = t736;
                    void * t737 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l90 = t737;
                    void * t738 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l91 = t738;
                    void * t739 = gm_l0;
                    void * t740 = gm_l1;
                    uint8_t t741 = gm_l89;
                    void * t742 = gm_l90;
                    void * t743 = gm_l91;
                    gm_f_logic_9o6bp90_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t739, t740, t741, t742, t743);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb66:;
                {
                    uint8_t t744 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t745 = (uint8_t)(t744 == ((uint8_t)33ULL));
                    if (!t745) {
                        goto gm_lb67;
                    }
                    gm_tmn7n0n9raou5 t746 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t115) + 8) + 8));
                    gm_l92 = t746;
                    void * t747 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l93 = t747;
                    gm_tmn7n0n9raou5 t748 = gm_l92;
                    uint8_t t749 = GM_LD(uint8_t, (((uint8_t *)&t748) + 0));
                    uint8_t t750 = (uint8_t)((t749 == ((uint8_t)15ULL)));
                    gm_tmn7n0n9raou5 t751;
                    GM_ST(uint8_t, (uint8_t *)&t751 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t751 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t751 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t751 + 0), ((uint8_t)15ULL));
                    if (t750) {
                        void * t752 = gm_l0;
                        void * t753 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t752, t753);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t754 = gm_l0;
                        void * t755 = gm_l93;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l94, (void *)NULL, cx, NULL, t754, t755);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_tmn7n0n9raou5 t756 = gm_l92;
                    uint8_t t757 = GM_LD(uint8_t, (((uint8_t *)&t756) + 0));
                    uint8_t t758 = (uint8_t)((t757 == ((uint8_t)8ULL)));
                    gm_tmn7n0n9raou5 t759;
                    GM_ST(uint8_t, (uint8_t *)&t759 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t759 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t759 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t759 + 0), ((uint8_t)8ULL));
                    if (t758) {
                        void * t760 = gm_l1;
                        gm_t88rcucg1b7uk t761 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t760));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t761));
                        goto gm_fdone;
                    }
                    void * t762 = gm_l0;
                    void * t763 = gm_l1;
                    gm_t88rcucg1b7uk t764 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t763));
                    uint32_t t765 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t762, t764);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l95 = t765;
                    {
                        void * t766 = gm_l0;
                        uint32_t t767 = gm_l95;
                        gm_tmn7n0n9raou5 t768 = gm_l92;
                        gm_t7b7esi3n9r90 t769 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l94));
                        gm_t5hdm76ui2uro t770;
                        GM_ST(uint32_t, (uint8_t *)&t770 + 12, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t770 + 0), t767);
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t770 + 4), t768);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t770 + 16), t769);
                        void * t771 = gm_l1;
                        gm_tl874t2atnlh3 t772 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t771) + 72));
                        gm_t9i5p4vfocfbn t773;
                        memset(&t773, 0, sizeof t773);
                        GM_ST(uint8_t, ((uint8_t *)&t773 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_t5hdm76ui2uro, ((uint8_t *)&t773 + 16), t770);
                        gm_b0_1 t774 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t766, &t773, t772);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t775 = gm_l95;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t775);
                    }
                    goto gm_lb1;
                }
gm_lb67:;
            }
            {
                {
                    uint8_t t776 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t777 = (uint8_t)(t776 == ((uint8_t)34ULL));
                    if (!t777) {
                        goto gm_lb68;
                    }
                    gm_t15hmfia7l7vj t778 = GM_LD(gm_t15hmfia7l7vj, ((((uint8_t *)t115) + 8) + 8));
                    gm_l96 = t778;
                    gm_b16_8 t779 = GM_LD(gm_b16_8, (((((uint8_t *)t115) + 8) + 8) + 16));
                    gm_l97 = t779;
                    {
                        {
                            uint8_t t780 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                            uint8_t t781 = (uint8_t)(t780 == ((uint8_t)65ULL));
                            if (!t781) {
                                goto gm_lb70;
                            }
                            void * t782 = gm_l0;
                            void * t783 = gm_l1;
                            gm_b16_8 t784 = gm_l97;
                            gm_b0_1 t785 = gm_f_assert__nol4kp3_sso7d0d((void *)NULL, cx, NULL, t782, t783, t784);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t786 = gm_l1;
                            gm_t88rcucg1b7uk t787 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t786));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t787));
                            goto gm_fdone;
                        }
gm_lb70:;
                        {
                            uint8_t t788 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                            uint8_t t789 = (uint8_t)(t788 == ((uint8_t)88ULL));
                            if (!t789) {
                                goto gm_lb71;
                            }
                            void * t790 = gm_l1;
                            gm_t88rcucg1b7uk t791 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t790));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t791));
                            goto gm_fdone;
                        }
gm_lb71:;
                        {
                            uint8_t t792 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                            uint8_t t793 = (uint8_t)(t792 == ((uint8_t)89ULL));
                            if (!t793) {
                                goto gm_lb72;
                            }
                            void * t794 = gm_l0;
                            void * t795 = GM_LD(void *, ((uint8_t *)&gm_l97));
                            uint64_t t796 = GM_LD(uint64_t, (((uint8_t *)&gm_l97) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t796)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t796, gm_srccujoh2vgr9aq, 386, 56);
                            void * t797 = (void *)(((uint8_t *)t795) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_expr_tp86bm9_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t794, t797);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb72:;
                        {
                            {
                                {
                                    uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t799 = (uint8_t)(t798 == ((uint8_t)37ULL));
                                    if (!t799) {
                                        goto gm_lb75;
                                    }
                                    goto gm_lb74;
                                }
gm_lb75:;
                                {
                                    uint8_t t800 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t801 = (uint8_t)(t800 == ((uint8_t)38ULL));
                                    if (!t801) {
                                        goto gm_lb76;
                                    }
                                    goto gm_lb74;
                                }
gm_lb76:;
                                {
                                    uint8_t t802 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t803 = (uint8_t)(t802 == ((uint8_t)39ULL));
                                    if (!t803) {
                                        goto gm_lb77;
                                    }
                                    goto gm_lb74;
                                }
gm_lb77:;
                                {
                                    uint8_t t804 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 0));
                                    uint8_t t805 = (uint8_t)(t804 == ((uint8_t)40ULL));
                                    if (!t805) {
                                        goto gm_lb78;
                                    }
                                    goto gm_lb74;
                                }
gm_lb78:;
                                goto gm_lb73;
                            }
gm_lb74:;
                            void * t806 = gm_l0;
                            void * t807 = gm_l1;
                            gm_t15hmfia7l7vj t808 = gm_l96;
                            gm_b16_8 t809 = gm_l97;
                            gm_f_get_d0bmskj_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t806, t807, t808, t809);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb73:;
                        {
                            goto gm_lb69;
                        }
gm_lb79:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 379, 13);
                    }
gm_lb69:;
                    void * t810 = gm_l0;
                    gm_b16_8 t811 = gm_l97;
                    gm_b16_8 t812 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t810, t811);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l98 = t812;
                    {
                        void * t813 = gm_l2;
                        void * t814 = gm_l1;
                        gm_t88rcucg1b7uk t815 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t814));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l163, (void *)NULL, cx, NULL, t813, t815);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t816 = GM_LD(uint64_t, ((uint8_t *)&gm_l163));
                    uint8_t t817 = ((t816 == ((uint64_t)0ULL)));
                    if (t817) {
                        gm_l162 = ((uint8_t)1);
                    } else {
                        void * t818 = gm_l0;
                        void * t819 = gm_l1;
                        uint8_t t820 = gm_f_diverges_p3okmol(t818, t819);
                        gm_l162 = t820;
                    }
                    uint8_t t821 = gm_l162;
                    if (t821) {
                        {
                            void * t822 = gm_l0;
                            gm_t9805qtonbsag t823;
                            memset(&t823, 0, sizeof t823);
                            gm_t15hmfia7l7vj t824 = gm_l96;
                            gm_b16_8 t825 = gm_l98;
                            gm_tqkqc96a8t66p t826;
                            GM_ST(uint32_t, (uint8_t *)&t826 + 20, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t826 + 0), t823);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t826 + 8), t824);
                            GM_ST(gm_b16_8, ((uint8_t *)&t826 + 24), t825);
                            void * t827 = gm_l1;
                            gm_tl874t2atnlh3 t828 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t827) + 72));
                            gm_t9i5p4vfocfbn t829;
                            memset(&t829, 0, sizeof t829);
                            GM_ST(uint8_t, ((uint8_t *)&t829 + 0), ((uint8_t)7ULL));
                            GM_ST(gm_tqkqc96a8t66p, ((uint8_t *)&t829 + 16), t826);
                            gm_b0_1 t830 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t822, &t829, t828);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t831 = gm_l1;
                            gm_t88rcucg1b7uk t832 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t831));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t832));
                            goto gm_fdone;
                        }
                    }
                    void * t833 = gm_l0;
                    void * t834 = gm_l1;
                    gm_t88rcucg1b7uk t835 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t834));
                    uint32_t t836 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t833, t835);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l99 = t836;
                    {
                        void * t837 = gm_l0;
                        uint32_t t838 = gm_l99;
                        gm_t9805qtonbsag t839;
                        GM_ST(uint8_t, (uint8_t *)&t839 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t839 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t839), t838);
                        ((uint8_t *)&t839)[4] = 1;
                        gm_t15hmfia7l7vj t840 = gm_l96;
                        gm_b16_8 t841 = gm_l98;
                        gm_tqkqc96a8t66p t842;
                        GM_ST(uint32_t, (uint8_t *)&t842 + 20, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t842 + 0), t839);
                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t842 + 8), t840);
                        GM_ST(gm_b16_8, ((uint8_t *)&t842 + 24), t841);
                        void * t843 = gm_l1;
                        gm_tl874t2atnlh3 t844 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t843) + 72));
                        gm_t9i5p4vfocfbn t845;
                        memset(&t845, 0, sizeof t845);
                        GM_ST(uint8_t, ((uint8_t *)&t845 + 0), ((uint8_t)7ULL));
                        GM_ST(gm_tqkqc96a8t66p, ((uint8_t *)&t845 + 16), t842);
                        gm_b0_1 t846 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t837, &t845, t844);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t847 = gm_l99;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t847);
                    }
                    goto gm_lb1;
                }
gm_lb68:;
            }
            {
                {
                    uint8_t t848 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t849 = (uint8_t)(t848 == ((uint8_t)35ULL));
                    if (!t849) {
                        goto gm_lb80;
                    }
                    {
                        memmove(((uint8_t *)&F.l100), ((((uint8_t *)t115) + 8) + 8), 40);
                    }
                    gm_b16_8 t850 = GM_LD(gm_b16_8, (((((uint8_t *)t115) + 8) + 8) + 40));
                    gm_l101 = t850;
                    {
                        {
                            uint8_t t851 = GM_LD(uint8_t, (((uint8_t *)&F.l100) + 0));
                            uint8_t t852 = (uint8_t)(t851 == ((uint8_t)0ULL));
                            if (!t852) {
                                goto gm_lb82;
                            }
                            uint32_t t853 = GM_LD(uint32_t, (((uint8_t *)&F.l100) + 8));
                            gm_l102 = t853;
                            uint32_t t854 = gm_l102;
                            memset(&F.l106, 0, sizeof F.l106);
                            GM_ST(uint8_t, ((uint8_t *)&F.l106 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&F.l106 + 16), t854);
                            goto gm_lb81;
                        }
gm_lb82:;
                        {
                            uint8_t t855 = GM_LD(uint8_t, (((uint8_t *)&F.l100) + 0));
                            uint8_t t856 = (uint8_t)(t855 == ((uint8_t)1ULL));
                            if (!t856) {
                                goto gm_lb83;
                            }
                            {
                                memmove(((uint8_t *)&gm_l103), (((uint8_t *)&F.l100) + 8), 24);
                            }
                            uint32_t t857 = GM_LD(uint32_t, ((((uint8_t *)&F.l100) + 8) + 24));
                            gm_l104 = t857;
                            {
                                uint32_t t858 = gm_l104;
                                gm_tiilmfd16v3fc t859 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l103));
                                gm_t419mo45g7j0a t860;
                                GM_ST(uint32_t, (uint8_t *)&t860 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t860 + 0), t859);
                                GM_ST(uint32_t, ((uint8_t *)&t860 + 24), t858);
                                GM_ST(uint8_t, (uint8_t *)&F.l106 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l106 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l106 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l106 + 0), ((uint8_t)2ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l106 + 16), t860);
                            }
                            goto gm_lb81;
                        }
gm_lb83:;
                        {
                            uint8_t t861 = GM_LD(uint8_t, (((uint8_t *)&F.l100) + 0));
                            uint8_t t862 = (uint8_t)(t861 == ((uint8_t)2ULL));
                            if (!t862) {
                                goto gm_lb84;
                            }
                            void * t863 = GM_LD(void *, (((uint8_t *)&F.l100) + 8));
                            gm_l105 = t863;
                            {
                                void * t864 = gm_l0;
                                void * t865 = gm_l105;
                                gm_t7b7esi3n9r90 t866;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t866, (void *)NULL, cx, NULL, t864, t865);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l106 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l106 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l106 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l106 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l106 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l106 + 16), t866);
                            }
                            goto gm_lb81;
                        }
gm_lb84:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 400, 25);
                    }
gm_lb81:;
                    void * t867 = gm_l0;
                    gm_b16_8 t868 = gm_l101;
                    gm_b16_8 t869 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t867, t868);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l107 = t869;
                    {
                        void * t870 = gm_l2;
                        void * t871 = gm_l1;
                        gm_t88rcucg1b7uk t872 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t871));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l165, (void *)NULL, cx, NULL, t870, t872);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t873 = GM_LD(uint64_t, ((uint8_t *)&gm_l165));
                    uint8_t t874 = ((t873 == ((uint64_t)0ULL)));
                    if (t874) {
                        gm_l164 = ((uint8_t)1);
                    } else {
                        void * t875 = gm_l0;
                        void * t876 = gm_l1;
                        uint8_t t877 = gm_f_diverges_p3okmol(t875, t876);
                        gm_l164 = t877;
                    }
                    uint8_t t878 = gm_l164;
                    if (t878) {
                        {
                            void * t879 = gm_l0;
                            gm_t9805qtonbsag t880;
                            memset(&t880, 0, sizeof t880);
                            gm_b16_8 t881 = gm_l107;
                            gm_tllthq21h2f0k t882 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l106));
                            gm_t116nudii5c54 t883;
                            GM_ST(uint64_t, (uint8_t *)&t883 + 8, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t883 + 0), t880);
                            GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t883 + 16), t882);
                            GM_ST(gm_b16_8, ((uint8_t *)&t883 + 80), t881);
                            void * t884 = gm_l1;
                            gm_tl874t2atnlh3 t885 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t884) + 72));
                            gm_t9i5p4vfocfbn t886;
                            memset(&t886, 0, sizeof t886);
                            GM_ST(uint8_t, ((uint8_t *)&t886 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t116nudii5c54, ((uint8_t *)&t886 + 16), t883);
                            gm_b0_1 t887 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t879, &t886, t885);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t888 = gm_l0;
                        void * t889 = gm_l1;
                        uint8_t t890 = gm_f_diverges_p3okmol(t888, t889);
                        if (t890) {
                            void * t891 = gm_l0;
                            void * t892 = gm_l1;
                            gm_tl874t2atnlh3 t893 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t892) + 72));
                            gm_t9i5p4vfocfbn t894;
                            memset(&t894, 0, sizeof t894);
                            GM_ST(uint8_t, ((uint8_t *)&t894 + 0), ((uint8_t)44ULL));
                            gm_b0_1 t895 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t891, &t894, t893);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t896 = gm_l1;
                            gm_t88rcucg1b7uk t897 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t896));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t897));
                            goto gm_fdone;
                        }
                    }
                    void * t898 = gm_l0;
                    void * t899 = gm_l1;
                    gm_t88rcucg1b7uk t900 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t899));
                    uint32_t t901 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t898, t900);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l108 = t901;
                    {
                        void * t902 = gm_l0;
                        uint32_t t903 = gm_l108;
                        gm_t9805qtonbsag t904;
                        GM_ST(uint8_t, (uint8_t *)&t904 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t904 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t904), t903);
                        ((uint8_t *)&t904)[4] = 1;
                        gm_b16_8 t905 = gm_l107;
                        gm_tllthq21h2f0k t906 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l106));
                        gm_t116nudii5c54 t907;
                        GM_ST(uint64_t, (uint8_t *)&t907 + 8, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t907 + 0), t904);
                        GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t907 + 16), t906);
                        GM_ST(gm_b16_8, ((uint8_t *)&t907 + 80), t905);
                        void * t908 = gm_l1;
                        gm_tl874t2atnlh3 t909 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t908) + 72));
                        gm_t9i5p4vfocfbn t910;
                        memset(&t910, 0, sizeof t910);
                        GM_ST(uint8_t, ((uint8_t *)&t910 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t116nudii5c54, ((uint8_t *)&t910 + 16), t907);
                        gm_b0_1 t911 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t902, &t910, t909);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t912 = gm_l108;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t912);
                    }
                    goto gm_lb1;
                }
gm_lb80:;
            }
            {
                {
                    {
                        {
                            uint8_t t913 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t914 = (uint8_t)(t913 == ((uint8_t)36ULL));
                            if (!t914) {
                                goto gm_lb87;
                            }
                            gm_b16_8 t915 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l109 = t915;
                            goto gm_lb86;
                        }
gm_lb87:;
                        {
                            uint8_t t916 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                            uint8_t t917 = (uint8_t)(t916 == ((uint8_t)37ULL));
                            if (!t917) {
                                goto gm_lb88;
                            }
                            gm_b16_8 t918 = GM_LD(gm_b16_8, ((((uint8_t *)t115) + 8) + 8));
                            gm_l109 = t918;
                            goto gm_lb86;
                        }
gm_lb88:;
                        goto gm_lb85;
                    }
gm_lb86:;
                    void * t919 = gm_l0;
                    gm_b16_8 t920 = gm_l109;
                    gm_b16_8 t921 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t919, t920);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l111 = t921;
                    void * t922 = gm_l0;
                    void * t923 = gm_l1;
                    gm_t88rcucg1b7uk t924 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t923));
                    uint32_t t925 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t922, t924);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l112 = t925;
                    {
                        void * t926 = gm_l0;
                        uint32_t t927 = gm_l112;
                        gm_b16_8 t928 = gm_l111;
                        gm_tiilmfd16v3fc t929;
                        GM_ST(uint32_t, (uint8_t *)&t929 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t929 + 0), t927);
                        GM_ST(gm_b16_8, ((uint8_t *)&t929 + 8), t928);
                        void * t930 = gm_l1;
                        gm_tl874t2atnlh3 t931 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t930) + 72));
                        gm_t9i5p4vfocfbn t932;
                        memset(&t932, 0, sizeof t932);
                        GM_ST(uint8_t, ((uint8_t *)&t932 + 0), ((uint8_t)9ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t932 + 16), t929);
                        gm_b0_1 t933 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t926, &t932, t931);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t934 = gm_l112;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t934);
                    }
                    goto gm_lb1;
                }
gm_lb85:;
                {
                    uint8_t t935 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t936 = (uint8_t)(t935 == ((uint8_t)39ULL));
                    if (!t936) {
                        goto gm_lb89;
                    }
                    gm_ttggq7ng4kp3p t937 = GM_LD(gm_ttggq7ng4kp3p, ((((uint8_t *)t115) + 8) + 8));
                    gm_l113 = t937;
                    {
                        memset(&F.l114, 0, sizeof F.l114);
                    }
                    {
                        {
                            uint8_t t938 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l113) + 8)) != 0);
                            if (!t938) {
                                goto gm_lb91;
                            }
                            void * t939 = GM_LD(void *, (((uint8_t *)&gm_l113) + 8));
                            gm_l115 = t939;
                            {
                                void * t940 = gm_l0;
                                void * t941 = gm_l115;
                                gm_t7b7esi3n9r90 t942;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t942, (void *)NULL, cx, NULL, t940, t941);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l114 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l114 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l114 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l114 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l114), t942);
                                ((uint8_t *)&F.l114)[48] = 1;
                            }
                            goto gm_lb90;
                        }
gm_lb91:;
                    }
gm_lb90:;
                    void * t943 = gm_l0;
                    void * t944 = gm_l1;
                    gm_t88rcucg1b7uk t945 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t944));
                    uint32_t t946 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t943, t945);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l116 = t946;
                    {
                        void * t947 = gm_l0;
                        uint32_t t948 = gm_l116;
                        uint32_t t949 = GM_LD(uint32_t, ((uint8_t *)&gm_l113));
                        gm_tf8kfhcnval78 t950 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l114));
                        gm_tvv8lnu6a3ppj t951;
                        GM_ST(uint64_t, (uint8_t *)&t951 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t951 + 0), t948);
                        GM_ST(uint32_t, ((uint8_t *)&t951 + 4), t949);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t951 + 16), t950);
                        void * t952 = gm_l1;
                        gm_tl874t2atnlh3 t953 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t952) + 72));
                        gm_t9i5p4vfocfbn t954;
                        memset(&t954, 0, sizeof t954);
                        GM_ST(uint8_t, ((uint8_t *)&t954 + 0), ((uint8_t)14ULL));
                        GM_ST(gm_tvv8lnu6a3ppj, ((uint8_t *)&t954 + 16), t951);
                        gm_b0_1 t955 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t947, &t954, t953);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t956 = gm_l116;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t956);
                    }
                    goto gm_lb1;
                }
gm_lb89:;
            }
            {
                {
                    uint8_t t957 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t958 = (uint8_t)(t957 == ((uint8_t)40ULL));
                    if (!t958) {
                        goto gm_lb92;
                    }
                    void * t959 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l117 = t959;
                    {
                        void * t960 = gm_l0;
                        void * t961 = gm_l117;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l118, (void *)NULL, cx, NULL, t960, t961);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t962 = gm_l0;
                    void * t963 = gm_l1;
                    gm_t88rcucg1b7uk t964 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t963));
                    uint32_t t965 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t962, t964);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l119 = t965;
                    {
                        void * t966 = gm_l0;
                        uint32_t t967 = gm_l119;
                        gm_t7b7esi3n9r90 t968 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l118));
                        gm_tf8kfhcnval78 t969;
                        GM_ST(uint8_t, (uint8_t *)&t969 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t969 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t969 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t969 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t969), t968);
                        ((uint8_t *)&t969)[48] = 1;
                        gm_t9qkh0rsooc8d t970;
                        GM_ST(uint8_t, ((uint8_t *)&t970 + 0), ((uint8_t)3ULL));
                        gm_tg85uffmq8b38 t971;
                        GM_ST(uint8_t, (uint8_t *)&t971 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t971 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t971 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t971 + 0), t967);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t971 + 4), t970);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t971 + 16), t969);
                        void * t972 = gm_l1;
                        gm_tl874t2atnlh3 t973 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t972) + 72));
                        gm_t9i5p4vfocfbn t974;
                        memset(&t974, 0, sizeof t974);
                        GM_ST(uint8_t, ((uint8_t *)&t974 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t974 + 16), t971);
                        gm_b0_1 t975 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t966, &t974, t973);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t976 = gm_l119;
                        memset(&gm_l142, 0, sizeof gm_l142);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l142 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l142 + 16), t976);
                    }
                    goto gm_lb1;
                }
gm_lb92:;
                {
                    uint8_t t977 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t978 = (uint8_t)(t977 == ((uint8_t)47ULL));
                    if (!t978) {
                        goto gm_lb93;
                    }
                    void * t979 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l120 = t979;
                    void * t980 = gm_l0;
                    void * t981 = gm_l120;
                    void * t982 = gm_l1;
                    gm_t88rcucg1b7uk t983 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t982));
                    gm_f_block_iujbbjb_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t980, t981, t983);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb93:;
                {
                    uint8_t t984 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t985 = (uint8_t)(t984 == ((uint8_t)48ULL));
                    if (!t985) {
                        goto gm_lb94;
                    }
                    {
                        memmove(((uint8_t *)&gm_l121), ((((uint8_t *)t115) + 8) + 8), 32);
                    }
                    {
                        void * t986 = gm_l0;
                        void * t987 = gm_l1;
                        gm_trl2khmuphncd t988 = GM_LD(gm_trl2khmuphncd, ((uint8_t *)&gm_l121));
                        gm_f_if_expr_bsdi44h_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t986, t987, &t988);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb94:;
                {
                    uint8_t t989 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t990 = (uint8_t)(t989 == ((uint8_t)49ULL));
                    if (!t990) {
                        goto gm_lb95;
                    }
                    {
                        memmove(((uint8_t *)&F.l122), ((((uint8_t *)t115) + 8) + 8), 40);
                    }
                    {
                        void * t991 = gm_l0;
                        void * t992 = gm_l1;
                        gm_t710lsrq1m8gk t993 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l122));
                        gm_f_loop_expr_k6v92f2_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t991, t992, &t993);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb95:;
                {
                    uint8_t t994 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t995 = (uint8_t)(t994 == ((uint8_t)50ULL));
                    if (!t995) {
                        goto gm_lb96;
                    }
                    {
                        memmove(((uint8_t *)&gm_l123), ((((uint8_t *)t115) + 8) + 8), 24);
                    }
                    {
                        void * t996 = gm_l0;
                        gm_te9hrk0u35rev t997 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l123));
                        gm_f_local_target_vvq8lnf((void *)&gm_l166, t996, t997);
                    }
                    uint8_t t998 = (uint8_t)((((uint8_t *)&gm_l166))[20] != 0);
                    if (t998) {
                        memmove(((uint8_t *)&gm_l127), ((uint8_t *)&gm_l166), 20);
                    } else {
                        {
                            memset(&F.l124, 0, sizeof F.l124);
                        }
                        {
                            {
                                uint8_t t999 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l123) + 16)) != 0);
                                if (!t999) {
                                    goto gm_lb98;
                                }
                                void * t1000 = GM_LD(void *, (((uint8_t *)&gm_l123) + 16));
                                gm_l125 = t1000;
                                void * t1001 = gm_l0;
                                void * t1002 = gm_l125;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l126, (void *)NULL, cx, NULL, t1001, t1002);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        {
                                            void * t1003 = gm_l2;
                                            void * t1004 = gm_l125;
                                            gm_t88rcucg1b7uk t1005 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1004));
                                            gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l167, (void *)NULL, cx, NULL, t1003, t1005);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t1006 = GM_LD(uint64_t, ((uint8_t *)&gm_l167));
                                        uint8_t t1007 = (t1006 > ((uint64_t)0ULL));
                                        if (!t1007) {
                                            goto gm_lb100;
                                        }
                                        void * t1008 = gm_l0;
                                        void * t1009 = gm_l125;
                                        uint8_t t1010 = gm_f_diverges_p3okmol(t1008, t1009);
                                        uint8_t t1011 = (uint8_t)!t1010;
                                        if (!t1011) {
                                            goto gm_lb100;
                                        }
                                        {
                                            gm_t7b7esi3n9r90 t1012 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l126));
                                            GM_ST(uint8_t, (uint8_t *)&F.l124 + 49, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l124 + 50, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l124 + 52, 0);
                                            GM_ST(uint64_t, (uint8_t *)&F.l124 + 56, 0);
                                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l124), t1012);
                                            ((uint8_t *)&F.l124)[48] = 1;
                                        }
                                        goto gm_lb99;
                                    }
gm_lb100:;
                                }
gm_lb99:;
                                goto gm_lb97;
                            }
gm_lb98:;
                        }
gm_lb97:;
                        {
                            void * t1013 = gm_l0;
                            gm_te9hrk0u35rev t1014 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l123));
                            gm_t7pnmbsgd9mnq t1015;
                            GM_ST(uint8_t, (uint8_t *)&t1015 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1015 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1015 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t1015 + 4), t1014);
                            gm_tf8kfhcnval78 t1016 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l124));
                            gm_t7dcjsiqi95h3 t1017;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1017 + 0), t1015);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1017 + 16), t1016);
                            void * t1018 = gm_l1;
                            gm_tl874t2atnlh3 t1019 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1018) + 72));
                            gm_t9i5p4vfocfbn t1020;
                            memset(&t1020, 0, sizeof t1020);
                            GM_ST(uint8_t, ((uint8_t *)&t1020 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1020 + 16), t1017);
                            gm_b0_1 t1021 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1013, &t1020, t1019);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1022 = gm_l1;
                            gm_t88rcucg1b7uk t1023 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1022));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1023));
                            goto gm_fdone;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l127), ((uint8_t *)&gm_l127), 20);
                    }
                    uint32_t t1024 = GM_LD(uint32_t, ((uint8_t *)&gm_l127));
                    gm_l128 = t1024;
                    {
                        {
                            uint8_t t1025 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l123) + 16)) != 0);
                            if (!t1025) {
                                goto gm_lb102;
                            }
                            void * t1026 = GM_LD(void *, (((uint8_t *)&gm_l123) + 16));
                            gm_l129 = t1026;
                            void * t1027 = gm_l0;
                            void * t1028 = gm_l129;
                            gm_f_expr_tp86bm9_sso7d0d((void *)&F.l130, (void *)NULL, cx, NULL, t1027, t1028);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    void * t1029 = gm_l0;
                                    uint32_t t1030 = gm_l128;
                                    gm_t9805qtonbsag t1031 = gm_f_result_of_9m0s9vd(t1029, t1030);
                                    gm_l168 = t1031;
                                    uint8_t t1032 = (uint8_t)((((uint8_t *)&gm_l168))[4] != 0);
                                    if (!t1032) {
                                        goto gm_lb104;
                                    }
                                    uint32_t t1033 = GM_LD(uint32_t, ((uint8_t *)&gm_l168));
                                    gm_l131 = t1033;
                                    {
                                        void * t1034 = gm_l0;
                                        uint32_t t1035 = gm_l131;
                                        gm_tlg23kb3oj23s t1036;
                                        gm_f_local_place_qnf3mb2((void *)&t1036, t1035);
                                        gm_t7b7esi3n9r90 t1037 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l130));
                                        gm_t6fp3q71vjrmk t1038;
                                        GM_ST(uint64_t, (uint8_t *)&t1038 + 56, 0);
                                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t1038 + 0), t1036);
                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1038 + 64), t1037);
                                        void * t1039 = gm_l1;
                                        gm_tl874t2atnlh3 t1040 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1039) + 72));
                                        gm_t9i5p4vfocfbn t1041;
                                        memset(&t1041, 0, sizeof t1041);
                                        GM_ST(uint8_t, ((uint8_t *)&t1041 + 0), ((uint8_t)25ULL));
                                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t1041 + 16), t1038);
                                        gm_b0_1 t1042 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1034, &t1041, t1040);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb103;
                                }
gm_lb104:;
                            }
gm_lb103:;
                            goto gm_lb101;
                        }
gm_lb102:;
                    }
gm_lb101:;
                    {
                        void * t1043 = gm_l0;
                        uint32_t t1044 = GM_LD(uint32_t, (((uint8_t *)&gm_l127) + 4));
                        void * t1045 = gm_l1;
                        gm_tl874t2atnlh3 t1046 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1045) + 72));
                        gm_t9i5p4vfocfbn t1047;
                        memset(&t1047, 0, sizeof t1047);
                        GM_ST(uint8_t, ((uint8_t *)&t1047 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1047 + 16), t1044);
                        gm_b0_1 t1048 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1043, &t1047, t1046);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1049 = gm_l1;
                        gm_t88rcucg1b7uk t1050 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1049));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1050));
                    }
                    goto gm_lb1;
                }
gm_lb96:;
            }
            {
                {
                    uint8_t t1051 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1052 = (uint8_t)(t1051 == ((uint8_t)51ULL));
                    if (!t1052) {
                        goto gm_lb105;
                    }
                    gm_te9hrk0u35rev t1053 = GM_LD(gm_te9hrk0u35rev, ((((uint8_t *)t115) + 8) + 8));
                    gm_l132 = t1053;
                    {
                        void * t1054 = gm_l0;
                        gm_te9hrk0u35rev t1055 = gm_l132;
                        gm_f_local_target_vvq8lnf((void *)&gm_l169, t1054, t1055);
                    }
                    uint8_t t1056 = (uint8_t)((((uint8_t *)&gm_l169))[20] != 0);
                    if (t1056) {
                        memmove(((uint8_t *)&gm_l133), ((uint8_t *)&gm_l169), 20);
                    } else {
                        {
                            void * t1057 = gm_l0;
                            gm_te9hrk0u35rev t1058 = gm_l132;
                            gm_tf8kfhcnval78 t1059;
                            memset(&t1059, 0, sizeof t1059);
                            gm_t7pnmbsgd9mnq t1060;
                            GM_ST(uint8_t, (uint8_t *)&t1060 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1060 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1060 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t1060 + 4), t1058);
                            gm_t7dcjsiqi95h3 t1061;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1061 + 0), t1060);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1061 + 16), t1059);
                            void * t1062 = gm_l1;
                            gm_tl874t2atnlh3 t1063 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1062) + 72));
                            gm_t9i5p4vfocfbn t1064;
                            memset(&t1064, 0, sizeof t1064);
                            GM_ST(uint8_t, ((uint8_t *)&t1064 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1064 + 16), t1061);
                            gm_b0_1 t1065 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1057, &t1064, t1063);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1066 = gm_l1;
                            gm_t88rcucg1b7uk t1067 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1066));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1067));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1068 = gm_l0;
                        uint32_t t1069 = GM_LD(uint32_t, (((uint8_t *)&gm_l133) + 8));
                        void * t1070 = gm_l1;
                        gm_tl874t2atnlh3 t1071 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1070) + 72));
                        gm_t9i5p4vfocfbn t1072;
                        memset(&t1072, 0, sizeof t1072);
                        GM_ST(uint8_t, ((uint8_t *)&t1072 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1072 + 16), t1069);
                        gm_b0_1 t1073 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1068, &t1072, t1071);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1074 = gm_l1;
                        gm_t88rcucg1b7uk t1075 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1074));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1075));
                    }
                    goto gm_lb1;
                }
gm_lb105:;
                {
                    uint8_t t1076 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1077 = (uint8_t)(t1076 == ((uint8_t)52ULL));
                    if (!t1077) {
                        goto gm_lb106;
                    }
                    uint32_t t1078 = GM_LD(uint32_t, ((((uint8_t *)t115) + 8) + 8));
                    gm_l134 = t1078;
                    void * t1079 = GM_LD(void *, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l135 = t1079;
                    {
                        void * t1080 = gm_l0;
                        void * t1081 = gm_l135;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l136, (void *)NULL, cx, NULL, t1080, t1081);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint32_t t1082 = gm_l134;
                    uint8_t t1083 = (!(t1082 == ((uint32_t)0ULL)));
                    if (t1083) {
                        {
                            {
                                {
                                    void * t1084 = gm_l2;
                                    void * t1085 = gm_l135;
                                    gm_t88rcucg1b7uk t1086 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1085));
                                    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l170, (void *)NULL, cx, NULL, t1084, t1086);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t1087 = GM_LD(uint64_t, ((uint8_t *)&gm_l170));
                                uint8_t t1088 = (t1087 > ((uint64_t)0ULL));
                                if (!t1088) {
                                    goto gm_lb108;
                                }
                                void * t1089 = gm_l0;
                                void * t1090 = gm_l135;
                                uint8_t t1091 = gm_f_diverges_p3okmol(t1089, t1090);
                                uint8_t t1092 = (uint8_t)!t1091;
                                if (!t1092) {
                                    goto gm_lb108;
                                }
                                {
                                    gm_t7b7esi3n9r90 t1093 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l136));
                                    GM_ST(uint8_t, (uint8_t *)&F.l137 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l137 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l137 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l137 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l137), t1093);
                                    ((uint8_t *)&F.l137)[48] = 1;
                                }
                                goto gm_lb107;
                            }
gm_lb108:;
                            memset(&F.l137, 0, sizeof F.l137);
                        }
gm_lb107:;
                        {
                            void * t1094 = gm_l0;
                            uint32_t t1095 = gm_l134;
                            gm_t7pnmbsgd9mnq t1096;
                            GM_ST(uint8_t, (uint8_t *)&t1096 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1096 + 2, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1096 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1096 + 0), ((uint8_t)2ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t1096 + 4), t1095);
                            gm_tf8kfhcnval78 t1097 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l137));
                            gm_t7dcjsiqi95h3 t1098;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1098 + 0), t1096);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1098 + 16), t1097);
                            void * t1099 = gm_l1;
                            gm_tl874t2atnlh3 t1100 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1099) + 72));
                            gm_t9i5p4vfocfbn t1101;
                            memset(&t1101, 0, sizeof t1101);
                            GM_ST(uint8_t, ((uint8_t *)&t1101 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1101 + 16), t1098);
                            gm_b0_1 t1102 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1094, &t1101, t1100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1103 = gm_l1;
                            gm_t88rcucg1b7uk t1104 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1103));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1104));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1105 = gm_l0;
                        gm_t7b7esi3n9r90 t1106 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l136));
                        gm_tf8kfhcnval78 t1107;
                        GM_ST(uint8_t, (uint8_t *)&t1107 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1107 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1107 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t1107 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1107), t1106);
                        ((uint8_t *)&t1107)[48] = 1;
                        void * t1108 = gm_l1;
                        gm_tl874t2atnlh3 t1109 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1108) + 72));
                        gm_t9i5p4vfocfbn t1110;
                        memset(&t1110, 0, sizeof t1110);
                        GM_ST(uint8_t, ((uint8_t *)&t1110 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1110 + 16), t1107);
                        gm_b0_1 t1111 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1105, &t1110, t1109);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1112 = gm_l1;
                        gm_t88rcucg1b7uk t1113 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1112));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1113));
                    }
                    goto gm_lb1;
                }
gm_lb106:;
            }
            {
                {
                    uint8_t t1114 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1115 = (uint8_t)(t1114 == ((uint8_t)53ULL));
                    if (!t1115) {
                        goto gm_lb109;
                    }
                    void * t1116 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l138 = t1116;
                    {
                        void * t1117 = gm_l0;
                        void * t1118 = gm_l138;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l139, (void *)NULL, cx, NULL, t1117, t1118);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1119 = gm_l0;
                        gm_t7b7esi3n9r90 t1120 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l139));
                        void * t1121 = gm_l1;
                        gm_tl874t2atnlh3 t1122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1121) + 72));
                        gm_t9i5p4vfocfbn t1123;
                        memset(&t1123, 0, sizeof t1123);
                        GM_ST(uint8_t, ((uint8_t *)&t1123 + 0), ((uint8_t)34ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1123 + 16), t1120);
                        gm_b0_1 t1124 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1119, &t1123, t1122);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1125 = gm_l1;
                        gm_t88rcucg1b7uk t1126 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1125));
                        gm_f_zero_sln4lkh((void *)&gm_l142, GM_CONV(gm_csguankko4lmhd, t1126));
                    }
                    goto gm_lb1;
                }
gm_lb109:;
                {
                    uint8_t t1127 = GM_LD(uint8_t, ((((uint8_t *)t115) + 8) + 0));
                    uint8_t t1128 = (uint8_t)(t1127 == ((uint8_t)45ULL));
                    if (!t1128) {
                        goto gm_lb110;
                    }
                    void * t1129 = GM_LD(void *, ((((uint8_t *)t115) + 8) + 8));
                    gm_l140 = t1129;
                    gm_b16_8 t1130 = GM_LD(gm_b16_8, (((((uint8_t *)t115) + 8) + 8) + 8));
                    gm_l141 = t1130;
                    void * t1131 = gm_l0;
                    void * t1132 = gm_l1;
                    void * t1133 = gm_l140;
                    gm_b16_8 t1134 = gm_l141;
                    gm_f_match_expr_rfas5u2_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t1131, t1132, t1133, t1134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb110:;
                {
                    void * t1135 = gm_l0;
                    void * t1136 = gm_l1;
                    gm_f_escape_avsr9t6_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t1135, t1136);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb111:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 214, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l142), 48);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_exprs_r7m130e F;
    void * gm_l0; /* lw */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_0202sdh((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = gm_l3;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l4;
                        gm_l5 = t12;
                        void * t13 = (void *)((uint8_t *)&F.l2);
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l5;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 88);
                        gm_t7b7esi3n9r90 t19;
                        gm_f_expr_tp86bm9((void *)&t19, (void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t20 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t13, &t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 486, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    F.ret = t23;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_exprs_r7m130e F;
    void * gm_l0; /* lw */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_0202sdh_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_l3 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = gm_l3;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l4;
                        gm_l5 = t12;
                        void * t13 = (void *)((uint8_t *)&F.l2);
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l5;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 88);
                        gm_t7b7esi3n9r90 t19;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&t19, (void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t20 = gm_f_push_0pgacsj_sso7d0d((void *)NULL, cx, NULL, t13, &t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 486, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    F.ret = t23;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_float_value_o4b87lc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2) {
    struct gm_fr_float_value_o4b87lc F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    double gm_l2; /* x */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t7b7esi3n9r90 gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = (void *)(((uint8_t *)t8) + 8);
        void * t10 = gm_l1;
        gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t10));
        gm_f_kind_jcnt4hm((void *)&gm_l4, t9, GM_CONV(gm_csguankko4lmhd, t11));
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)3ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint16_t t14 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = ((t14 == ((uint16_t)16ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l1;
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t16));
            double t18 = gm_l2;
            uint16_t t19 = gm_f_f16_bits_2us9irg(t18);
            uint64_t t20 = (uint64_t)t19;
            gm_tfbnciphf3261 t21;
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t21 + 0), t17);
            GM_ST(uint64_t, ((uint8_t *)&t21 + 8), t20);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t21);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint16_t t24 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t25 = ((t24 == ((uint16_t)32ULL)));
            if (!t25) {
                goto gm_lb3;
            }
            void * t26 = gm_l1;
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
            double t28 = gm_l2;
            float t29 = (float)((double)t28);
            uint32_t t30;
            memset(&t30, 0, sizeof t30); memcpy(&t30, ((uint8_t *)&t29), sizeof t30 < 4 ? sizeof t30 : 4);
            uint64_t t31 = (uint64_t)t30;
            gm_tfbnciphf3261 t32;
            GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 0), t27);
            GM_ST(uint64_t, ((uint8_t *)&t32 + 8), t31);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t32);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)3ULL));
            if (!t34) {
                goto gm_lb4;
            }
            uint16_t t35 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t36 = ((t35 == ((uint16_t)64ULL)));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l1;
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
            double t39 = gm_l2;
            uint64_t t40;
            memset(&t40, 0, sizeof t40); memcpy(&t40, ((uint8_t *)&t39), sizeof t40 < 8 ? sizeof t40 : 8);
            gm_tfbnciphf3261 t41;
            GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 0), t38);
            GM_ST(uint64_t, ((uint8_t *)&t41 + 8), t40);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t41);
            goto gm_lb1;
        }
gm_lb4:;
        {
            void * t42 = gm_l0;
            void * t43 = gm_l1;
            gm_f_escape_avsr9t6((void *)&gm_l3, (void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 151, 70);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 48);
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
inline __attribute__((aligned(4))) void gm_f_float_value_o4b87lc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2) {
    struct gm_fr_float_value_o4b87lc F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    double gm_l2; /* x */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t7b7esi3n9r90 gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = (void *)(((uint8_t *)t8) + 8);
        void * t10 = gm_l1;
        gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t10));
        gm_f_kind_jcnt4hm((void *)&gm_l4, t9, GM_CONV(gm_csguankko4lmhd, t11));
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)3ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint16_t t14 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = ((t14 == ((uint16_t)16ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l1;
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t16));
            double t18 = gm_l2;
            uint16_t t19 = gm_f_f16_bits_2us9irg(t18);
            uint64_t t20 = (uint64_t)t19;
            gm_tfbnciphf3261 t21;
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t21 + 0), t17);
            GM_ST(uint64_t, ((uint8_t *)&t21 + 8), t20);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t21);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint16_t t24 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t25 = ((t24 == ((uint16_t)32ULL)));
            if (!t25) {
                goto gm_lb3;
            }
            void * t26 = gm_l1;
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
            double t28 = gm_l2;
            float t29 = (float)((double)t28);
            uint32_t t30;
            memset(&t30, 0, sizeof t30); memcpy(&t30, ((uint8_t *)&t29), sizeof t30 < 4 ? sizeof t30 : 4);
            uint64_t t31 = (uint64_t)t30;
            gm_tfbnciphf3261 t32;
            GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 0), t27);
            GM_ST(uint64_t, ((uint8_t *)&t32 + 8), t31);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t32);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)3ULL));
            if (!t34) {
                goto gm_lb4;
            }
            uint16_t t35 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t36 = ((t35 == ((uint16_t)64ULL)));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l1;
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
            double t39 = gm_l2;
            uint64_t t40;
            memset(&t40, 0, sizeof t40); memcpy(&t40, ((uint8_t *)&t39), sizeof t40 < 8 ? sizeof t40 : 8);
            gm_tfbnciphf3261 t41;
            GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 0), t38);
            GM_ST(uint64_t, ((uint8_t *)&t41 + 8), t40);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t41);
            goto gm_lb1;
        }
gm_lb4:;
        {
            void * t42 = gm_l0;
            void * t43 = gm_l1;
            gm_f_escape_avsr9t6_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 151, 70);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_24nvriq(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_24nvriq F;
    gm_b16_8 gm_l1; /* fail */
    GM_STACK_CHECK(&F, 492u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l0));
        void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l2));
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t4, gm_srccujoh2vgr9aq, 494, 23);
        void * t5 = (void *)(((uint8_t *)t3) + (uintptr_t)((uint64_t)0ULL) * 88);
        gm_f_expr_tp86bm9((void *)&F.l0, (void *)NULL, cx, NULL, t2, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l0));
    gm_closure t7 = ((gm_closure){(void *)gm_f_fn_7esd1bh, (void *)&F.h, cx});
    gm_b16_8 t8 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t8;
    {
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l0));
        gm_t7b7esi3n9r90 t10 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
        gm_b16_8 t11 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t12 = gm_l1;
        gm_t1s3s9ds8udn4 t13;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t13 + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 48), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 64), t12);
        void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t14) + 72));
        gm_t9i5p4vfocfbn t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t16 + 16), t13);
        gm_b0_1 t17 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t9, &t16, t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7esd1bh(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_7esd1bh F;
    GM_STACK_CHECK(&F, 389u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        memset(&F.l0, 0, sizeof F.l0);
    }
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l2) + 8));
    uint8_t t3 = (t2 > ((uint64_t)1ULL));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l0));
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l2));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l2) + 8));
        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t6, gm_srccujoh2vgr9aq, 497, 46);
        void * t7 = (void *)(((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 88);
        gm_t7b7esi3n9r90 t8;
        gm_f_expr_tp86bm9((void *)&t8, (void *)NULL, cx, NULL, t4, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&F.l0 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l0 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l0 + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&F.l0 + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0), t8);
        ((uint8_t *)&F.l0)[48] = 1;
    }
    {
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l0));
        gm_tf8kfhcnval78 t10 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l0));
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l1));
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 72));
        gm_t9i5p4vfocfbn t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)35ULL));
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t13 + 16), t10);
        gm_b0_1 t14 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t9, &t13, t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7n9e1gg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_7n9e1gg F;
    void * gm_l0; /* n */
    void * gm_l1; /* x */
    void * gm_l2; /* x */
    void * gm_l3; /* x */
    gm_tao63pk3r18v5 gm_l4; /* sl */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_tlehlk3mrhb8h gm_l6;
    void * t13 = gm_l0;
    {
        {
            {
                {
                    uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)24ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    void * t16 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
                    gm_l1 = t16;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)25ULL));
                    if (!t18) {
                        goto gm_lb5;
                    }
                    void * t19 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
                    gm_l1 = t19;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)26ULL));
                    if (!t21) {
                        goto gm_lb6;
                    }
                    void * t22 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
                    gm_l1 = t22;
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t23 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_escape_avsr9t6 *)((&F.h)->up))->l0));
            void * t24 = gm_l1;
            gm_f_mark_root_b973vvi(t23, t24);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)21ULL));
            if (!t26) {
                goto gm_lb7;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((((uint8_t *)t13) + 8) + 8), 32);
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_escape_avsr9t6 *)((&F.h)->up))->l0));
                void * t28 = GM_LD(void *, ((uint8_t *)t27));
                void * t29 = (void *)(((uint8_t *)t28) + 8);
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l4));
                gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t30));
                gm_f_kind_jcnt4hm((void *)&gm_l6, t29, GM_CONV(gm_csguankko4lmhd, t31));
            }
            {
                {
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)11ULL));
                    if (!t33) {
                        goto gm_lb9;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb8;
                }
gm_lb9:;
                {
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb8;
                }
gm_lb10:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 137, 30);
            }
gm_lb8:;
            uint8_t t34 = gm_l5;
            if (t34) {
                void * t35 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_escape_avsr9t6 *)((&F.h)->up))->l0));
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l4));
                gm_f_mark_root_b973vvi(t35, t36);
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 135, 9);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_7u7ff0f(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_7u7ff0f F;
    uint32_t gm_l0; /* p */
    uint32_t gm_l3; /* d */
    uint32_t gm_l4; /* w */
    GM_STACK_CHECK(&F, 2001u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbccvikg6b96e gm_l5;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l12))[4] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l12));
            gm_l0 = t5;
            {
                uint32_t t6 = gm_l0;
                uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l9));
                gm_t7b7esi3n9r90 t8 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l19));
                gm_t592joge1j4uv t9;
                GM_ST(uint64_t, (uint8_t *)&t9 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t9 + 0), t8);
                GM_ST(uint64_t, ((uint8_t *)&t9 + 48), t7);
                gm_tu78tssgij60g t10;
                memset(&t10, 0, sizeof t10);
                GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t10 + 8), t6);
                gm_tfqmtuprvunod t11;
                GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t11 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t11 + 16), t9);
                gm_b16_8 t12 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&F.l1 + 0), t10);
                GM_ST(gm_b16_8, ((uint8_t *)&F.l1 + 40), t12);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l9));
            gm_t7b7esi3n9r90 t14 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l19));
            gm_t592joge1j4uv t15;
            GM_ST(uint64_t, (uint8_t *)&t15 + 56, 0);
            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t15 + 0), t14);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 48), t13);
            gm_tlg23kb3oj23s t16 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l11));
            gm_tfqmtuprvunod t17;
            GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t17 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t17 + 16), t15);
            gm_f_project_6hpd48e((void *)&F.l1, (void *)NULL, cx, NULL, &t16, &t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l7));
        memset(&F.l2, 0, sizeof F.l2);
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l2 + 16), t18);
    }
    gm_t15hmfia7l7vj t19 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l2));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)38ULL)));
    gm_t15hmfia7l7vj t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)38ULL));
    if (t21) {
        void * t23 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l6));
        uint32_t t25 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t25;
        {
            void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
            uint32_t t27 = gm_l3;
            gm_tlg23kb3oj23s t28 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
            gm_tlpcrb3vu6o2d t29;
            GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t29 + 0), t27);
            GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t29 + 8), t28);
            void * t30 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
            gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t30) + 72));
            gm_t9i5p4vfocfbn t32;
            memset(&t32, 0, sizeof t32);
            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)2ULL));
            GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t32 + 16), t29);
            gm_b0_1 t33 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t26, &t32, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            uint32_t t34 = gm_l3;
            memset(&F.l2, 0, sizeof F.l2);
            GM_ST(uint8_t, ((uint8_t *)&F.l2 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&F.l2 + 16), t34);
        }
    } else {
        void * t35 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l4));
        gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l7));
        gm_f_layout_a5ovnrm((void *)&gm_l5, (void *)NULL, cx, NULL, t35, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        uint8_t t38 = (t37 > ((uint64_t)0ULL));
        if (t38) {
            void * t39 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l7));
            void * t41 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
            gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t41) + 72));
            gm_tlg23kb3oj23s t43 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
            gm_f_load_go4fgkp((void *)&F.l2, (void *)NULL, cx, NULL, t39, &t43, t40, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
    void * t45 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
    uint32_t t47 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t44, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t47;
    {
        void * t48 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t49 = gm_l4;
        gm_t7b7esi3n9r90 t50 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_tf8kfhcnval78 t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&t51 + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t51), t50);
        ((uint8_t *)&t51)[48] = 1;
        gm_t9qkh0rsooc8d t52;
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)1ULL));
        gm_tg85uffmq8b38 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 6, 0);
        GM_ST(uint64_t, (uint8_t *)&t53 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t53 + 0), t49);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t53 + 4), t52);
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t53 + 16), t51);
        void * t54 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
        gm_t9i5p4vfocfbn t56;
        memset(&t56, 0, sizeof t56);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)15ULL));
        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t56 + 16), t53);
        gm_b0_1 t57 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t48, &t56, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t58 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l21));
        gm_tlg23kb3oj23s t60;
        gm_f_local_place_qnf3mb2((void *)&t60, t59);
        uint32_t t61 = gm_l4;
        gm_t7b7esi3n9r90 t62;
        memset(&t62, 0, sizeof t62);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t62 + 16), t61);
        gm_t6fp3q71vjrmk t63;
        GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t63 + 0), t60);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t63 + 64), t62);
        void * t64 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t64) + 72));
        gm_t9i5p4vfocfbn t66;
        memset(&t66, 0, sizeof t66);
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t66 + 16), t63);
        gm_b0_1 t67 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t58, &t66, t65);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_cr10fsl(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_cr10fsl F;
    GM_STACK_CHECK(&F, 472u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l0));
        void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l4));
        gm_f_expr_tp86bm9((void *)&F.l0, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l0));
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l5));
        gm_tlg23kb3oj23s t6;
        gm_f_local_place_qnf3mb2((void *)&t6, t5);
        gm_t7b7esi3n9r90 t7 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
        gm_t6fp3q71vjrmk t8;
        GM_ST(uint64_t, (uint8_t *)&t8 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t8 + 0), t6);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t8 + 64), t7);
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l4));
        gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 72));
        gm_t9i5p4vfocfbn t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t11 + 16), t8);
        gm_b0_1 t12 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t4, &t11, t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ilvs9k8(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_ilvs9k8 F;
    void * gm_l0; /* n */
    uint32_t gm_l1; /* levels */
    uint32_t gm_l2; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)16ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)t6) + 8) + 8));
            gm_l1 = t9;
            uint32_t t10 = GM_LD(uint32_t, (((((uint8_t *)t6) + 8) + 8) + 4));
            gm_l2 = t10;
            {
                {
                    uint32_t t11 = gm_l1;
                    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l2));
                    uint8_t t13 = ((t11 == t12));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    uint32_t t14 = gm_l2;
                    uint64_t t15 = (uint64_t)t14;
                    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l4) + 8));
                    uint8_t t17 = (t15 < t16);
                    if (!t17) {
                        goto gm_lb4;
                    }
                    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l4));
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l4) + 8));
                    uint32_t t20 = gm_l2;
                    if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srccujoh2vgr9aq, 731, 68);
                    GM_ST(uint8_t, ((((uint8_t *)t18) + (uintptr_t)t20 * 32) + 26), ((uint8_t)1));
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
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ldrqubm(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_ldrqubm F;
    uint32_t gm_l1; /* w */
    GM_STACK_CHECK(&F, 1414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf8kfhcnval78 gm_l2;
    {
        {
            {
                void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
                void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
                gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t5));
                gm_f_word_1sfojus((void *)&gm_l2, (void *)NULL, cx, NULL, t4, t6, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l2))[48] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l0), ((uint8_t *)&gm_l2), 48);
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
                uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l21));
                gm_tlg23kb3oj23s t10;
                gm_f_local_place_qnf3mb2((void *)&t10, t9);
                gm_t7b7esi3n9r90 t11 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
                gm_t6fp3q71vjrmk t12;
                GM_ST(uint64_t, (uint8_t *)&t12 + 56, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t12 + 0), t10);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t12 + 64), t11);
                void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
                gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 72));
                gm_t9i5p4vfocfbn t15;
                memset(&t15, 0, sizeof t15);
                GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)25ULL));
                GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t15 + 16), t12);
                gm_b0_1 t16 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t8, &t15, t14);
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
    void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
    uint32_t t20 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t20;
    {
        void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t22 = gm_l1;
        gm_tf8kfhcnval78 t23;
        memset(&t23, 0, sizeof t23);
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
        gm_tg85uffmq8b38 t25;
        GM_ST(uint8_t, (uint8_t *)&t25 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t25 + 6, 0);
        GM_ST(uint64_t, (uint8_t *)&t25 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t22);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 4), t24);
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t25 + 16), t23);
        void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
        gm_t9i5p4vfocfbn t28;
        memset(&t28, 0, sizeof t28);
        GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)15ULL));
        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t28 + 16), t25);
        gm_b0_1 t29 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t21, &t28, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t30 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l21));
        gm_tlg23kb3oj23s t32;
        gm_f_local_place_qnf3mb2((void *)&t32, t31);
        uint32_t t33 = gm_l1;
        gm_t7b7esi3n9r90 t34;
        memset(&t34, 0, sizeof t34);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 16), t33);
        gm_t6fp3q71vjrmk t35;
        GM_ST(uint64_t, (uint8_t *)&t35 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t35 + 0), t32);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t35 + 64), t34);
        void * t36 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t36) + 72));
        gm_t9i5p4vfocfbn t38;
        memset(&t38, 0, sizeof t38);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t38 + 16), t35);
        gm_b0_1 t39 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t30, &t38, t37);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_qp0voj9(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_qp0voj9 F;
    GM_STACK_CHECK(&F, 501u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t gm_l0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l0));
        uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l5));
        gm_tlg23kb3oj23s t4;
        gm_f_local_place_qnf3mb2((void *)&t4, t3);
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t5));
        uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l2));
        if (t7) {
            gm_l0 = ((uint64_t)0ULL);
        } else {
            gm_l0 = ((uint64_t)1ULL);
        }
        uint64_t t8 = gm_l0;
        gm_tfbnciphf3261 t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t9 + 0), t6);
        GM_ST(uint64_t, ((uint8_t *)&t9 + 8), t8);
        gm_t7b7esi3n9r90 t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t10 + 16), t9);
        gm_t6fp3q71vjrmk t11;
        GM_ST(uint64_t, (uint8_t *)&t11 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t11 + 0), t4);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 64), t10);
        void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 72));
        gm_t9i5p4vfocfbn t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t14 + 16), t11);
        gm_b0_1 t15 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t2, &t14, t13);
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
__attribute__((aligned(4))) void gm_f_get_d0bmskj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3) {
    struct gm_fr_get_d0bmskj F;
    gm_b16_8 gm_l3; /* args */
    gm_t88rcucg1b7uk gm_l5; /* usize_ty */
    gm_t88rcucg1b7uk gm_l8; /* pointee */
    void * gm_l10; /* base */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* is_const */
    gm_t88rcucg1b7uk gm_l16; /* el */
    gm_t88rcucg1b7uk gm_l18; /* pt */
    uint32_t gm_l20; /* d */
    uint32_t gm_l22; /* ok */
    gm_b16_8 gm_l23; /* found */
    gm_b16_8 gm_l24; /* missing */
    GM_STACK_CHECK(&F, 3406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_t7b7esi3n9r90 gm_l25;
    gm_tlehlk3mrhb8h gm_l26;
    gm_tlehlk3mrhb8h gm_l27;
    gm_tbccvikg6b96e gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_tlg23kb3oj23s gm_l30;
    gm_tfonjjajjj3jq gm_l31;
    gm_tfonjjajjj3jq gm_l32;
    {
        void * t14 = F.l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        F.l4 = t15;
        void * t16 = F.l4;
        void * t17 = (void *)(((uint8_t *)t16) + 8);
        gm_t88rcucg1b7uk t18 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t18;
        {
            {
                {
                    void * t19 = F.l4;
                    void * t20 = (void *)(((uint8_t *)t19) + 8);
                    void * t21 = F.l1;
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
                    gm_f_kind_jcnt4hm((void *)&gm_l26, t20, GM_CONV(gm_csguankko4lmhd, t22));
                }
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)13ULL));
                if (!t24) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l26) + 8));
                F.l6 = t25;
                gm_t88rcucg1b7uk t26 = F.l6;
                F.l7 = t26;
                gm_t15hmfia7l7vj t27 = F.l2;
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
                uint8_t t29 = (uint8_t)((t28 == ((uint8_t)38ULL)));
                gm_t15hmfia7l7vj t30;
                GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)38ULL));
                if (t29) {
                    {
                        {
                            void * t31 = F.l4;
                            void * t32 = (void *)(((uint8_t *)t31) + 8);
                            gm_t88rcucg1b7uk t33 = F.l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l27, t32, GM_CONV(gm_csguankko4lmhd, t33));
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)8ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 4));
                            gm_l8 = t36;
                            gm_t88rcucg1b7uk t37 = gm_l8;
                            F.l7 = t37;
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    void * t38 = F.l4;
                    gm_t88rcucg1b7uk t39 = F.l7;
                    gm_f_layout_a5ovnrm((void *)&gm_l28, (void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                F.l9 = t40;
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t42, gm_srccujoh2vgr9aq, 516, 14);
                void * t43 = (void *)(((uint8_t *)t41) + (uintptr_t)((uint64_t)0ULL) * 88);
                gm_l10 = t43;
                {
                    gm_tlg23kb3oj23s t44;
                    gm_f_local_place_qnf3mb2((void *)&t44, ((uint32_t)0ULL));
                    F.l11 = t44;
                }
                gm_t9805qtonbsag t45;
                memset(&t45, 0, sizeof t45);
                F.l12 = t45;
                {
                    gm_t88rcucg1b7uk t46 = gm_l5;
                    gm_tfbnciphf3261 t47;
                    GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t47 + 0), t46);
                    GM_ST(uint64_t, ((uint8_t *)&t47 + 8), ((uint64_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t47);
                }
                {
                    void * t48 = F.l4;
                    void * t49 = (void *)(((uint8_t *)t48) + 8);
                    void * t50 = gm_l10;
                    gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
                    gm_f_kind_jcnt4hm((void *)&gm_l29, t49, GM_CONV(gm_csguankko4lmhd, t51));
                }
                {
                    {
                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
                        if (!t53) {
                            goto gm_lb6;
                        }
                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l14 = t54;
                        {
                            void * t55 = F.l0;
                            void * t56 = gm_l10;
                            gm_f_operand_place_cdle4ls((void *)&gm_l31, (void *)NULL, cx, NULL, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l31))[56] != 0);
                        if (t57) {
                            memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l31), 56);
                        } else {
                            void * t58 = F.l0;
                            void * t59 = F.l1;
                            gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t58, t59);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l30), 56);
                        }
                        gm_t15hmfia7l7vj t60 = F.l2;
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)38ULL)));
                        gm_t15hmfia7l7vj t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)38ULL));
                        if (t62) {
                            void * t64 = F.l0;
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_f_mark_addressed_t8qojin(t64, t65);
                        }
                        {
                            gm_t88rcucg1b7uk t66 = gm_l5;
                            uint64_t t67 = gm_l14;
                            gm_tfbnciphf3261 t68;
                            GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t68 + 0), t66);
                            GM_ST(uint64_t, ((uint8_t *)&t68 + 8), t67);
                            GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t68);
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t70 = (uint8_t)(t69 == ((uint8_t)10ULL));
                        if (!t70) {
                            goto gm_lb7;
                        }
                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l15 = t71;
                        gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 4));
                        gm_l16 = t72;
                        {
                            void * t73 = F.l0;
                            void * t74 = gm_l10;
                            gm_f_operand_place_cdle4ls((void *)&gm_l32, (void *)NULL, cx, NULL, t73, t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l32))[56] != 0);
                        if (t75) {
                            memmove(((uint8_t *)&F.l17), ((uint8_t *)&gm_l32), 56);
                        } else {
                            void * t76 = F.l0;
                            void * t77 = F.l1;
                            gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t76, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            void * t78 = F.l4;
                            void * t79 = (void *)(((uint8_t *)t78) + 8);
                            uint8_t t80 = gm_l15;
                            gm_t88rcucg1b7uk t81 = gm_l16;
                            gm_tbngattl1fo51 t82;
                            GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t82 + 0), t80);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t82 + 4), t81);
                            gm_tlehlk3mrhb8h t83;
                            memset(&t83, 0, sizeof t83);
                            GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)9ULL));
                            GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t83 + 8), t82);
                            gm_t88rcucg1b7uk t84 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t79, &t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t84;
                        }
                        {
                            void * t85 = F.l0;
                            void * t86 = F.l0;
                            gm_tb31k5l794t7p t87;
                            GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 0), ((uint32_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t87 + 8), ((uint64_t)0ULL));
                            gm_tfqmtuprvunod t88;
                            memset(&t88, 0, sizeof t88);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                            gm_tlg23kb3oj23s t89;
                            gm_f_project_6hpd48e((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l17)), &t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t90 = gm_l18;
                            void * t91 = F.l1;
                            gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t91) + 72));
                            gm_t7b7esi3n9r90 t93;
                            gm_f_load_go4fgkp((void *)&t93, (void *)NULL, cx, NULL, t86, &t89, t90, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t94 = gm_l18;
                            void * t95 = F.l1;
                            gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 72));
                            uint32_t t97 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t85, &t93, t94, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t9805qtonbsag t98;
                            GM_ST(uint8_t, (uint8_t *)&t98 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t98 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t98), t97);
                            ((uint8_t *)&t98)[4] = 1;
                            F.l12 = t98;
                        }
                        {
                            void * t99 = F.l0;
                            void * t100 = F.l0;
                            gm_tlg23kb3oj23s t101 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l17));
                            uint64_t t102 = gm_f_ptr_size_lig81gu((void *)NULL, cx, NULL, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tb31k5l794t7p t103;
                            GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t103 + 0), ((uint32_t)1ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                            gm_tfqmtuprvunod t104;
                            memset(&t104, 0, sizeof t104);
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t104 + 16), t103);
                            gm_tlg23kb3oj23s t105;
                            gm_f_project_6hpd48e((void *)&t105, (void *)NULL, cx, NULL, &t101, &t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t106 = gm_l5;
                            void * t107 = F.l1;
                            gm_tl874t2atnlh3 t108 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t107) + 72));
                            gm_f_load_go4fgkp((void *)&F.l13, (void *)NULL, cx, NULL, t99, &t105, t106, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        void * t109 = F.l0;
                        void * t110 = F.l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t109, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 521, 5);
                }
gm_lb5:;
                {
                    gm_t88rcucg1b7uk t111 = gm_l5;
                    gm_tfbnciphf3261 t112;
                    GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t111);
                    GM_ST(uint64_t, ((uint8_t *)&t112 + 8), ((uint64_t)0ULL));
                    gm_t7b7esi3n9r90 t113;
                    GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                    F.l19 = t113;
                }
                {
                    {
                        uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t115 = (uint8_t)(t114 == ((uint8_t)39ULL));
                        if (!t115) {
                            goto gm_lb10;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t117 = (uint8_t)(t116 == ((uint8_t)40ULL));
                        if (!t117) {
                            goto gm_lb11;
                        }
                        void * t118 = F.l0;
                        gm_t88rcucg1b7uk t119 = gm_l5;
                        uint32_t t120 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l20 = t120;
                        {
                            void * t121 = F.l0;
                            uint32_t t122 = gm_l20;
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)1ULL));
                            gm_t88rcucg1b7uk t124 = gm_l5;
                            gm_tfbnciphf3261 t125;
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(uint64_t, ((uint8_t *)&t125 + 8), ((uint64_t)1ULL));
                            gm_ts6oqppjh0ba3 t126;
                            GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t126 + 1), t123);
                            gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                            gm_t7b7esi3n9r90 t128;
                            GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t128 + 16), t125);
                            gm_t1ctgp8j1v2as t129;
                            GM_ST(uint16_t, (uint8_t *)&t129 + 6, 0);
                            GM_ST(uint64_t, (uint8_t *)&t129 + 8, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t129 + 0), t122);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t129 + 4), t126);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 16), t127);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 64), t128);
                            void * t130 = F.l1;
                            gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t130) + 72));
                            gm_t9i5p4vfocfbn t132;
                            memset(&t132, 0, sizeof t132);
                            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t132 + 16), t129);
                            gm_b0_1 t133 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t121, &t132, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            uint32_t t134 = gm_l20;
                            gm_t7b7esi3n9r90 t135;
                            memset(&t135, 0, sizeof t135);
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t135 + 16), t134);
                            F.l19 = t135;
                        }
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        void * t136 = F.l0;
                        void * t137 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t138, gm_srccujoh2vgr9aq, 543, 29);
                        void * t139 = (void *)(((uint8_t *)t137) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_t7b7esi3n9r90 t140;
                        gm_f_expr_tp86bm9((void *)&t140, (void *)NULL, cx, NULL, t136, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l19 = t140;
                        goto gm_lb9;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 536, 5);
                }
gm_lb9:;
                void * t141 = F.l0;
                void * t142 = F.l1;
                gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t142));
                uint32_t t144 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t141, t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t144;
                void * t145 = F.l0;
                void * t146 = F.l4;
                void * t147 = (void *)(((uint8_t *)t146) + 8);
                gm_t88rcucg1b7uk t148 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t149 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t145, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t149;
                {
                    void * t150 = F.l0;
                    uint32_t t151 = gm_l22;
                    gm_ts6oqppjh0ba3 t152;
                    GM_ST(uint8_t, (uint8_t *)&t152 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)10ULL));
                    gm_t7b7esi3n9r90 t153 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l19));
                    gm_t7b7esi3n9r90 t154 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                    gm_t1ctgp8j1v2as t155;
                    GM_ST(uint16_t, (uint8_t *)&t155 + 6, 0);
                    GM_ST(uint64_t, (uint8_t *)&t155 + 8, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t155 + 0), t151);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t155 + 4), t152);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 16), t153);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 64), t154);
                    void * t156 = F.l1;
                    gm_tl874t2atnlh3 t157 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t156) + 72));
                    gm_t9i5p4vfocfbn t158;
                    memset(&t158, 0, sizeof t158);
                    GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t158 + 16), t155);
                    gm_b0_1 t159 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t150, &t158, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t160 = F.l0;
                gm_closure t161 = ((gm_closure){(void *)gm_f_fn_7u7ff0f, (void *)&F.h, cx});
                gm_b16_8 t162 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t160, t161);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t162;
                void * t163 = F.l0;
                gm_closure t164 = ((gm_closure){(void *)gm_f_fn_ldrqubm, (void *)&F.h, cx});
                gm_b16_8 t165 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t163, t164);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t165;
                {
                    void * t166 = F.l0;
                    uint32_t t167 = gm_l22;
                    gm_b16_8 t168 = gm_l23;
                    gm_b16_8 t169 = gm_l24;
                    gm_t7b7esi3n9r90 t170;
                    memset(&t170, 0, sizeof t170);
                    GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t170 + 16), t167);
                    gm_t1s3s9ds8udn4 t171;
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t171 + 0), t170);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 48), t168);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 64), t169);
                    void * t172 = F.l1;
                    gm_tl874t2atnlh3 t173 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t172) + 72));
                    gm_t9i5p4vfocfbn t174;
                    memset(&t174, 0, sizeof t174);
                    GM_ST(uint8_t, ((uint8_t *)&t174 + 0), ((uint8_t)29ULL));
                    GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t174 + 16), t171);
                    gm_b0_1 t175 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t166, &t174, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t176 = F.l0;
                    uint32_t t177 = F.l21;
                    gm_tlg23kb3oj23s t178;
                    gm_f_local_place_qnf3mb2((void *)&t178, t177);
                    void * t179 = F.l1;
                    gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t179));
                    void * t181 = F.l1;
                    gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                    gm_f_load_go4fgkp((void *)&gm_l25, (void *)NULL, cx, NULL, t176, &t178, t180, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
            void * t183 = F.l0;
            void * t184 = F.l1;
            gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t183, t184);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
            gm_l25 = GM_ZERO(gm_t7b7esi3n9r90);
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l25), 48);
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
__attribute__((aligned(4))) void gm_f_get_d0bmskj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3) {
    struct gm_fr_get_d0bmskj F;
    gm_b16_8 gm_l3; /* args */
    gm_t88rcucg1b7uk gm_l5; /* usize_ty */
    gm_t88rcucg1b7uk gm_l8; /* pointee */
    void * gm_l10; /* base */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* is_const */
    gm_t88rcucg1b7uk gm_l16; /* el */
    gm_t88rcucg1b7uk gm_l18; /* pt */
    uint32_t gm_l20; /* d */
    uint32_t gm_l22; /* ok */
    gm_b16_8 gm_l23; /* found */
    gm_b16_8 gm_l24; /* missing */
    GM_STACK_CHECK(&F, 3406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_t7b7esi3n9r90 gm_l25;
    gm_tlehlk3mrhb8h gm_l26;
    gm_tlehlk3mrhb8h gm_l27;
    gm_tbccvikg6b96e gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_tlg23kb3oj23s gm_l30;
    gm_tfonjjajjj3jq gm_l31;
    gm_tfonjjajjj3jq gm_l32;
    {
        void * t14 = F.l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        F.l4 = t15;
        void * t16 = F.l4;
        void * t17 = (void *)(((uint8_t *)t16) + 8);
        gm_t88rcucg1b7uk t18 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t18;
        {
            {
                {
                    void * t19 = F.l4;
                    void * t20 = (void *)(((uint8_t *)t19) + 8);
                    void * t21 = F.l1;
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
                    gm_f_kind_jcnt4hm((void *)&gm_l26, t20, GM_CONV(gm_csguankko4lmhd, t22));
                }
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)13ULL));
                if (!t24) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l26) + 8));
                F.l6 = t25;
                gm_t88rcucg1b7uk t26 = F.l6;
                F.l7 = t26;
                gm_t15hmfia7l7vj t27 = F.l2;
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
                uint8_t t29 = (uint8_t)((t28 == ((uint8_t)38ULL)));
                gm_t15hmfia7l7vj t30;
                GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)38ULL));
                if (t29) {
                    {
                        {
                            void * t31 = F.l4;
                            void * t32 = (void *)(((uint8_t *)t31) + 8);
                            gm_t88rcucg1b7uk t33 = F.l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l27, t32, GM_CONV(gm_csguankko4lmhd, t33));
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)8ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 4));
                            gm_l8 = t36;
                            gm_t88rcucg1b7uk t37 = gm_l8;
                            F.l7 = t37;
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    void * t38 = F.l4;
                    gm_t88rcucg1b7uk t39 = F.l7;
                    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                F.l9 = t40;
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t42, gm_srccujoh2vgr9aq, 516, 14);
                void * t43 = (void *)(((uint8_t *)t41) + (uintptr_t)((uint64_t)0ULL) * 88);
                gm_l10 = t43;
                {
                    gm_tlg23kb3oj23s t44;
                    gm_f_local_place_qnf3mb2((void *)&t44, ((uint32_t)0ULL));
                    F.l11 = t44;
                }
                gm_t9805qtonbsag t45;
                memset(&t45, 0, sizeof t45);
                F.l12 = t45;
                {
                    gm_t88rcucg1b7uk t46 = gm_l5;
                    gm_tfbnciphf3261 t47;
                    GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t47 + 0), t46);
                    GM_ST(uint64_t, ((uint8_t *)&t47 + 8), ((uint64_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t47);
                }
                {
                    void * t48 = F.l4;
                    void * t49 = (void *)(((uint8_t *)t48) + 8);
                    void * t50 = gm_l10;
                    gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
                    gm_f_kind_jcnt4hm((void *)&gm_l29, t49, GM_CONV(gm_csguankko4lmhd, t51));
                }
                {
                    {
                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
                        if (!t53) {
                            goto gm_lb6;
                        }
                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l14 = t54;
                        {
                            void * t55 = F.l0;
                            void * t56 = gm_l10;
                            gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l31))[56] != 0);
                        if (t57) {
                            memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l31), 56);
                        } else {
                            void * t58 = F.l0;
                            void * t59 = F.l1;
                            gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t58, t59);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l30), 56);
                        }
                        gm_t15hmfia7l7vj t60 = F.l2;
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)38ULL)));
                        gm_t15hmfia7l7vj t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)38ULL));
                        if (t62) {
                            void * t64 = F.l0;
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_f_mark_addressed_t8qojin(t64, t65);
                        }
                        {
                            gm_t88rcucg1b7uk t66 = gm_l5;
                            uint64_t t67 = gm_l14;
                            gm_tfbnciphf3261 t68;
                            GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t68 + 0), t66);
                            GM_ST(uint64_t, ((uint8_t *)&t68 + 8), t67);
                            GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t68);
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t70 = (uint8_t)(t69 == ((uint8_t)10ULL));
                        if (!t70) {
                            goto gm_lb7;
                        }
                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l15 = t71;
                        gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 4));
                        gm_l16 = t72;
                        {
                            void * t73 = F.l0;
                            void * t74 = gm_l10;
                            gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l32, (void *)NULL, cx, NULL, t73, t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l32))[56] != 0);
                        if (t75) {
                            memmove(((uint8_t *)&F.l17), ((uint8_t *)&gm_l32), 56);
                        } else {
                            void * t76 = F.l0;
                            void * t77 = F.l1;
                            gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t76, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            void * t78 = F.l4;
                            void * t79 = (void *)(((uint8_t *)t78) + 8);
                            uint8_t t80 = gm_l15;
                            gm_t88rcucg1b7uk t81 = gm_l16;
                            gm_tbngattl1fo51 t82;
                            GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t82 + 0), t80);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t82 + 4), t81);
                            gm_tlehlk3mrhb8h t83;
                            memset(&t83, 0, sizeof t83);
                            GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)9ULL));
                            GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t83 + 8), t82);
                            gm_t88rcucg1b7uk t84 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t79, &t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t84;
                        }
                        {
                            void * t85 = F.l0;
                            void * t86 = F.l0;
                            gm_tb31k5l794t7p t87;
                            GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 0), ((uint32_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t87 + 8), ((uint64_t)0ULL));
                            gm_tfqmtuprvunod t88;
                            memset(&t88, 0, sizeof t88);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                            gm_tlg23kb3oj23s t89;
                            gm_f_project_6hpd48e_sso7d0d((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l17)), &t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t90 = gm_l18;
                            void * t91 = F.l1;
                            gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t91) + 72));
                            gm_t7b7esi3n9r90 t93;
                            gm_f_load_go4fgkp_sso7d0d((void *)&t93, (void *)NULL, cx, NULL, t86, &t89, t90, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t94 = gm_l18;
                            void * t95 = F.l1;
                            gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 72));
                            uint32_t t97 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t85, &t93, t94, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t9805qtonbsag t98;
                            GM_ST(uint8_t, (uint8_t *)&t98 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t98 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t98), t97);
                            ((uint8_t *)&t98)[4] = 1;
                            F.l12 = t98;
                        }
                        {
                            void * t99 = F.l0;
                            void * t100 = F.l0;
                            gm_tlg23kb3oj23s t101 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l17));
                            uint64_t t102 = gm_f_ptr_size_lig81gu_sso7d0d((void *)NULL, cx, NULL, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tb31k5l794t7p t103;
                            GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t103 + 0), ((uint32_t)1ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                            gm_tfqmtuprvunod t104;
                            memset(&t104, 0, sizeof t104);
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t104 + 16), t103);
                            gm_tlg23kb3oj23s t105;
                            gm_f_project_6hpd48e_sso7d0d((void *)&t105, (void *)NULL, cx, NULL, &t101, &t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t106 = gm_l5;
                            void * t107 = F.l1;
                            gm_tl874t2atnlh3 t108 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t107) + 72));
                            gm_f_load_go4fgkp_sso7d0d((void *)&F.l13, (void *)NULL, cx, NULL, t99, &t105, t106, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        void * t109 = F.l0;
                        void * t110 = F.l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t109, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 521, 5);
                }
gm_lb5:;
                {
                    gm_t88rcucg1b7uk t111 = gm_l5;
                    gm_tfbnciphf3261 t112;
                    GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t111);
                    GM_ST(uint64_t, ((uint8_t *)&t112 + 8), ((uint64_t)0ULL));
                    gm_t7b7esi3n9r90 t113;
                    GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                    F.l19 = t113;
                }
                {
                    {
                        uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t115 = (uint8_t)(t114 == ((uint8_t)39ULL));
                        if (!t115) {
                            goto gm_lb10;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t117 = (uint8_t)(t116 == ((uint8_t)40ULL));
                        if (!t117) {
                            goto gm_lb11;
                        }
                        void * t118 = F.l0;
                        gm_t88rcucg1b7uk t119 = gm_l5;
                        uint32_t t120 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l20 = t120;
                        {
                            void * t121 = F.l0;
                            uint32_t t122 = gm_l20;
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)1ULL));
                            gm_t88rcucg1b7uk t124 = gm_l5;
                            gm_tfbnciphf3261 t125;
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(uint64_t, ((uint8_t *)&t125 + 8), ((uint64_t)1ULL));
                            gm_ts6oqppjh0ba3 t126;
                            GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t126 + 1), t123);
                            gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                            gm_t7b7esi3n9r90 t128;
                            GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t128 + 16), t125);
                            gm_t1ctgp8j1v2as t129;
                            GM_ST(uint16_t, (uint8_t *)&t129 + 6, 0);
                            GM_ST(uint64_t, (uint8_t *)&t129 + 8, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t129 + 0), t122);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t129 + 4), t126);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 16), t127);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 64), t128);
                            void * t130 = F.l1;
                            gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t130) + 72));
                            gm_t9i5p4vfocfbn t132;
                            memset(&t132, 0, sizeof t132);
                            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t132 + 16), t129);
                            gm_b0_1 t133 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t121, &t132, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            uint32_t t134 = gm_l20;
                            gm_t7b7esi3n9r90 t135;
                            memset(&t135, 0, sizeof t135);
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t135 + 16), t134);
                            F.l19 = t135;
                        }
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        void * t136 = F.l0;
                        void * t137 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t138, gm_srccujoh2vgr9aq, 543, 29);
                        void * t139 = (void *)(((uint8_t *)t137) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_t7b7esi3n9r90 t140;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&t140, (void *)NULL, cx, NULL, t136, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l19 = t140;
                        goto gm_lb9;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 536, 5);
                }
gm_lb9:;
                void * t141 = F.l0;
                void * t142 = F.l1;
                gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t142));
                uint32_t t144 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t141, t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t144;
                void * t145 = F.l0;
                void * t146 = F.l4;
                void * t147 = (void *)(((uint8_t *)t146) + 8);
                gm_t88rcucg1b7uk t148 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t149 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t145, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t149;
                {
                    void * t150 = F.l0;
                    uint32_t t151 = gm_l22;
                    gm_ts6oqppjh0ba3 t152;
                    GM_ST(uint8_t, (uint8_t *)&t152 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)10ULL));
                    gm_t7b7esi3n9r90 t153 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l19));
                    gm_t7b7esi3n9r90 t154 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                    gm_t1ctgp8j1v2as t155;
                    GM_ST(uint16_t, (uint8_t *)&t155 + 6, 0);
                    GM_ST(uint64_t, (uint8_t *)&t155 + 8, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t155 + 0), t151);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t155 + 4), t152);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 16), t153);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 64), t154);
                    void * t156 = F.l1;
                    gm_tl874t2atnlh3 t157 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t156) + 72));
                    gm_t9i5p4vfocfbn t158;
                    memset(&t158, 0, sizeof t158);
                    GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t158 + 16), t155);
                    gm_b0_1 t159 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t150, &t158, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t160 = F.l0;
                gm_closure t161 = ((gm_closure){(void *)gm_f_fn_7u7ff0f, (void *)&F.h, cx});
                gm_b16_8 t162 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t162;
                void * t163 = F.l0;
                gm_closure t164 = ((gm_closure){(void *)gm_f_fn_ldrqubm, (void *)&F.h, cx});
                gm_b16_8 t165 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t163, t164);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t165;
                {
                    void * t166 = F.l0;
                    uint32_t t167 = gm_l22;
                    gm_b16_8 t168 = gm_l23;
                    gm_b16_8 t169 = gm_l24;
                    gm_t7b7esi3n9r90 t170;
                    memset(&t170, 0, sizeof t170);
                    GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t170 + 16), t167);
                    gm_t1s3s9ds8udn4 t171;
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t171 + 0), t170);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 48), t168);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 64), t169);
                    void * t172 = F.l1;
                    gm_tl874t2atnlh3 t173 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t172) + 72));
                    gm_t9i5p4vfocfbn t174;
                    memset(&t174, 0, sizeof t174);
                    GM_ST(uint8_t, ((uint8_t *)&t174 + 0), ((uint8_t)29ULL));
                    GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t174 + 16), t171);
                    gm_b0_1 t175 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t166, &t174, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t176 = F.l0;
                    uint32_t t177 = F.l21;
                    gm_tlg23kb3oj23s t178;
                    gm_f_local_place_qnf3mb2((void *)&t178, t177);
                    void * t179 = F.l1;
                    gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t179));
                    void * t181 = F.l1;
                    gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                    gm_f_load_go4fgkp_sso7d0d((void *)&gm_l25, (void *)NULL, cx, NULL, t176, &t178, t180, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb1;
            }
gm_lb2:;
            void * t183 = F.l0;
            void * t184 = F.l1;
            gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t183, t184);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
            gm_l25 = GM_ZERO(gm_t7b7esi3n9r90);
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l25), 48);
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
inline __attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_in_temp_t7gs0ds F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* d */
    GM_STACK_CHECK(&F, 414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l4 = t6;
            uint32_t t7 = gm_l4;
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l2;
    uint32_t t10 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t10;
    {
        void * t11 = gm_l0;
        uint32_t t12 = gm_l5;
        gm_t7b7esi3n9r90 t13 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_tf4lk4crue8vt t14;
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t14 + 16), t13);
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_t9i5p4vfocfbn t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t16 + 16), t14);
        gm_b0_1 t17 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t11, &t16, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t18 = gm_l5;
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
inline __attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_in_temp_t7gs0ds F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* d */
    GM_STACK_CHECK(&F, 414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l4 = t6;
            uint32_t t7 = gm_l4;
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l2;
    uint32_t t10 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t10;
    {
        void * t11 = gm_l0;
        uint32_t t12 = gm_l5;
        gm_t7b7esi3n9r90 t13 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_tf4lk4crue8vt t14;
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t14 + 16), t13);
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_t9i5p4vfocfbn t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t16 + 16), t14);
        gm_b0_1 t17 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t11, &t16, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t18 = gm_l5;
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
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4) {
    struct gm_fr_index_place_3gfu5dn F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    void * gm_l3; /* index */
    uint8_t gm_l4; /* checked */
    void * gm_l5; /* s */
    uint64_t gm_l6; /* esz */
    gm_t88rcucg1b7uk gm_l7; /* usize_ty */
    uint64_t gm_l8; /* len */
    gm_tnnjeerolos0a gm_l9; /* kind */
    uint8_t gm_l12; /* is_const */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    uint32_t gm_l18; /* t */
    gm_t88rcucg1b7uk gm_l21; /* pointee */
    uint64_t gm_l22; /* len */
    gm_tnnjeerolos0a gm_l23; /* kind */
    GM_STACK_CHECK(&F, 2947u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l26;
    gm_tfonjjajjj3jq gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    gm_tfonjjajjj3jq gm_l29;
    uint8_t gm_l30;
    gm_tfonjjajjj3jq gm_l31;
    gm_tfonjjajjj3jq gm_l32;
    gm_tfonjjajjj3jq gm_l33;
    gm_tlehlk3mrhb8h gm_l34;
    uint8_t gm_l35;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l5 = t13;
    {
        void * t14 = gm_l5;
        void * t15 = gm_l1;
        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t15));
        gm_f_layout_a5ovnrm((void *)&gm_l26, (void *)NULL, cx, NULL, t14, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
    gm_l6 = t17;
    void * t18 = gm_l5;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t20;
    {
        void * t21 = gm_l5;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l2;
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l28, t22, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)11ULL));
            if (!t26) {
                goto gm_lb2;
            }
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
            gm_l8 = t27;
            gm_tnnjeerolos0a t28 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l28) + 8) + 12));
            gm_l9 = t28;
            {
                void * t29 = gm_l0;
                void * t30 = gm_l2;
                gm_f_operand_place_cdle4ls((void *)&gm_l29, (void *)NULL, cx, NULL, t29, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l29))[56] != 0);
            if (t31) {
                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l29), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t32 = gm_l0;
                void * t33 = gm_l3;
                gm_f_expr_tp86bm9((void *)&F.l11, (void *)NULL, cx, NULL, t32, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t34 = gm_l4;
            if (t34) {
                gm_l30 = ((uint8_t)1);
            } else {
                void * t35 = gm_l0;
                gm_tnnjeerolos0a t36 = gm_l9;
                uint8_t t37 = gm_f_tag_unproven_qhdf1hb(t35, t36);
                gm_l30 = t37;
            }
            uint8_t t38 = gm_l30;
            if (t38) {
                void * t39 = gm_l0;
                gm_t88rcucg1b7uk t40 = gm_l7;
                uint64_t t41 = gm_l8;
                gm_tfbnciphf3261 t42;
                GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42 + 0), t40);
                GM_ST(uint64_t, ((uint8_t *)&t42 + 8), t41);
                void * t43 = gm_l1;
                gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 72));
                gm_t7b7esi3n9r90 t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t45 + 16), t42);
                gm_b0_1 t46 = gm_f_check_bounds_6f9s0q1((void *)NULL, cx, NULL, t39, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l11)), &t45, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                uint64_t t47 = gm_l6;
                gm_t7b7esi3n9r90 t48 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l11));
                gm_t592joge1j4uv t49;
                GM_ST(uint64_t, (uint8_t *)&t49 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t49 + 0), t48);
                GM_ST(uint64_t, ((uint8_t *)&t49 + 48), t47);
                gm_tfqmtuprvunod t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t50 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)1ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t50 + 16), t49);
                gm_tlg23kb3oj23s t51;
                gm_f_project_6hpd48e((void *)&t51, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l10)), &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l27 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l27 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l27 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l27), t51);
                ((uint8_t *)&gm_l27)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)10ULL));
            if (!t53) {
                goto gm_lb3;
            }
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 8));
            gm_l12 = t54;
            gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l28) + 8) + 4));
            gm_l13 = t55;
            {
                void * t56 = gm_l0;
                void * t57 = gm_l2;
                gm_f_operand_place_cdle4ls((void *)&gm_l31, (void *)NULL, cx, NULL, t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t58 = (uint8_t)((((uint8_t *)&gm_l31))[56] != 0);
            if (t58) {
                memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l31), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t59 = gm_l0;
                gm_tb31k5l794t7p t60;
                GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 0), ((uint32_t)0ULL));
                GM_ST(uint64_t, ((uint8_t *)&t60 + 8), ((uint64_t)0ULL));
                gm_tfqmtuprvunod t61;
                memset(&t61, 0, sizeof t61);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t61 + 16), t60);
                gm_tlg23kb3oj23s t62;
                gm_f_project_6hpd48e((void *)&t62, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l14)), &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t63 = gm_l5;
                void * t64 = (void *)(((uint8_t *)t63) + 8);
                uint8_t t65 = gm_l12;
                gm_t88rcucg1b7uk t66 = gm_l13;
                gm_tbngattl1fo51 t67;
                GM_ST(uint8_t, (uint8_t *)&t67 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t67 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t67 + 0), t65);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t67 + 4), t66);
                gm_tlehlk3mrhb8h t68;
                memset(&t68, 0, sizeof t68);
                GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)9ULL));
                GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t68 + 8), t67);
                gm_t88rcucg1b7uk t69 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t64, &t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t70 = gm_l1;
                gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 72));
                gm_f_load_go4fgkp((void *)&F.l15, (void *)NULL, cx, NULL, t59, &t62, t69, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t72 = gm_l0;
                void * t73 = gm_l0;
                gm_tlg23kb3oj23s t74 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l14));
                uint64_t t75 = gm_f_ptr_size_lig81gu((void *)NULL, cx, NULL, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tb31k5l794t7p t76;
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t76 + 0), ((uint32_t)1ULL));
                GM_ST(uint64_t, ((uint8_t *)&t76 + 8), t75);
                gm_tfqmtuprvunod t77;
                memset(&t77, 0, sizeof t77);
                GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t77 + 16), t76);
                gm_tlg23kb3oj23s t78;
                gm_f_project_6hpd48e((void *)&t78, (void *)NULL, cx, NULL, &t74, &t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t79 = gm_l7;
                void * t80 = gm_l1;
                gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t80) + 72));
                gm_f_load_go4fgkp((void *)&F.l16, (void *)NULL, cx, NULL, t72, &t78, t79, t81);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t82 = gm_l0;
                void * t83 = gm_l3;
                gm_f_expr_tp86bm9((void *)&F.l17, (void *)NULL, cx, NULL, t82, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t84 = gm_l4;
            if (t84) {
                void * t85 = gm_l0;
                void * t86 = gm_l1;
                gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t86) + 72));
                gm_b0_1 t88 = gm_f_check_bounds_6f9s0q1((void *)NULL, cx, NULL, t85, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l17)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)), t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)0ULL));
                    if (!t90) {
                        goto gm_lb5;
                    }
                    uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)&F.l15) + 16));
                    gm_l18 = t91;
                    {
                        uint32_t t92 = gm_l18;
                        uint64_t t93 = gm_l6;
                        gm_t7b7esi3n9r90 t94 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l17));
                        gm_t592joge1j4uv t95;
                        GM_ST(uint64_t, (uint8_t *)&t95 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t95 + 0), t94);
                        GM_ST(uint64_t, ((uint8_t *)&t95 + 48), t93);
                        gm_tu78tssgij60g t96;
                        memset(&t96, 0, sizeof t96);
                        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t96 + 8), t92);
                        gm_tfqmtuprvunod t97;
                        GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t97 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t97 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t97 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t97 + 16), t95);
                        gm_b16_8 t98 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t97);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t99;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t99 + 0), t96);
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 40), t98);
                        GM_ST(uint8_t, (uint8_t *)&gm_l32 + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l32 + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l32 + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l32), t99);
                        ((uint8_t *)&gm_l32)[56] = 1;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l32 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l32), 64);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)9ULL));
            if (!t101) {
                goto gm_lb6;
            }
            {
                void * t102 = gm_l0;
                void * t103 = gm_l2;
                gm_f_expr_tp86bm9((void *)&F.l19, (void *)NULL, cx, NULL, t102, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t104 = gm_l0;
                void * t105 = gm_l3;
                gm_f_expr_tp86bm9((void *)&F.l20, (void *)NULL, cx, NULL, t104, t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t106 = gm_l0;
                void * t107 = gm_l2;
                gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t107));
                void * t109 = gm_l2;
                gm_tl874t2atnlh3 t110 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t109) + 72));
                uint32_t t111 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t106, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19)), t108, t110);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t112 = gm_l6;
                gm_t7b7esi3n9r90 t113 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l20));
                gm_t592joge1j4uv t114;
                GM_ST(uint64_t, (uint8_t *)&t114 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t114 + 0), t113);
                GM_ST(uint64_t, ((uint8_t *)&t114 + 48), t112);
                gm_tu78tssgij60g t115;
                memset(&t115, 0, sizeof t115);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t115 + 8), t111);
                gm_tfqmtuprvunod t116;
                GM_ST(uint8_t, (uint8_t *)&t116 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t116 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t116 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t116 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t116 + 16), t114);
                gm_b16_8 t117 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlg23kb3oj23s t118;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t118 + 0), t115);
                GM_ST(gm_b16_8, ((uint8_t *)&t118 + 40), t117);
                GM_ST(uint8_t, (uint8_t *)&gm_l27 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l27 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l27 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l27), t118);
                ((uint8_t *)&gm_l27)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)8ULL));
            if (!t120) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l28) + 8) + 4));
            gm_l21 = t121;
            {
                {
                    {
                        void * t122 = gm_l5;
                        void * t123 = (void *)(((uint8_t *)t122) + 8);
                        gm_t88rcucg1b7uk t124 = gm_l21;
                        gm_f_kind_jcnt4hm((void *)&gm_l34, t123, GM_CONV(gm_csguankko4lmhd, t124));
                    }
                    uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                    uint8_t t126 = (uint8_t)(t125 == ((uint8_t)11ULL));
                    if (!t126) {
                        goto gm_lb9;
                    }
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    gm_l22 = t127;
                    gm_tnnjeerolos0a t128 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l34) + 8) + 12));
                    gm_l23 = t128;
                    {
                        void * t129 = gm_l0;
                        void * t130 = gm_l2;
                        gm_f_expr_tp86bm9((void *)&F.l24, (void *)NULL, cx, NULL, t129, t130);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t131 = gm_l0;
                        void * t132 = gm_l3;
                        gm_f_expr_tp86bm9((void *)&F.l25, (void *)NULL, cx, NULL, t131, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t133 = gm_l4;
                    if (t133) {
                        gm_l35 = ((uint8_t)1);
                    } else {
                        void * t134 = gm_l0;
                        gm_tnnjeerolos0a t135 = gm_l23;
                        uint8_t t136 = gm_f_tag_unproven_qhdf1hb(t134, t135);
                        gm_l35 = t136;
                    }
                    uint8_t t137 = gm_l35;
                    if (t137) {
                        void * t138 = gm_l0;
                        gm_t88rcucg1b7uk t139 = gm_l7;
                        uint64_t t140 = gm_l22;
                        gm_tfbnciphf3261 t141;
                        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t141 + 0), t139);
                        GM_ST(uint64_t, ((uint8_t *)&t141 + 8), t140);
                        void * t142 = gm_l1;
                        gm_tl874t2atnlh3 t143 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t142) + 72));
                        gm_t7b7esi3n9r90 t144;
                        GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t144 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t144 + 16), t141);
                        gm_b0_1 t145 = gm_f_check_bounds_6f9s0q1((void *)NULL, cx, NULL, t138, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), &t144, t143);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t146 = gm_l0;
                        void * t147 = gm_l2;
                        gm_t88rcucg1b7uk t148 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t147));
                        void * t149 = gm_l2;
                        gm_tl874t2atnlh3 t150 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t149) + 72));
                        uint32_t t151 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t146, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l24)), t148, t150);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t152 = gm_l6;
                        gm_t7b7esi3n9r90 t153 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_t592joge1j4uv t154;
                        GM_ST(uint64_t, (uint8_t *)&t154 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t154 + 0), t153);
                        GM_ST(uint64_t, ((uint8_t *)&t154 + 48), t152);
                        gm_tu78tssgij60g t155;
                        memset(&t155, 0, sizeof t155);
                        GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t155 + 8), t151);
                        gm_tfqmtuprvunod t156;
                        GM_ST(uint8_t, (uint8_t *)&t156 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t156 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t156 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t156 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t156 + 16), t154);
                        gm_b16_8 t157 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t158;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t158 + 0), t155);
                        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 40), t157);
                        GM_ST(uint8_t, (uint8_t *)&gm_l33 + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l33 + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l33 + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l33), t158);
                        ((uint8_t *)&gm_l33)[56] = 1;
                    }
                    goto gm_lb8;
                }
gm_lb9:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l33 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb8:;
            memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l33), 64);
            goto gm_lb1;
        }
gm_lb7:;
        {
            memset(&gm_l27, 0, sizeof gm_l27);
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 659, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l27), 64);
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
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4) {
    struct gm_fr_index_place_3gfu5dn F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    void * gm_l3; /* index */
    uint8_t gm_l4; /* checked */
    void * gm_l5; /* s */
    uint64_t gm_l6; /* esz */
    gm_t88rcucg1b7uk gm_l7; /* usize_ty */
    uint64_t gm_l8; /* len */
    gm_tnnjeerolos0a gm_l9; /* kind */
    uint8_t gm_l12; /* is_const */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    uint32_t gm_l18; /* t */
    gm_t88rcucg1b7uk gm_l21; /* pointee */
    uint64_t gm_l22; /* len */
    gm_tnnjeerolos0a gm_l23; /* kind */
    GM_STACK_CHECK(&F, 2947u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l26;
    gm_tfonjjajjj3jq gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    gm_tfonjjajjj3jq gm_l29;
    uint8_t gm_l30;
    gm_tfonjjajjj3jq gm_l31;
    gm_tfonjjajjj3jq gm_l32;
    gm_tfonjjajjj3jq gm_l33;
    gm_tlehlk3mrhb8h gm_l34;
    uint8_t gm_l35;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l5 = t13;
    {
        void * t14 = gm_l5;
        void * t15 = gm_l1;
        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t15));
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t14, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l26));
    gm_l6 = t17;
    void * t18 = gm_l5;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t20;
    {
        void * t21 = gm_l5;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l2;
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l28, t22, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)11ULL));
            if (!t26) {
                goto gm_lb2;
            }
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
            gm_l8 = t27;
            gm_tnnjeerolos0a t28 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l28) + 8) + 12));
            gm_l9 = t28;
            {
                void * t29 = gm_l0;
                void * t30 = gm_l2;
                gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l29, (void *)NULL, cx, NULL, t29, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l29))[56] != 0);
            if (t31) {
                memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l29), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t32 = gm_l0;
                void * t33 = gm_l3;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, t32, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t34 = gm_l4;
            if (t34) {
                gm_l30 = ((uint8_t)1);
            } else {
                void * t35 = gm_l0;
                gm_tnnjeerolos0a t36 = gm_l9;
                uint8_t t37 = gm_f_tag_unproven_qhdf1hb(t35, t36);
                gm_l30 = t37;
            }
            uint8_t t38 = gm_l30;
            if (t38) {
                void * t39 = gm_l0;
                gm_t88rcucg1b7uk t40 = gm_l7;
                uint64_t t41 = gm_l8;
                gm_tfbnciphf3261 t42;
                GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42 + 0), t40);
                GM_ST(uint64_t, ((uint8_t *)&t42 + 8), t41);
                void * t43 = gm_l1;
                gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 72));
                gm_t7b7esi3n9r90 t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t45 + 16), t42);
                gm_b0_1 t46 = gm_f_check_bounds_6f9s0q1_sso7d0d((void *)NULL, cx, NULL, t39, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l11)), &t45, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                uint64_t t47 = gm_l6;
                gm_t7b7esi3n9r90 t48 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l11));
                gm_t592joge1j4uv t49;
                GM_ST(uint64_t, (uint8_t *)&t49 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t49 + 0), t48);
                GM_ST(uint64_t, ((uint8_t *)&t49 + 48), t47);
                gm_tfqmtuprvunod t50;
                GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t50 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)1ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t50 + 16), t49);
                gm_tlg23kb3oj23s t51;
                gm_f_project_6hpd48e_sso7d0d((void *)&t51, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l10)), &t50);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l27 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l27 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l27 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l27), t51);
                ((uint8_t *)&gm_l27)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)10ULL));
            if (!t53) {
                goto gm_lb3;
            }
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 8));
            gm_l12 = t54;
            gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l28) + 8) + 4));
            gm_l13 = t55;
            {
                void * t56 = gm_l0;
                void * t57 = gm_l2;
                gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t58 = (uint8_t)((((uint8_t *)&gm_l31))[56] != 0);
            if (t58) {
                memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l31), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t59 = gm_l0;
                gm_tb31k5l794t7p t60;
                GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 0), ((uint32_t)0ULL));
                GM_ST(uint64_t, ((uint8_t *)&t60 + 8), ((uint64_t)0ULL));
                gm_tfqmtuprvunod t61;
                memset(&t61, 0, sizeof t61);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t61 + 16), t60);
                gm_tlg23kb3oj23s t62;
                gm_f_project_6hpd48e_sso7d0d((void *)&t62, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l14)), &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t63 = gm_l5;
                void * t64 = (void *)(((uint8_t *)t63) + 8);
                uint8_t t65 = gm_l12;
                gm_t88rcucg1b7uk t66 = gm_l13;
                gm_tbngattl1fo51 t67;
                GM_ST(uint8_t, (uint8_t *)&t67 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t67 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t67 + 0), t65);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t67 + 4), t66);
                gm_tlehlk3mrhb8h t68;
                memset(&t68, 0, sizeof t68);
                GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)9ULL));
                GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t68 + 8), t67);
                gm_t88rcucg1b7uk t69 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t64, &t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t70 = gm_l1;
                gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 72));
                gm_f_load_go4fgkp_sso7d0d((void *)&F.l15, (void *)NULL, cx, NULL, t59, &t62, t69, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t72 = gm_l0;
                void * t73 = gm_l0;
                gm_tlg23kb3oj23s t74 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l14));
                uint64_t t75 = gm_f_ptr_size_lig81gu_sso7d0d((void *)NULL, cx, NULL, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tb31k5l794t7p t76;
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t76 + 0), ((uint32_t)1ULL));
                GM_ST(uint64_t, ((uint8_t *)&t76 + 8), t75);
                gm_tfqmtuprvunod t77;
                memset(&t77, 0, sizeof t77);
                GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t77 + 16), t76);
                gm_tlg23kb3oj23s t78;
                gm_f_project_6hpd48e_sso7d0d((void *)&t78, (void *)NULL, cx, NULL, &t74, &t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t79 = gm_l7;
                void * t80 = gm_l1;
                gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t80) + 72));
                gm_f_load_go4fgkp_sso7d0d((void *)&F.l16, (void *)NULL, cx, NULL, t72, &t78, t79, t81);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t82 = gm_l0;
                void * t83 = gm_l3;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l17, (void *)NULL, cx, NULL, t82, t83);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t84 = gm_l4;
            if (t84) {
                void * t85 = gm_l0;
                void * t86 = gm_l1;
                gm_tl874t2atnlh3 t87 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t86) + 72));
                gm_b0_1 t88 = gm_f_check_bounds_6f9s0q1_sso7d0d((void *)NULL, cx, NULL, t85, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l17)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)), t87);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)0ULL));
                    if (!t90) {
                        goto gm_lb5;
                    }
                    uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)&F.l15) + 16));
                    gm_l18 = t91;
                    {
                        uint32_t t92 = gm_l18;
                        uint64_t t93 = gm_l6;
                        gm_t7b7esi3n9r90 t94 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l17));
                        gm_t592joge1j4uv t95;
                        GM_ST(uint64_t, (uint8_t *)&t95 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t95 + 0), t94);
                        GM_ST(uint64_t, ((uint8_t *)&t95 + 48), t93);
                        gm_tu78tssgij60g t96;
                        memset(&t96, 0, sizeof t96);
                        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t96 + 8), t92);
                        gm_tfqmtuprvunod t97;
                        GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t97 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t97 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t97 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t97 + 16), t95);
                        gm_b16_8 t98 = gm_f_one_n667r26_sso7d0d((void *)NULL, cx, NULL, &t97);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t99;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t99 + 0), t96);
                        GM_ST(gm_b16_8, ((uint8_t *)&t99 + 40), t98);
                        GM_ST(uint8_t, (uint8_t *)&gm_l32 + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l32 + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l32 + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l32), t99);
                        ((uint8_t *)&gm_l32)[56] = 1;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l32 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l32), 64);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)9ULL));
            if (!t101) {
                goto gm_lb6;
            }
            {
                void * t102 = gm_l0;
                void * t103 = gm_l2;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l19, (void *)NULL, cx, NULL, t102, t103);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t104 = gm_l0;
                void * t105 = gm_l3;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l20, (void *)NULL, cx, NULL, t104, t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t106 = gm_l0;
                void * t107 = gm_l2;
                gm_t88rcucg1b7uk t108 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t107));
                void * t109 = gm_l2;
                gm_tl874t2atnlh3 t110 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t109) + 72));
                uint32_t t111 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t106, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19)), t108, t110);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t112 = gm_l6;
                gm_t7b7esi3n9r90 t113 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l20));
                gm_t592joge1j4uv t114;
                GM_ST(uint64_t, (uint8_t *)&t114 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t114 + 0), t113);
                GM_ST(uint64_t, ((uint8_t *)&t114 + 48), t112);
                gm_tu78tssgij60g t115;
                memset(&t115, 0, sizeof t115);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t115 + 8), t111);
                gm_tfqmtuprvunod t116;
                GM_ST(uint8_t, (uint8_t *)&t116 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t116 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t116 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t116 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t116 + 16), t114);
                gm_b16_8 t117 = gm_f_one_n667r26_sso7d0d((void *)NULL, cx, NULL, &t116);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlg23kb3oj23s t118;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t118 + 0), t115);
                GM_ST(gm_b16_8, ((uint8_t *)&t118 + 40), t117);
                GM_ST(uint8_t, (uint8_t *)&gm_l27 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l27 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l27 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l27), t118);
                ((uint8_t *)&gm_l27)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)8ULL));
            if (!t120) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l28) + 8) + 4));
            gm_l21 = t121;
            {
                {
                    {
                        void * t122 = gm_l5;
                        void * t123 = (void *)(((uint8_t *)t122) + 8);
                        gm_t88rcucg1b7uk t124 = gm_l21;
                        gm_f_kind_jcnt4hm((void *)&gm_l34, t123, GM_CONV(gm_csguankko4lmhd, t124));
                    }
                    uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                    uint8_t t126 = (uint8_t)(t125 == ((uint8_t)11ULL));
                    if (!t126) {
                        goto gm_lb9;
                    }
                    uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    gm_l22 = t127;
                    gm_tnnjeerolos0a t128 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l34) + 8) + 12));
                    gm_l23 = t128;
                    {
                        void * t129 = gm_l0;
                        void * t130 = gm_l2;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l24, (void *)NULL, cx, NULL, t129, t130);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t131 = gm_l0;
                        void * t132 = gm_l3;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l25, (void *)NULL, cx, NULL, t131, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t133 = gm_l4;
                    if (t133) {
                        gm_l35 = ((uint8_t)1);
                    } else {
                        void * t134 = gm_l0;
                        gm_tnnjeerolos0a t135 = gm_l23;
                        uint8_t t136 = gm_f_tag_unproven_qhdf1hb(t134, t135);
                        gm_l35 = t136;
                    }
                    uint8_t t137 = gm_l35;
                    if (t137) {
                        void * t138 = gm_l0;
                        gm_t88rcucg1b7uk t139 = gm_l7;
                        uint64_t t140 = gm_l22;
                        gm_tfbnciphf3261 t141;
                        GM_ST(uint32_t, (uint8_t *)&t141 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t141 + 0), t139);
                        GM_ST(uint64_t, ((uint8_t *)&t141 + 8), t140);
                        void * t142 = gm_l1;
                        gm_tl874t2atnlh3 t143 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t142) + 72));
                        gm_t7b7esi3n9r90 t144;
                        GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t144 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t144 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t144 + 16), t141);
                        gm_b0_1 t145 = gm_f_check_bounds_6f9s0q1_sso7d0d((void *)NULL, cx, NULL, t138, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l25)), &t144, t143);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t146 = gm_l0;
                        void * t147 = gm_l2;
                        gm_t88rcucg1b7uk t148 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t147));
                        void * t149 = gm_l2;
                        gm_tl874t2atnlh3 t150 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t149) + 72));
                        uint32_t t151 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t146, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l24)), t148, t150);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t152 = gm_l6;
                        gm_t7b7esi3n9r90 t153 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l25));
                        gm_t592joge1j4uv t154;
                        GM_ST(uint64_t, (uint8_t *)&t154 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t154 + 0), t153);
                        GM_ST(uint64_t, ((uint8_t *)&t154 + 48), t152);
                        gm_tu78tssgij60g t155;
                        memset(&t155, 0, sizeof t155);
                        GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t155 + 8), t151);
                        gm_tfqmtuprvunod t156;
                        GM_ST(uint8_t, (uint8_t *)&t156 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t156 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t156 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t156 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t156 + 16), t154);
                        gm_b16_8 t157 = gm_f_one_n667r26_sso7d0d((void *)NULL, cx, NULL, &t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t158;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t158 + 0), t155);
                        GM_ST(gm_b16_8, ((uint8_t *)&t158 + 40), t157);
                        GM_ST(uint8_t, (uint8_t *)&gm_l33 + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l33 + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l33 + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l33), t158);
                        ((uint8_t *)&gm_l33)[56] = 1;
                    }
                    goto gm_lb8;
                }
gm_lb9:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l33 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb8:;
            memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l33), 64);
            goto gm_lb1;
        }
gm_lb7:;
        {
            memset(&gm_l27, 0, sizeof gm_l27);
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 659, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l27), 64);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_bits_pbijkuf(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_bits_pbijkuf F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    {
        {
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, ((uint8_t *)t9));
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            gm_t88rcucg1b7uk t12 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l5, t11, GM_CONV(gm_csguankko4lmhd, t12));
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)17ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t15;
            {
                {
                    void * t16 = gm_l0;
                    void * t17 = GM_LD(void *, ((uint8_t *)t16));
                    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 1184));
                    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 1184) + 8));
                    uint32_t t20 = gm_l2;
                    if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srccujoh2vgr9aq, 650, 20);
                    uint8_t t21 = GM_LD(uint8_t, (((((uint8_t *)t18) + (uintptr_t)t20 * 208) + 24) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l3), (((((uint8_t *)t18) + (uintptr_t)t20 * 208) + 24) + 8), 48);
                    {
                        {
                            uint8_t t23 = (uint8_t)(((((uint8_t *)&F.l3) + 40))[4] != 0);
                            if (t23) {
                                goto gm_lb6;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l7 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 651, 5);
                    }
gm_lb5:;
                    uint8_t t24 = gm_l7;
                    gm_l6 = t24;
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
                gm_l6 = ((uint8_t)0);
            }
gm_lb3:;
            uint8_t t25 = gm_l6;
            gm_l4 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l4 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t26 = gm_l4;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_place_expr_6llket3(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_place_expr_6llket3 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    void * gm_l3; /* base */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_tlehlk3mrhb8h gm_l7;
    void * t16 = gm_l1;
    {
        {
            {
                {
                    uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)15ULL));
                    if (!t18) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)16ULL));
                    if (!t20) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)17ULL));
                    if (!t22) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)18ULL));
                    if (!t24) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)14ULL));
                    if (!t26) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)19ULL));
            if (!t28) {
                goto gm_lb9;
            }
            void * t29 = GM_LD(void *, ((((uint8_t *)t16) + 8) + 8));
            gm_l2 = t29;
            void * t30 = gm_l0;
            void * t31 = gm_l2;
            uint8_t t32 = gm_f_is_place_expr_6llket3(t30, t31);
            gm_l4 = t32;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)20ULL));
            if (!t34) {
                goto gm_lb10;
            }
            void * t35 = GM_LD(void *, ((((uint8_t *)t16) + 8) + 8));
            gm_l3 = t35;
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 8);
            void * t38 = gm_l3;
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t38));
            gm_f_kind_jcnt4hm((void *)&gm_l7, t37, GM_CONV(gm_csguankko4lmhd, t39));
            {
                {
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)11ULL));
                    if (!t41) {
                        goto gm_lb12;
                    }
                    gm_l6 = ((uint8_t)1);
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb11;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 637, 30);
            }
gm_lb11:;
            uint8_t t42 = gm_l6;
            if (t42) {
                void * t43 = gm_l0;
                void * t44 = gm_l3;
                uint8_t t45 = gm_f_is_place_expr_6llket3(t43, t44);
                gm_l5 = t45;
            } else {
                gm_l5 = ((uint8_t)1);
            }
            uint8_t t46 = gm_l5;
            gm_l4 = t46;
            goto gm_lb1;
        }
gm_lb10:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 634, 58);
    }
gm_lb1:;
    uint8_t t47 = gm_l4;
    F.ret = t47;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_label_3373lil(void * a0);
inline __attribute__((aligned(4))) void gm_f_load_go4fgkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_load_go4fgkp F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* d */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    uint32_t t4 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l4;
        gm_tlg23kb3oj23s t7 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
        gm_tlpcrb3vu6o2d t8;
        GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t8 + 0), t6);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t8 + 8), t7);
        gm_tl874t2atnlh3 t9 = gm_l3;
        gm_t9i5p4vfocfbn t10;
        memset(&t10, 0, sizeof t10);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t10 + 16), t8);
        gm_b0_1 t11 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t5, &t10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t12 = gm_l4;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t12);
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
inline __attribute__((aligned(4))) void gm_f_load_go4fgkp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_load_go4fgkp F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* d */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    uint32_t t4 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l4;
        gm_tlg23kb3oj23s t7 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
        gm_tlpcrb3vu6o2d t8;
        GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t8 + 0), t6);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t8 + 8), t7);
        gm_tl874t2atnlh3 t9 = gm_l3;
        gm_t9i5p4vfocfbn t10;
        memset(&t10, 0, sizeof t10);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t10 + 16), t8);
        gm_b0_1 t11 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t5, &t10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t12 = gm_l4;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t12);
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
extern __attribute__((aligned(4))) void gm_f_local_place_qnf3mb2(void *gm_out, uint32_t a0);
__attribute__((aligned(4))) gm_tlg23kb3oj23s gm_f_local_place_qnf3mb2_c(uint32_t a0) { gm_tlg23kb3oj23s gm_r; gm_f_local_place_qnf3mb2(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_logic_9o6bp90(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4) {
    struct gm_fr_logic_9o6bp90 F;
    void * gm_l3; /* l */
    gm_b16_8 gm_l7; /* rest */
    gm_b16_8 gm_l8; /* decided */
    GM_STACK_CHECK(&F, 1069u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t2 = F.l0;
    void * t3 = F.l1;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t3));
    uint32_t t5 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t5;
    {
        void * t6 = F.l0;
        void * t7 = gm_l3;
        gm_f_expr_tp86bm9((void *)&F.l6, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = F.l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_cr10fsl, (void *)&F.h, cx});
    gm_b16_8 t10 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t10;
    void * t11 = F.l0;
    gm_closure t12 = ((gm_closure){(void *)gm_f_fn_qp0voj9, (void *)&F.h, cx});
    gm_b16_8 t13 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t13;
    uint8_t t14 = F.l2;
    if (t14) {
        void * t15 = F.l0;
        gm_b16_8 t16 = gm_l7;
        gm_b16_8 t17 = gm_l8;
        gm_t7b7esi3n9r90 t18 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t19;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t19 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 64), t17);
        void * t20 = F.l1;
        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
        gm_t9i5p4vfocfbn t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t22 + 16), t19);
        gm_b0_1 t23 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t15, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t24 = F.l0;
        gm_b16_8 t25 = gm_l8;
        gm_b16_8 t26 = gm_l7;
        gm_t7b7esi3n9r90 t27 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t28;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t28 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 48), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 64), t26);
        void * t29 = F.l1;
        gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 72));
        gm_t9i5p4vfocfbn t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t31 + 16), t28);
        gm_b0_1 t32 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t24, &t31, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t33 = F.l0;
        uint32_t t34 = F.l5;
        gm_tlg23kb3oj23s t35;
        gm_f_local_place_qnf3mb2((void *)&t35, t34);
        void * t36 = F.l1;
        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t36));
        void * t38 = F.l1;
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t33, &t35, t37, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_logic_9o6bp90_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4) {
    struct gm_fr_logic_9o6bp90 F;
    void * gm_l3; /* l */
    gm_b16_8 gm_l7; /* rest */
    gm_b16_8 gm_l8; /* decided */
    GM_STACK_CHECK(&F, 1069u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t2 = F.l0;
    void * t3 = F.l1;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t3));
    uint32_t t5 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t5;
    {
        void * t6 = F.l0;
        void * t7 = gm_l3;
        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = F.l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_cr10fsl, (void *)&F.h, cx});
    gm_b16_8 t10 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t10;
    void * t11 = F.l0;
    gm_closure t12 = ((gm_closure){(void *)gm_f_fn_qp0voj9, (void *)&F.h, cx});
    gm_b16_8 t13 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t13;
    uint8_t t14 = F.l2;
    if (t14) {
        void * t15 = F.l0;
        gm_b16_8 t16 = gm_l7;
        gm_b16_8 t17 = gm_l8;
        gm_t7b7esi3n9r90 t18 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t19;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t19 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 64), t17);
        void * t20 = F.l1;
        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
        gm_t9i5p4vfocfbn t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t22 + 16), t19);
        gm_b0_1 t23 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t15, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t24 = F.l0;
        gm_b16_8 t25 = gm_l8;
        gm_b16_8 t26 = gm_l7;
        gm_t7b7esi3n9r90 t27 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t28;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t28 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 48), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 64), t26);
        void * t29 = F.l1;
        gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 72));
        gm_t9i5p4vfocfbn t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t31 + 16), t28);
        gm_b0_1 t32 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t24, &t31, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t33 = F.l0;
        uint32_t t34 = F.l5;
        gm_tlg23kb3oj23s t35;
        gm_f_local_place_qnf3mb2((void *)&t35, t34);
        void * t36 = F.l1;
        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t36));
        void * t38 = F.l1;
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t33, &t35, t37, t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lower_rh7s5j6 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* s */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_tbccvikg6b96e gm_l9; /* lay */
    gm_t88rcucg1b7uk gm_l10; /* ret */
    void * gm_l11; /* b */
    GM_STACK_CHECK(&F, 1646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tv6kfc58ckdtk gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    gm_l2 = t15;
    {
        void * t16 = gm_l2;
        uint32_t t17 = gm_l1;
        gm_f_def_of_m512sbu((void *)&F.l3, t16, t17);
    }
    {
        void * t18 = gm_l2;
        uint32_t t19 = gm_l1;
        gm_trqfvmjtt4sij t20;
        gm_f_list_a3ut5mo((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t21;
        gm_f_list_nof7vfj((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t22;
        gm_f_list_0ngbo25((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t23;
        gm_f_list_gaq8h4q((void *)&t23, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t24;
        gm_f_list_rb5mlsd((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5lf9i3n1r3co t25;
        memset(&t25, 0, sizeof t25);
        gm_tl905bk085r8i t26;
        GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 140, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 188, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 236, 0);
        GM_ST(uint8_t, (uint8_t *)&t26 + 265, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 266, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 268, 0);
        GM_ST(void *, ((uint8_t *)&t26 + 0), t18);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 8), t19);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 16), t20);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 56), t21);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 96), t22);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 136), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 144), t23);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 184), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 192), t24);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 232), ((uint32_t)0ULL));
        GM_ST(gm_t5lf9i3n1r3co, ((uint8_t *)&t26 + 240), t25);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 264), ((uint8_t)0));
        F.l4 = t26;
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
    gm_l5 = t28;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l6;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t32 = gm_l6;
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t35 = gm_l6;
                    gm_tmb01slovb6mb t36 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t33) + (uintptr_t)t35 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t32);
                    GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l14 + 8), t36);
                }
                {
                    {
                        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l7 = t37;
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l14) + 8), 40);
                        }
                        {
                            void * t38 = gm_l2;
                            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            gm_f_layout_a5ovnrm((void *)&gm_l9, (void *)NULL, cx, NULL, t38, t39);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t40 = (void *)(((uint8_t *)&F.l4) + 16);
                            gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                            uint64_t t46 = gm_l7;
                            if (!((uint64_t)(t46) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 32, 101);
                            uint32_t t47 = (uint32_t)t46;
                            gm_tf5srh4mp4b3i t48 = gm_f_index_of_41b084m(t45, t47);
                            gm_l16 = t48;
                            {
                                {
                                    uint8_t t49 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                                    if (t49) {
                                        goto gm_lb7;
                                    }
                                    gm_l15 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l15 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 32, 81);
                            }
gm_lb6:;
                            uint8_t t50 = gm_l15;
                            gm_t0o0svomecjg6 t51;
                            GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t51 + 28, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t51 + 0), t41);
                            GM_ST(uint64_t, ((uint8_t *)&t51 + 8), t42);
                            GM_ST(uint64_t, ((uint8_t *)&t51 + 16), t43);
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 24), t50);
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 25), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 26), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 27), ((uint8_t)0));
                            gm_b0_1 t52 = gm_f_push_u8i76or((void *)NULL, cx, NULL, t40, &t51);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 30, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l6;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t54;
        }
    }
gm_lb1:;
    void * t55 = gm_l0;
    uint32_t t56 = gm_l1;
    uint32_t t57 = gm_l1;
    gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
    gm_f_mark_captured_lpp77bm(t55, t56, ((uint32_t)1ULL), t57, t58);
    void * t59 = gm_l2;
    void * t60 = GM_LD(void *, (((uint8_t *)t59) + 440));
    uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 440) + 8));
    uint32_t t62 = gm_l1;
    if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srccujoh2vgr9aq, 35, 12);
    gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t60) + (uintptr_t)t62 * 200) + 56));
    gm_l10 = t63;
    {
        {
            uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l3) + 40)) != 0);
            if (!t64) {
                goto gm_lb10;
            }
            void * t65 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
            gm_l11 = t65;
            void * t66 = (void *)((uint8_t *)&F.l4);
            void * t67 = gm_l11;
            gm_f_expr_tp86bm9((void *)&F.l12, (void *)NULL, cx, NULL, t66, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t68 = (void *)((uint8_t *)&F.l4);
            void * t69 = gm_l11;
            uint8_t t70 = gm_f_diverges_p3okmol(t68, t69);
            uint8_t t71 = (uint8_t)!t70;
            if (t71) {
                void * t72 = (void *)((uint8_t *)&F.l4);
                gm_t7b7esi3n9r90 t73 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l12));
                gm_tf8kfhcnval78 t74;
                GM_ST(uint8_t, (uint8_t *)&t74 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t74 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&t74 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&t74 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t74), t73);
                ((uint8_t *)&t74)[48] = 1;
                void * t75 = gm_l11;
                gm_tl874t2atnlh3 t76 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t75) + 72));
                gm_t9i5p4vfocfbn t77;
                memset(&t77, 0, sizeof t77);
                GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)32ULL));
                GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t77 + 16), t74);
                gm_b0_1 t78 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t72, &t77, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    {
        uint32_t t79 = gm_l1;
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
        gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 56));
        gm_t88rcucg1b7uk t82 = gm_l10;
        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 96));
        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 136));
        gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 144));
        uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 184));
        uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 232));
        gm_tnqqhluv9c9pn t88;
        GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t88 + 44, 0);
        GM_ST(uint32_t, (uint8_t *)&t88 + 68, 0);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 0), t79);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 8), t80);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 24), t81);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t88 + 40), t82);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 48), t83);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 64), t84);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 72), t85);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 88), t86);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 92), t87);
        F.l13 = t88;
    }
    {
        {
            uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 232));
            uint8_t t90 = (t89 > ((uint32_t)0ULL));
            if (!t90) {
                goto gm_lb12;
            }
            void * t91 = gm_l2;
            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)t91) + 2484));
            uint8_t t93 = (uint8_t)!t92;
            if (!t93) {
                goto gm_lb12;
            }
            void * t94 = gm_l2;
            void * t95 = (void *)((uint8_t *)&F.l13);
            uint32_t t96 = gm_f_elide_checks_s9bgk65((void *)NULL, cx, NULL, t94, t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    {
        memmove(gm_out, ((uint8_t *)&F.l13), 96);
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
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lower_rh7s5j6 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* s */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_tbccvikg6b96e gm_l9; /* lay */
    gm_t88rcucg1b7uk gm_l10; /* ret */
    void * gm_l11; /* b */
    GM_STACK_CHECK(&F, 1646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tv6kfc58ckdtk gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    gm_l2 = t15;
    {
        void * t16 = gm_l2;
        uint32_t t17 = gm_l1;
        gm_f_def_of_m512sbu((void *)&F.l3, t16, t17);
    }
    {
        void * t18 = gm_l2;
        uint32_t t19 = gm_l1;
        gm_trqfvmjtt4sij t20;
        gm_f_list_a3ut5mo_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t21;
        gm_f_list_nof7vfj_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t22;
        gm_f_list_0ngbo25_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t23;
        gm_f_list_gaq8h4q_sso7d0d((void *)&t23, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t24;
        gm_f_list_rb5mlsd_sso7d0d((void *)&t24, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5lf9i3n1r3co t25;
        memset(&t25, 0, sizeof t25);
        gm_tl905bk085r8i t26;
        GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 140, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 188, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 236, 0);
        GM_ST(uint8_t, (uint8_t *)&t26 + 265, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 266, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 268, 0);
        GM_ST(void *, ((uint8_t *)&t26 + 0), t18);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 8), t19);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 16), t20);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 56), t21);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 96), t22);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 136), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 144), t23);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 184), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t26 + 192), t24);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 232), ((uint32_t)0ULL));
        GM_ST(gm_t5lf9i3n1r3co, ((uint8_t *)&t26 + 240), t25);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 264), ((uint8_t)0));
        F.l4 = t26;
    }
    gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
    gm_l5 = t28;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l6;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t32 = gm_l6;
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t35 = gm_l6;
                    gm_tmb01slovb6mb t36 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t33) + (uintptr_t)t35 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t32);
                    GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l14 + 8), t36);
                }
                {
                    {
                        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l7 = t37;
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l14) + 8), 40);
                        }
                        {
                            void * t38 = gm_l2;
                            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t38, t39);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t40 = (void *)(((uint8_t *)&F.l4) + 16);
                            gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                            gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                            uint64_t t46 = gm_l7;
                            if (!((uint64_t)(t46) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 32, 101);
                            uint32_t t47 = (uint32_t)t46;
                            gm_tf5srh4mp4b3i t48 = gm_f_index_of_41b084m(t45, t47);
                            gm_l16 = t48;
                            {
                                {
                                    uint8_t t49 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                                    if (t49) {
                                        goto gm_lb7;
                                    }
                                    gm_l15 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l15 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 32, 81);
                            }
gm_lb6:;
                            uint8_t t50 = gm_l15;
                            gm_t0o0svomecjg6 t51;
                            GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t51 + 28, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t51 + 0), t41);
                            GM_ST(uint64_t, ((uint8_t *)&t51 + 8), t42);
                            GM_ST(uint64_t, ((uint8_t *)&t51 + 16), t43);
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 24), t50);
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 25), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 26), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t51 + 27), ((uint8_t)0));
                            gm_b0_1 t52 = gm_f_push_u8i76or_sso7d0d((void *)NULL, cx, NULL, t40, &t51);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 30, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l6;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t54;
        }
    }
gm_lb1:;
    void * t55 = gm_l0;
    uint32_t t56 = gm_l1;
    uint32_t t57 = gm_l1;
    gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
    gm_f_mark_captured_lpp77bm(t55, t56, ((uint32_t)1ULL), t57, t58);
    void * t59 = gm_l2;
    void * t60 = GM_LD(void *, (((uint8_t *)t59) + 440));
    uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t59) + 440) + 8));
    uint32_t t62 = gm_l1;
    if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srccujoh2vgr9aq, 35, 12);
    gm_t88rcucg1b7uk t63 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t60) + (uintptr_t)t62 * 200) + 56));
    gm_l10 = t63;
    {
        {
            uint8_t t64 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l3) + 40)) != 0);
            if (!t64) {
                goto gm_lb10;
            }
            void * t65 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
            gm_l11 = t65;
            void * t66 = (void *)((uint8_t *)&F.l4);
            void * t67 = gm_l11;
            gm_f_expr_tp86bm9_sso7d0d((void *)&F.l12, (void *)NULL, cx, NULL, t66, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t68 = (void *)((uint8_t *)&F.l4);
            void * t69 = gm_l11;
            uint8_t t70 = gm_f_diverges_p3okmol(t68, t69);
            uint8_t t71 = (uint8_t)!t70;
            if (t71) {
                void * t72 = (void *)((uint8_t *)&F.l4);
                gm_t7b7esi3n9r90 t73 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l12));
                gm_tf8kfhcnval78 t74;
                GM_ST(uint8_t, (uint8_t *)&t74 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t74 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&t74 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&t74 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t74), t73);
                ((uint8_t *)&t74)[48] = 1;
                void * t75 = gm_l11;
                gm_tl874t2atnlh3 t76 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t75) + 72));
                gm_t9i5p4vfocfbn t77;
                memset(&t77, 0, sizeof t77);
                GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)32ULL));
                GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t77 + 16), t74);
                gm_b0_1 t78 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t72, &t77, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    {
        uint32_t t79 = gm_l1;
        gm_b16_8 t80 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
        gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 56));
        gm_t88rcucg1b7uk t82 = gm_l10;
        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 96));
        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 136));
        gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 144));
        uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 184));
        uint32_t t87 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 232));
        gm_tnqqhluv9c9pn t88;
        GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t88 + 44, 0);
        GM_ST(uint32_t, (uint8_t *)&t88 + 68, 0);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 0), t79);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 8), t80);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 24), t81);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t88 + 40), t82);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 48), t83);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 64), t84);
        GM_ST(gm_b16_8, ((uint8_t *)&t88 + 72), t85);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 88), t86);
        GM_ST(uint32_t, ((uint8_t *)&t88 + 92), t87);
        F.l13 = t88;
    }
    {
        {
            uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 232));
            uint8_t t90 = (t89 > ((uint32_t)0ULL));
            if (!t90) {
                goto gm_lb12;
            }
            void * t91 = gm_l2;
            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)t91) + 2484));
            uint8_t t93 = (uint8_t)!t92;
            if (!t93) {
                goto gm_lb12;
            }
            void * t94 = gm_l2;
            void * t95 = (void *)((uint8_t *)&F.l13);
            uint32_t t96 = gm_f_elide_checks_s9bgk65_sso7d0d((void *)NULL, cx, NULL, t94, t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb11;
        }
gm_lb12:;
    }
gm_lb11:;
    {
        memmove(gm_out, ((uint8_t *)&F.l13), 96);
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
inline __attribute__((aligned(4))) void gm_f_mark_addressed_t8qojin(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_addressed_t8qojin F;
    void * gm_l0; /* lw */
    void * gm_l1; /* p */
    uint32_t gm_l2; /* l */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 329u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t9 = gm_l1;
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)t9) + 8));
            gm_l2 = t12;
            void * t13 = gm_l1;
            gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 40));
            gm_l3 = t14;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t15 = gm_l4;
                    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t17 = (t15 < t16);
                    if (!t17) {
                        goto gm_lb3;
                    }
                    {
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t20 = gm_l4;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l5), (((uint8_t *)t18) + (uintptr_t)t20 * 80), 80);
                                }
                                {
                                    gm_tfqmtuprvunod t21 = GM_LD(gm_tfqmtuprvunod, ((uint8_t *)&F.l5));
                                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&t21) + 0));
                                    uint8_t t23 = (uint8_t)((t22 == ((uint8_t)3ULL)));
                                    gm_tfqmtuprvunod t24;
                                    memset(&t24, 0, sizeof t24);
                                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)3ULL));
                                    if (t23) {
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 711, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t25 = gm_l4;
                    uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t26;
                }
            }
gm_lb3:;
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 16));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 16) + 8));
            uint32_t t30 = gm_l2;
            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srccujoh2vgr9aq, 714, 5);
            GM_ST(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 32) + 25), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_mark_captured_lpp77bm(void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_b16_8 a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_captured_lpp77bm F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    uint32_t gm_l3; /* outer */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* g */
    void * gm_l8; /* b */
    GM_STACK_CHECK(&F, 274u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint32_t t12 = gm_l3;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srccujoh2vgr9aq, 727, 14);
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t10) + (uintptr_t)t12 * 40));
    gm_l5 = t13;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l6;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t20 = gm_l6;
                {
                    {
                        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                        gm_l7 = t21;
                        {
                            {
                                void * t22 = gm_l0;
                                void * t23 = GM_LD(void *, ((uint8_t *)t22));
                                void * t24 = GM_LD(void *, (((uint8_t *)t23) + 480));
                                uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 480) + 8));
                                uint32_t t26 = gm_l7;
                                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srccujoh2vgr9aq, 728, 17);
                                uint8_t t27 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t24) + (uintptr_t)t26 * 64) + 40)) != 0);
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                void * t28 = GM_LD(void *, ((((uint8_t *)t24) + (uintptr_t)t26 * 64) + 40));
                                gm_l8 = t28;
                                void * t29 = gm_l8;
                                gm_closure t30 = ((gm_closure){(void *)gm_f_fn_ilvs9k8, (void *)&F.h, cx});
                                gm_f_visit_terhk74(t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_ll14;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t31 = gm_l0;
                        uint32_t t32 = gm_l1;
                        uint32_t t33 = F.l2;
                        uint32_t r34; bool o35 = __builtin_add_overflow(t33, ((uint32_t)1ULL), &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 735, 30);
                        uint32_t t36 = r34;
                        uint32_t t37 = gm_l7;
                        gm_b16_8 t38 = F.l4;
                        gm_f_mark_captured_lpp77bm(t31, t32, t36, t37, t38);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 727, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l6;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t40;
        }
    }
    goto gm_ls41;
gm_ll14:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls41:;
gm_lb1:;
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
extern __attribute__((aligned(4))) void gm_f_mark_root_b973vvi(void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_operand_place_cdle4ls(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_operand_place_cdle4ls F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 635u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = gm_l1;
            uint8_t t7 = gm_f_is_place_expr_6llket3(t5, t6);
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l1;
            uint8_t t10 = gm_f_bits_field_cdqu5on(t8, t9);
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            void * t13 = gm_l1;
            gm_f_place_oohr45n((void *)&(*(gm_tfonjjajjj3jq *)gm_out), (void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t14 = gm_l0;
        void * t15 = gm_l1;
        gm_f_expr_tp86bm9((void *)&F.l2, (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    uint32_t t19 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t19;
    {
        void * t20 = gm_l0;
        uint32_t t21 = gm_l3;
        gm_tlg23kb3oj23s t22;
        gm_f_local_place_qnf3mb2((void *)&t22, t21);
        gm_t7b7esi3n9r90 t23 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_t6fp3q71vjrmk t24;
        GM_ST(uint64_t, (uint8_t *)&t24 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t24 + 0), t22);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t24 + 64), t23);
        void * t25 = gm_l1;
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
        gm_t9i5p4vfocfbn t27;
        memset(&t27, 0, sizeof t27);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t27 + 16), t24);
        gm_b0_1 t28 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t20, &t27, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t29 = gm_l3;
        gm_tlg23kb3oj23s t30;
        gm_f_local_place_qnf3mb2((void *)&t30, t29);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t30);
        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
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
inline __attribute__((aligned(4))) void gm_f_operand_place_cdle4ls_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_operand_place_cdle4ls F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 635u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = gm_l1;
            uint8_t t7 = gm_f_is_place_expr_6llket3(t5, t6);
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l1;
            uint8_t t10 = gm_f_bits_field_cdqu5on(t8, t9);
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            void * t13 = gm_l1;
            gm_f_place_oohr45n_sso7d0d((void *)&(*(gm_tfonjjajjj3jq *)gm_out), (void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t14 = gm_l0;
        void * t15 = gm_l1;
        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    uint32_t t19 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t19;
    {
        void * t20 = gm_l0;
        uint32_t t21 = gm_l3;
        gm_tlg23kb3oj23s t22;
        gm_f_local_place_qnf3mb2((void *)&t22, t21);
        gm_t7b7esi3n9r90 t23 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_t6fp3q71vjrmk t24;
        GM_ST(uint64_t, (uint8_t *)&t24 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t24 + 0), t22);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t24 + 64), t23);
        void * t25 = gm_l1;
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
        gm_t9i5p4vfocfbn t27;
        memset(&t27, 0, sizeof t27);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t27 + 16), t24);
        gm_b0_1 t28 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t20, &t27, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t29 = gm_l3;
        gm_tlg23kb3oj23s t30;
        gm_f_local_place_qnf3mb2((void *)&t30, t29);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t30);
        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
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
__attribute__((aligned(4))) void gm_f_place_oohr45n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_place_oohr45n F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint64_t gm_l6; /* decl */
    gm_b16_8 gm_l7; /* name */
    gm_tl874t2atnlh3 gm_l8; /* span */
    void * gm_l9; /* x */
    void * gm_l11; /* base */
    uint32_t gm_l12; /* index */
    gm_b16_8 gm_l14; /* offs */
    uint64_t gm_l15; /* off */
    void * gm_l16; /* base */
    void * gm_l17; /* index */
    uint8_t gm_l18; /* checked */
    GM_STACK_CHECK(&F, 1400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfonjjajjj3jq gm_l19;
    gm_tfonjjajjj3jq gm_l20;
    gm_tbccvikg6b96e gm_l21;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    gm_l2 = t12;
    void * t13 = gm_l1;
    {
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)15ULL));
            if (!t15) {
                goto gm_lb2;
            }
            uint32_t t16 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l3 = t16;
            {
                uint32_t t17 = gm_l3;
                gm_tlg23kb3oj23s t18;
                gm_f_local_place_qnf3mb2((void *)&t18, t17);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t18);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)16ULL));
            if (!t20) {
                goto gm_lb3;
            }
            uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l4 = t21;
            uint32_t t22 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 4));
            gm_l5 = t22;
            {
                uint32_t t23 = gm_l4;
                uint32_t t24 = gm_l5;
                gm_tcc1rq4n1avb2 t25;
                GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t23);
                GM_ST(uint32_t, ((uint8_t *)&t25 + 4), t24);
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t27;
                GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t27 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t27 + 8), t25);
                gm_tlg23kb3oj23s t28;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t28 + 0), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t28 + 40), t26);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t28);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)17ULL));
            if (!t30) {
                goto gm_lb4;
            }
            uint64_t t31 = GM_LD(uint64_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l6 = t31;
            {
                uint64_t t32 = gm_l6;
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t32);
                gm_tlg23kb3oj23s t35;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t35 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 40), t33);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t35);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
            if (!t37) {
                goto gm_lb5;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + 8) + 8));
            gm_l7 = t38;
            gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l8 = t39;
            {
                gm_b16_8 t40 = gm_l7;
                gm_tl874t2atnlh3 t41 = gm_l8;
                void * t42 = gm_l1;
                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t42));
                gm_tpfol4ocdvoij t44;
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t40);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t44 + 16), t41);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t44 + 28), t43);
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)3ULL));
                GM_ST(gm_tpfol4ocdvoij, ((uint8_t *)&t46 + 8), t44);
                gm_tlg23kb3oj23s t47;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t47 + 0), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 40), t45);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t47);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)18ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l9 = t50;
            {
                void * t51 = gm_l0;
                void * t52 = gm_l9;
                gm_f_expr_tp86bm9((void *)&F.l10, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t53 = gm_l0;
                void * t54 = gm_l9;
                gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t54));
                void * t56 = gm_l9;
                gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                uint32_t t58 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t53, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)), t55, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t60;
                memset(&t60, 0, sizeof t60);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t60 + 8), t58);
                gm_tlg23kb3oj23s t61;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t61 + 0), t60);
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 40), t59);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t61);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)19ULL));
            if (!t63) {
                goto gm_lb7;
            }
            void * t64 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l11 = t64;
            uint32_t t65 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l12 = t65;
            void * t66 = gm_l0;
            void * t67 = gm_l11;
            gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t67));
            uint8_t t69 = gm_f_is_bits_pbijkuf(t66, GM_CONV(gm_csguankko4lmhd, t68));
            if (t69) {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t70 = gm_l0;
                void * t71 = gm_l11;
                gm_f_operand_place_cdle4ls((void *)&gm_l20, (void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l20))[56] != 0);
            if (t72) {
                memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l20), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t73 = gm_l2;
                void * t74 = gm_l11;
                gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                gm_f_layout_a5ovnrm((void *)&gm_l21, (void *)NULL, cx, NULL, t73, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 16));
            gm_l14 = t76;
            uint32_t t77 = gm_l12;
            uint64_t t78 = (uint64_t)t77;
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t80 = (t78 < t79);
            if (t80) {
                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint32_t t83 = gm_l12;
                if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_srccujoh2vgr9aq, 615, 54);
                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t81) + (uintptr_t)t83 * 8));
                gm_l15 = t84;
            } else {
                gm_l15 = ((uint64_t)0ULL);
            }
            {
                uint32_t t85 = gm_l12;
                uint64_t t86 = gm_l15;
                gm_tb31k5l794t7p t87;
                GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t85);
                GM_ST(uint64_t, ((uint8_t *)&t87 + 8), t86);
                gm_tfqmtuprvunod t88;
                memset(&t88, 0, sizeof t88);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                gm_tlg23kb3oj23s t89;
                gm_f_project_6hpd48e((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t89);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)20ULL));
            if (!t91) {
                goto gm_lb8;
            }
            void * t92 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l16 = t92;
            void * t93 = GM_LD(void *, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l17 = t93;
            uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l18 = t94;
            void * t95 = gm_l0;
            void * t96 = gm_l1;
            void * t97 = gm_l16;
            void * t98 = gm_l17;
            uint8_t t99 = gm_l18;
            gm_f_index_place_3gfu5dn((void *)&gm_l19, (void *)NULL, cx, NULL, t95, t96, t97, t98, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            memset(&gm_l19, 0, sizeof gm_l19);
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 602, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l19), 64);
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
__attribute__((aligned(4))) void gm_f_place_oohr45n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_place_oohr45n F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint64_t gm_l6; /* decl */
    gm_b16_8 gm_l7; /* name */
    gm_tl874t2atnlh3 gm_l8; /* span */
    void * gm_l9; /* x */
    void * gm_l11; /* base */
    uint32_t gm_l12; /* index */
    gm_b16_8 gm_l14; /* offs */
    uint64_t gm_l15; /* off */
    void * gm_l16; /* base */
    void * gm_l17; /* index */
    uint8_t gm_l18; /* checked */
    GM_STACK_CHECK(&F, 1400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfonjjajjj3jq gm_l19;
    gm_tfonjjajjj3jq gm_l20;
    gm_tbccvikg6b96e gm_l21;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    gm_l2 = t12;
    void * t13 = gm_l1;
    {
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)15ULL));
            if (!t15) {
                goto gm_lb2;
            }
            uint32_t t16 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l3 = t16;
            {
                uint32_t t17 = gm_l3;
                gm_tlg23kb3oj23s t18;
                gm_f_local_place_qnf3mb2((void *)&t18, t17);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t18);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)16ULL));
            if (!t20) {
                goto gm_lb3;
            }
            uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l4 = t21;
            uint32_t t22 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 4));
            gm_l5 = t22;
            {
                uint32_t t23 = gm_l4;
                uint32_t t24 = gm_l5;
                gm_tcc1rq4n1avb2 t25;
                GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t23);
                GM_ST(uint32_t, ((uint8_t *)&t25 + 4), t24);
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t27;
                GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t27 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t27 + 8), t25);
                gm_tlg23kb3oj23s t28;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t28 + 0), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t28 + 40), t26);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t28);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)17ULL));
            if (!t30) {
                goto gm_lb4;
            }
            uint64_t t31 = GM_LD(uint64_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l6 = t31;
            {
                uint64_t t32 = gm_l6;
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t32);
                gm_tlg23kb3oj23s t35;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t35 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 40), t33);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t35);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
            if (!t37) {
                goto gm_lb5;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + 8) + 8));
            gm_l7 = t38;
            gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l8 = t39;
            {
                gm_b16_8 t40 = gm_l7;
                gm_tl874t2atnlh3 t41 = gm_l8;
                void * t42 = gm_l1;
                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t42));
                gm_tpfol4ocdvoij t44;
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t40);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t44 + 16), t41);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t44 + 28), t43);
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)3ULL));
                GM_ST(gm_tpfol4ocdvoij, ((uint8_t *)&t46 + 8), t44);
                gm_tlg23kb3oj23s t47;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t47 + 0), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 40), t45);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t47);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)18ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l9 = t50;
            {
                void * t51 = gm_l0;
                void * t52 = gm_l9;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l10, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t53 = gm_l0;
                void * t54 = gm_l9;
                gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t54));
                void * t56 = gm_l9;
                gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                uint32_t t58 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t53, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)), t55, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t60;
                memset(&t60, 0, sizeof t60);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t60 + 8), t58);
                gm_tlg23kb3oj23s t61;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t61 + 0), t60);
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 40), t59);
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t61);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)19ULL));
            if (!t63) {
                goto gm_lb7;
            }
            void * t64 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l11 = t64;
            uint32_t t65 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l12 = t65;
            void * t66 = gm_l0;
            void * t67 = gm_l11;
            gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t67));
            uint8_t t69 = gm_f_is_bits_pbijkuf(t66, GM_CONV(gm_csguankko4lmhd, t68));
            if (t69) {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t70 = gm_l0;
                void * t71 = gm_l11;
                gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l20))[56] != 0);
            if (t72) {
                memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l20), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t73 = gm_l2;
                void * t74 = gm_l11;
                gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t73, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 16));
            gm_l14 = t76;
            uint32_t t77 = gm_l12;
            uint64_t t78 = (uint64_t)t77;
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t80 = (t78 < t79);
            if (t80) {
                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint32_t t83 = gm_l12;
                if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_srccujoh2vgr9aq, 615, 54);
                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t81) + (uintptr_t)t83 * 8));
                gm_l15 = t84;
            } else {
                gm_l15 = ((uint64_t)0ULL);
            }
            {
                uint32_t t85 = gm_l12;
                uint64_t t86 = gm_l15;
                gm_tb31k5l794t7p t87;
                GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t85);
                GM_ST(uint64_t, ((uint8_t *)&t87 + 8), t86);
                gm_tfqmtuprvunod t88;
                memset(&t88, 0, sizeof t88);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                gm_tlg23kb3oj23s t89;
                gm_f_project_6hpd48e_sso7d0d((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l19), t89);
                ((uint8_t *)&gm_l19)[56] = 1;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)20ULL));
            if (!t91) {
                goto gm_lb8;
            }
            void * t92 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l16 = t92;
            void * t93 = GM_LD(void *, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l17 = t93;
            uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l18 = t94;
            void * t95 = gm_l0;
            void * t96 = gm_l1;
            void * t97 = gm_l16;
            void * t98 = gm_l17;
            uint8_t t99 = gm_l18;
            gm_f_index_place_3gfu5dn_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t95, t96, t97, t98, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            memset(&gm_l19, 0, sizeof gm_l19);
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 602, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l19), 64);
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
inline __attribute__((aligned(4))) void gm_f_project_6hpd48e(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_project_6hpd48e F;
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 40));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_extend_vbdqifj((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t8 = gm_f_push_kki5o6e((void *)NULL, cx, NULL, t7, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_tu78tssgij60g t10 = GM_LD(gm_tu78tssgij60g, ((uint8_t *)&F.l0));
        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 40), t9);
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
inline __attribute__((aligned(4))) void gm_f_project_6hpd48e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_project_6hpd48e F;
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 40));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_extend_vbdqifj_sso7d0d((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t8 = gm_f_push_kki5o6e_sso7d0d((void *)NULL, cx, NULL, t7, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_tu78tssgij60g t10 = GM_LD(gm_tu78tssgij60g, ((uint8_t *)&F.l0));
        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 40), t9);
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
extern __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_region_q7ivn7p F;
    void * gm_l0; /* lw */
    gm_closure gm_l1; /* body */
    gm_b16_8 gm_l3; /* out */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t2) + 96), 40);
    }
    {
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4;
        gm_f_list_0ngbo25_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 96), t4);
    }
    gm_closure t5 = gm_l1;
    gm_closure t6 = t5;
    gm_node *ccx7 = t6.cx;
    void * t8 = t6.code;
    gm_b0_1 t9;
    if (GM_PTR_TAGGED(t8)) {
        ((void (*)(void))GM_PTR_UNTAG(t8))();
    } else {
        t9 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t8)(t6.env, ccx7, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 96));
    gm_l3 = t11;
    {
        void * t12 = gm_l0;
        memmove((((uint8_t *)t12) + 96), ((uint8_t *)&F.l2), 40);
    }
    gm_b16_8 t13 = gm_l3;
    F.ret = t13;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_synthetic_t3b2kd0 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tbccvikg6b96e gm_l2; /* lay */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = gm_l1;
        gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 16);
        gm_t88rcucg1b7uk t7 = gm_l1;
        uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_t0o0svomecjg6 t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 28, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t10 + 0), t7);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 8), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 16), t9);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 25), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 26), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 27), ((uint8_t)1));
        gm_b0_1 t11 = gm_f_push_u8i76or((void *)NULL, cx, NULL, t6, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 16) + 8));
    uint64_t x16 = t13;
    uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 85, 6);
    uint64_t t17 = r14;
    if (!((uint64_t)(t17) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 85, 5);
    uint32_t t18 = (uint32_t)t17;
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
inline __attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_synthetic_t3b2kd0 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tbccvikg6b96e gm_l2; /* lay */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = gm_l1;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 16);
        gm_t88rcucg1b7uk t7 = gm_l1;
        uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_t0o0svomecjg6 t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 28, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t10 + 0), t7);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 8), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 16), t9);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 25), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 26), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 27), ((uint8_t)1));
        gm_b0_1 t11 = gm_f_push_u8i76or_sso7d0d((void *)NULL, cx, NULL, t6, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 16) + 8));
    uint64_t x16 = t13;
    uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 85, 6);
    uint64_t t17 = r14;
    if (!((uint64_t)(t17) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 85, 5);
    uint32_t t18 = (uint32_t)t17;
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
inline __attribute__((aligned(4))) uint8_t gm_f_tag_unproven_qhdf1hb(void * a0, gm_tnnjeerolos0a a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tag_unproven_qhdf1hb F;
    void * gm_l0; /* lw */
    gm_tnnjeerolos0a gm_l1; /* kind */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)1ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 694, 69);
    }
gm_lb1:;
    uint8_t t7 = gm_l3;
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, ((uint8_t *)t8));
        void * t10 = GM_LD(void *, ((uint8_t *)t9));
        gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 72));
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s6bmkes68nfio));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(4));
        uint8_t t13 = (gm_eq0iqiubfm7e(((uint8_t *)&t11), ((uint8_t *)&t12)));
        gm_l2 = t13;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t14 = gm_l2;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) void gm_f_unit_ggopu3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) void gm_f_unit_ggopu3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_word_1sfojus(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_word_1sfojus F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* bits */
    uint16_t gm_l3; /* b */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l5;
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l5, t13, GM_CONV(gm_csguankko4lmhd, t14));
    }
    {
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
            if (!t16) {
                goto gm_lb2;
            }
            uint16_t t17 = GM_LD(uint16_t, ((((uint8_t *)&gm_l5) + 8) + 2));
            gm_l3 = t17;
            uint16_t t18 = gm_l3;
            uint8_t t19 = (t18 > ((uint16_t)64ULL));
            if (t19) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
                    if (!t21) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
                    if (!t23) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)4ULL));
                    if (!t25) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
            if (!t27) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l4 = t28;
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            gm_t88rcucg1b7uk t31 = gm_l4;
            uint8_t t32 = gm_f_is_nullable_pointer_nkie06s(t30, GM_CONV(gm_csguankko4lmhd, t31));
            uint8_t t33 = (uint8_t)!t32;
            if (t33) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
            goto gm_fdone;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 198, 5);
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t34 = gm_l1;
        uint64_t t35 = gm_l2;
        gm_tfbnciphf3261 t36;
        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36 + 0), t34);
        GM_ST(uint64_t, ((uint8_t *)&t36 + 8), t35);
        gm_t7b7esi3n9r90 t37;
        GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t37 + 16), t36);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out)), t37);
        ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_word_1sfojus_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_word_1sfojus F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* bits */
    uint16_t gm_l3; /* b */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l5;
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l5, t13, GM_CONV(gm_csguankko4lmhd, t14));
    }
    {
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
            if (!t16) {
                goto gm_lb2;
            }
            uint16_t t17 = GM_LD(uint16_t, ((((uint8_t *)&gm_l5) + 8) + 2));
            gm_l3 = t17;
            uint16_t t18 = gm_l3;
            uint8_t t19 = (t18 > ((uint16_t)64ULL));
            if (t19) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
                    if (!t21) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
                    if (!t23) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)4ULL));
                    if (!t25) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
            if (!t27) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l4 = t28;
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            gm_t88rcucg1b7uk t31 = gm_l4;
            uint8_t t32 = gm_f_is_nullable_pointer_nkie06s(t30, GM_CONV(gm_csguankko4lmhd, t31));
            uint8_t t33 = (uint8_t)!t32;
            if (t33) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
            goto gm_fdone;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 198, 5);
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t34 = gm_l1;
        uint64_t t35 = gm_l2;
        gm_tfbnciphf3261 t36;
        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36 + 0), t34);
        GM_ST(uint64_t, ((uint8_t *)&t36 + 8), t35);
        gm_t7b7esi3n9r90 t37;
        GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t37 + 16), t36);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out)), t37);
        ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) void gm_f_zero_sln4lkh(void *gm_out, gm_csguankko4lmhd a0);
__attribute__((aligned(4))) gm_t7b7esi3n9r90 gm_f_zero_sln4lkh_c(gm_csguankko4lmhd a0) { gm_t7b7esi3n9r90 gm_r; gm_f_zero_sln4lkh(&gm_r, a0); return gm_r; }
