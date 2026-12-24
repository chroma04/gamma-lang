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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj45892ulfh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kurhtg5s6of_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t pe[3]; } gm_tilqfqdpj446h;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9805qtonbsag f0; void * f1; } gm_t12ib7gg43lh0;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_tbl8il92l97ut f0; uint8_t f1; uint8_t pe[7]; } gm_t5lf9i3n1r3co;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; } gm_thervm8j23qet;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tilqfqdpj446h) == 12 && _Alignof(gm_tilqfqdpj446h) == 4 && offsetof(gm_tilqfqdpj446h, f0) == 0 && offsetof(gm_tilqfqdpj446h, f1) == 4 && offsetof(gm_tilqfqdpj446h, f2) == 8, "layout of `(dst: u32, f: u32, second: bool)`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { uint64_t f0; gm_t9805qtonbsag f1; } gm_tp0pp2cmr6tvd;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; gm_t9805qtonbsag f3; } gm_tp4rm55bg84ue;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_trt0mvq732stt;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t12ib7gg43lh0) == 16 && _Alignof(gm_t12ib7gg43lh0) == 8 && offsetof(gm_t12ib7gg43lh0, f0) == 0 && offsetof(gm_t12ib7gg43lh0, f1) == 8, "layout of `(dst: ?u32, expr: ^Expr)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
_Static_assert(sizeof(gm_t5lf9i3n1r3co) == 24 && _Alignof(gm_t5lf9i3n1r3co) == 8 && offsetof(gm_t5lf9i3n1r3co, f0) == 0 && offsetof(gm_t5lf9i3n1r3co, f1) == 16, "layout of `?(e: ^const Expr, l: u32)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { gm_tp4rm55bg84ue f0; uint8_t f1; uint8_t pe[3]; } gm_t7isn7qnmqh8i;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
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
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_thervm8j23qet) == 24 && _Alignof(gm_thervm8j23qet) == 8 && offsetof(gm_thervm8j23qet, f0) == 0 && offsetof(gm_thervm8j23qet, f1) == 8, "layout of `(is_err: bool, body: []Inst)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tp0pp2cmr6tvd) == 16 && _Alignof(gm_tp0pp2cmr6tvd) == 8 && offsetof(gm_tp0pp2cmr6tvd, f0) == 0 && offsetof(gm_tp0pp2cmr6tvd, f1) == 8, "layout of `(usize, ?u32)`");
_Static_assert(sizeof(gm_tp4rm55bg84ue) == 20 && _Alignof(gm_tp4rm55bg84ue) == 4 && offsetof(gm_tp4rm55bg84ue, f0) == 0 && offsetof(gm_tp4rm55bg84ue, f1) == 4 && offsetof(gm_tp4rm55bg84ue, f2) == 8 && offsetof(gm_tp4rm55bg84ue, f3) == 12, "layout of `LoopLabels`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
typedef struct { gm_t9805qtonbsag f0; gm_t15hmfia7l7vj f1; uint8_t p2[4]; gm_b16_8 f2; } gm_tqkqc96a8t66p;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_trt0mvq732stt) == 32 && _Alignof(gm_trt0mvq732stt) == 8 && offsetof(gm_trt0mvq732stt, f0) == 0 && offsetof(gm_trt0mvq732stt, f1) == 8 && offsetof(gm_trt0mvq732stt, f2) == 24, "layout of `(dst: u32, bytes: string, c: bool)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
typedef struct { uint32_t f0; gm_ts6oqppjh0ba3 f1; uint8_t p2[10]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_t1ctgp8j1v2as;
typedef struct { gm_t7b7esi3n9r90 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t1s3s9ds8udn4;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
typedef struct { uint32_t f0; gm_tmn7n0n9raou5 f1; uint8_t p2[4]; gm_t7b7esi3n9r90 f2; } gm_t5hdm76ui2uro;
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7isn7qnmqh8i) == 24 && _Alignof(gm_t7isn7qnmqh8i) == 4 && offsetof(gm_t7isn7qnmqh8i, f0) == 0 && offsetof(gm_t7isn7qnmqh8i, f1) == 20, "layout of `?LoopLabels`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t p3[12]; gm_t7b7esi3n9r90 f3; } gm_t8rrrcunvsibs;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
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
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
_Static_assert(sizeof(gm_tqkqc96a8t66p) == 40 && _Alignof(gm_tqkqc96a8t66p) == 8 && offsetof(gm_tqkqc96a8t66p, f0) == 0 && offsetof(gm_tqkqc96a8t66p, f1) == 8 && offsetof(gm_tqkqc96a8t66p, f2) == 24, "layout of `(dst: ?u32, op: Builtin, args: []Value)`");
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_tr6ll1dg9imrl;
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
typedef struct { gm_t9805qtonbsag f0; uint8_t p1[8]; gm_tllthq21h2f0k f1; gm_b16_8 f2; } gm_t116nudii5c54;
_Static_assert(sizeof(gm_t1ctgp8j1v2as) == 112 && _Alignof(gm_t1ctgp8j1v2as) == 16 && offsetof(gm_t1ctgp8j1v2as, f0) == 0 && offsetof(gm_t1ctgp8j1v2as, f1) == 4 && offsetof(gm_t1ctgp8j1v2as, f2) == 16 && offsetof(gm_t1ctgp8j1v2as, f3) == 64, "layout of `(dst: u32, op: BinOp, a: Value, b: Value)`");
_Static_assert(sizeof(gm_t1s3s9ds8udn4) == 80 && _Alignof(gm_t1s3s9ds8udn4) == 16 && offsetof(gm_t1s3s9ds8udn4, f0) == 0 && offsetof(gm_t1s3s9ds8udn4, f1) == 48 && offsetof(gm_t1s3s9ds8udn4, f2) == 64, "layout of `(cond: Value, then: []Inst, else_: []Inst)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t3349g713hmcr;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint32_t f2; uint8_t pe[4]; } gm_t4j77n1ssj077;
_Static_assert(sizeof(gm_t592joge1j4uv) == 64 && _Alignof(gm_t592joge1j4uv) == 16 && offsetof(gm_t592joge1j4uv, f0) == 0 && offsetof(gm_t592joge1j4uv, f1) == 48, "layout of `(index: Value, size: u64)`");
_Static_assert(sizeof(gm_t5hdm76ui2uro) == 64 && _Alignof(gm_t5hdm76ui2uro) == 16 && offsetof(gm_t5hdm76ui2uro, f0) == 0 && offsetof(gm_t5hdm76ui2uro, f1) == 4 && offsetof(gm_t5hdm76ui2uro, f2) == 16, "layout of `(dst: u32, kind: Coercion, v: Value)`");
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
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tr6ll1dg9imrl) == 112 && _Alignof(gm_tr6ll1dg9imrl) == 16 && offsetof(gm_tr6ll1dg9imrl, f0) == 0 && offsetof(gm_tr6ll1dg9imrl, f1) == 4 && offsetof(gm_tr6ll1dg9imrl, f2) == 16 && offsetof(gm_tr6ll1dg9imrl, f3) == 64, "layout of `(dst: u32, negated: bool, a: Value, b: Value)`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; uint8_t p3[8]; gm_tf8kfhcnval78 f3; gm_b16_8 f4; } gm_tvdggnhat0k99;
typedef struct { uint32_t f0; uint32_t f1; uint8_t p2[8]; gm_tf8kfhcnval78 f2; } gm_tvv8lnu6a3ppj;
_Static_assert(sizeof(gm_t116nudii5c54) == 96 && _Alignof(gm_t116nudii5c54) == 16 && offsetof(gm_t116nudii5c54, f0) == 0 && offsetof(gm_t116nudii5c54, f1) == 16 && offsetof(gm_t116nudii5c54, f2) == 80, "layout of `(dst: ?u32, callee: Callee, args: []Value)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { uint64_t f0; gm_tfonjjajjj3jq f1; } gm_t30kh7ksmrtsb;
_Static_assert(sizeof(gm_t3349g713hmcr) == 72 && _Alignof(gm_t3349g713hmcr) == 8 && offsetof(gm_t3349g713hmcr, f0) == 0 && offsetof(gm_t3349g713hmcr, f1) == 8 && offsetof(gm_t3349g713hmcr, f2) == 64, "layout of `(dst: u32, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t4j77n1ssj077) == 72 && _Alignof(gm_t4j77n1ssj077) == 8 && offsetof(gm_t4j77n1ssj077, f0) == 0 && offsetof(gm_t4j77n1ssj077, f1) == 8 && offsetof(gm_t4j77n1ssj077, f2) == 64, "layout of `(dst: u32, place: Place, variant: u32)`");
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
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_tvdggnhat0k99) == 112 && _Alignof(gm_tvdggnhat0k99) == 16 && offsetof(gm_tvdggnhat0k99, f0) == 0 && offsetof(gm_tvdggnhat0k99, f1) == 4 && offsetof(gm_tvdggnhat0k99, f2) == 8 && offsetof(gm_tvdggnhat0k99, f3) == 32 && offsetof(gm_tvdggnhat0k99, f4) == 96, "layout of `(label: u32, tir_label: u32, install: []Inst, on: ?Value, body: []Inst)`");
_Static_assert(sizeof(gm_tvv8lnu6a3ppj) == 80 && _Alignof(gm_tvv8lnu6a3ppj) == 16 && offsetof(gm_tvv8lnu6a3ppj, f0) == 0 && offsetof(gm_tvv8lnu6a3ppj, f1) == 4 && offsetof(gm_tvv8lnu6a3ppj, f2) == 16, "layout of `(dst: u32, variant: u32, payload: ?Value)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t30kh7ksmrtsb) == 72 && _Alignof(gm_t30kh7ksmrtsb) == 8 && offsetof(gm_t30kh7ksmrtsb, f0) == 0 && offsetof(gm_t30kh7ksmrtsb, f1) == 8, "layout of `(usize, ?Place)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tf4lk4crue8vt v0; gm_tlpcrb3vu6o2d v1; gm_tlpcrb3vu6o2d v2; gm_t1ctgp8j1v2as v3; gm_tbto4k5jg9fve v4; gm_tr6ll1dg9imrl v5; gm_t5hdm76ui2uro v6; gm_tqkqc96a8t66p v7; gm_t116nudii5c54 v8; gm_tiilmfd16v3fc v9; gm_trt0mvq732stt v10; gm_tf4lk4crue8vt v11; gm_tgroihbjsmdvm v12; gm_tihh2qes0hpd4 v13; gm_tvv8lnu6a3ppj v14; gm_tg85uffmq8b38 v15; gm_tilqfqdpj446h v16; gm_tcc1rq4n1avb2 v17; gm_tcc1rq4n1avb2 v18; gm_ttggq7ng4kp3p v19; gm_tr6ll1dg9imrl v20; gm_tcpisgbff1dqv v21; gm_t8rrrcunvsibs v22; gm_t3349g713hmcr v23; gm_t4j77n1ssj077 v24; gm_t6fp3q71vjrmk v25; gm_tkj0hg83g38nr v26; gm_tiilmfd16v3fc v27; gm_tiilmfd16v3fc v28; gm_t1s3s9ds8udn4 v29; uint32_t v30; gm_tejc6vv5sqno9 v31; gm_tf8kfhcnval78 v32; gm_thervm8j23qet v33; gm_t7b7esi3n9r90 v34; gm_tf8kfhcnval78 v35; gm_b16_8 v36; gm_tvdggnhat0k99 v37; gm_tkgci6o4gktbf v38; gm_t7dcjsiqi95h3 v39; gm_tthvfhsvm2g0s v40; gm_t7b7esi3n9r90 v41; uint32_t v42; gm_t12ib7gg43lh0 v43; } f1; } gm_t9i5p4vfocfbn;
_Static_assert(sizeof(gm_tkj0hg83g38nr) == 192 && _Alignof(gm_tkj0hg83g38nr) == 16 && offsetof(gm_tkj0hg83g38nr, f0) == 0 && offsetof(gm_tkj0hg83g38nr, f1) == 16, "layout of `Check`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_t9i5p4vfocfbn) == 208 && _Alignof(gm_t9i5p4vfocfbn) == 16 && offsetof(gm_t9i5p4vfocfbn, f0) == 0 && offsetof(gm_t9i5p4vfocfbn, f1) == 16, "layout of `Op`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
typedef struct { gm_t9i5p4vfocfbn f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tubqsdh4i3i0g;
typedef struct { gm_tubqsdh4i3i0g f0; uint8_t f1; uint8_t pe[15]; } gm_tl1mt0n7v3pre;
_Static_assert(sizeof(gm_tubqsdh4i3i0g) == 224 && _Alignof(gm_tubqsdh4i3i0g) == 16 && offsetof(gm_tubqsdh4i3i0g, f0) == 0 && offsetof(gm_tubqsdh4i3i0g, f1) == 208, "layout of `Inst`");
_Static_assert(sizeof(gm_tl1mt0n7v3pre) == 240 && _Alignof(gm_tl1mt0n7v3pre) == 16 && offsetof(gm_tl1mt0n7v3pre, f0) == 0 && offsetof(gm_tl1mt0n7v3pre, f1) == 224, "layout of `?Inst`");
struct gm_fr_bits_field_cdqu5on {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_block_iujbbjb {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* b */
    gm_t7b7esi3n9r90 l8; /* v */
    gm_t9805qtonbsag l10; /* res */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_conds_sqc7llk {
    gm_frame h;
    gm_t7b7esi3n9r90 l7; /* v */
    gm_t7b7esi3n9r90 l10; /* v */
    gm_tlg23kb3oj23s l12; /* p */
    gm_b0_1 ret;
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
struct gm_fr_diverges_p3okmol {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_else_expr_lrum9ir {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_t3dcoc7077t1q l2; /* x */
    void * l3; /* s */
    gm_t88rcucg1b7uk l5; /* inner */
    gm_t9805qtonbsag l6; /* res */
    gm_tlg23kb3oj23s l7; /* p */
    uint64_t l9; /* off */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_emit_q94msgt {
    gm_frame h;
    gm_t9i5p4vfocfbn l1; /* op */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6h1imen {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d1l4euh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fv6i5s8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hh33a3d {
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
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_end_conds_gcturkb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_end_local_o1o9k5f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_end_locals_acoq22l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_end_pattern_7idfg59 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_escape_stmt_g02tr5c {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_b0_1 ret;
};
struct gm_fr_fn_0eclt0h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_114lrf9 {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* w */
    gm_t7b7esi3n9r90 l3; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_3m7ln85 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_7g41293 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_98dbrnh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_e2gqq97 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_ebmvbun {
    gm_frame h;
    gm_t7b7esi3n9r90 l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_hhe3nbn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_iumtk37 {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    gm_t7b7esi3n9r90 l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_oa9c0c4 {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_ojgkr7b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_p46os9k {
    gm_frame h;
    gm_t7b7esi3n9r90 l5; /* v */
    gm_t7b7esi3n9r90 l10; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_rs9sedh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_tvtdvh1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_if_expr_bsdi44h {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_trl2khmuphncd l2; /* x */
    gm_t9805qtonbsag l3; /* res */
    gm_t7b7esi3n9r90 l5; /* cv */
    uint32_t l8; /* end */
    uint32_t l9; /* els */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_label_3373lil {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_leave_h31n044 {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* v */
    gm_b0_1 ret;
};
struct gm_fr_list_0202sdh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_0ngbo25 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_mgqfh8v {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s1kpkpr {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_local_place_qnf3mb2 {
    gm_frame h;
    gm_tlg23kb3oj23s ret;
};
struct gm_fr_local_target_vvq8lnf {
    gm_frame h;
    gm_t7isn7qnmqh8i ret;
};
struct gm_fr_loop_expr_k6v92f2 {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_t710lsrq1m8gk l2; /* x */
    uint32_t l4; /* brk */
    uint32_t l5; /* top */
    uint32_t l6; /* next_ */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_loop_labels_uvqimfl {
    gm_frame h;
    gm_t7isn7qnmqh8i ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_payload_ty_gn5u4tt {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_pop_2qgfbfe {
    gm_frame h;
    gm_tubqsdh4i3i0g l2; /* x */
    gm_tl1mt0n7v3pre ret;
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
struct gm_fr_push_2v345ri {
    gm_frame h;
    gm_tfonjjajjj3jq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_e2qt8as {
    gm_frame h;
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
struct gm_fr_push_ql89qc9 {
    gm_frame h;
    gm_tubqsdh4i3i0g l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_r4haklv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_read_result_8csahoh {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_region_q7ivn7p {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* saved */
    gm_b16_8 ret;
};
struct gm_fr_regrow_0s9hfc3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5hl8984 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_s8usk1j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_uue84k4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_result_for_6fafafc {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_result_local_pp1s755 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_result_of_9m0s9vd {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_slice_dup5j25 {
    gm_frame h;
    gm_t7b7esi3n9r90 l7; /* ptr */
    gm_tf8kfhcnval78 l8; /* len */
    gm_tlg23kb3oj23s l10; /* p */
    gm_tlg23kb3oj23s l13; /* p */
    gm_t7b7esi3n9r90 l16; /* lo */
    gm_t7b7esi3n9r90 l18; /* hi */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmt_k90qtjr {
    gm_frame h;
    void * l0; /* lw */
    gm_t7b7esi3n9r90 l5; /* v */
    gm_tlg23kb3oj23s l9; /* p */
    gm_tlg23kb3oj23s l12; /* p */
    gm_t7b7esi3n9r90 l20; /* v */
    gm_trqfvmjtt4sij l23; /* chain */
    gm_tlg23kb3oj23s l26; /* bp */
    gm_t7b7esi3n9r90 l27; /* v */
    gm_trqfvmjtt4sij l28; /* wholes */
    gm_t7b7esi3n9r90 l32; /* nv */
    gm_tlg23kb3oj23s l39; /* p */
    gm_t7b7esi3n9r90 l40; /* v */
    gm_trqfvmjtt4sij l43; /* ps */
    gm_t7b7esi3n9r90 l48; /* v */
    gm_tfonjjajjj3jq l55; /* x */
    gm_tlg23kb3oj23s l56; /* q */
    gm_t7b7esi3n9r90 l57; /* f */
    void * l60; /* body */
    gm_b0_1 ret;
};
struct gm_fr_stmts_ctl06qt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_store_result_fiq5f1j {
    gm_frame h;
    gm_t7b7esi3n9r90 l3; /* v */
    gm_b0_1 ret;
};
struct gm_fr_temp_lneuo24 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_try_expr_2gjs5f7 {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_t083kd7b1kkag l2; /* x */
    void * l3; /* s */
    gm_t88rcucg1b7uk l5; /* ret */
    uint8_t l6; /* is_result */
    gm_tlg23kb3oj23s l7; /* p */
    uint64_t l9; /* off */
    gm_closure l10; /* leave */
    gm_t7b7esi3n9r90 ret;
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
struct gm_fr_with_expr_g16bcnu {
    gm_frame h;
    void * l0; /* lw */
    gm_t710lsrq1m8gk l2; /* w */
    void * l3; /* s */
    gm_tf8kfhcnval78 l4; /* on */
    gm_t9805qtonbsag l6; /* res */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_zero_sln4lkh {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_ancestor_o28bfm6(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_bits_field_cdqu5on(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_block_iujbbjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_block_iujbbjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_conds_sqc7llk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_diverges_p3okmol(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6h1imen(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d1l4euh(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hh33a3d(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uvn29bg(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_conds_gcturkb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_local_o1o9k5f(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_local_o1o9k5f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_locals_acoq22l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_locals_acoq22l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_pattern_7idfg59(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_escape_avsr9t6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_escape_avsr9t6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_escape_stmt_g02tr5c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_escape_stmt_g02tr5c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void gm_f_expr_tp86bm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_expr_tp86bm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0eclt0h(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_114lrf9(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_3m7ln85(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_7g41293(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_98dbrnh(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_e2gqq97(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_ebmvbun(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_hhe3nbn(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_iumtk37(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_oa9c0c4(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ojgkr7b(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_p46os9k(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rs9sedh(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_tvtdvh1(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_get_mk00hfd(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_if_expr_bsdi44h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_if_expr_bsdi44h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_bits_pbijkuf(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_place_expr_6llket3(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint32_t gm_f_label_3373lil(void * a0);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_leave_h31n044(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_leaves_2uhc28a(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mgqfh8v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mgqfh8v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_go4fgkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_load_go4fgkp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_local_place_qnf3mb2(void *gm_out, uint32_t a0);
inline __attribute__((aligned(4))) void gm_f_local_target_vvq8lnf(void *gm_out, void * a0, gm_te9hrk0u35rev a1);
__attribute__((aligned(4))) gm_t7isn7qnmqh8i gm_f_local_target_vvq8lnf_c(void * a0, gm_te9hrk0u35rev a1);
__attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_loop_labels_uvqimfl(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t7isn7qnmqh8i gm_f_loop_labels_uvqimfl_c(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_mark_addressed_t8qojin(void * a0, void * a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_operand_place_cdle4ls(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_operand_place_cdle4ls_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pattern_od1h9r0(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2, uint32_t a3);
__attribute__((aligned(4))) uint64_t gm_f_payload_off_o6q9s7n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_payload_off_o6q9s7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_payload_ty_gn5u4tt(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_place_oohr45n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_place_oohr45n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_2qgfbfe(void *gm_out, void * a0);
__attribute__((aligned(4))) void gm_f_project_6hpd48e(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_project_6hpd48e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2v345ri(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2v345ri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e2qt8as(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e2qt8as_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r4haklv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r4haklv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1);
inline __attribute__((aligned(4))) void gm_f_read_result_8csahoh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_read_result_8csahoh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0s9hfc3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0s9hfc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s8usk1j(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s8usk1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uue84k4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uue84k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_for_6fafafc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_for_6fafafc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_local_pp1s755(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_local_pp1s755_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_of_9m0s9vd(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_slice_dup5j25(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_slice_dup5j25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_k90qtjr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_k90qtjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmts_ctl06qt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_stmts_ctl06qt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_store_result_fiq5f1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, void * a2);
__attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_word_1sfojus(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_zero_sln4lkh(void *gm_out, gm_csguankko4lmhd a0);
extern const gm_cp0utnbgndu_t gm_cp0utnbgndu[1] __attribute__((aligned(8)));
extern const gm_kj45892ulfh_t gm_kj45892ulfh[1] __attribute__((aligned(8)));
extern const gm_kurhtg5s6of_t gm_kurhtg5s6of[1] __attribute__((aligned(8)));
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s6bmkes68nfio[5];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src273937kcgkuc[];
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
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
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
                void * t5 = (void *)(((uint8_t *)t4) + 2328);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6h1imen(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6h1imen F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0eclt0h(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_0eclt0h F;
    void * gm_l0; /* el */
    GM_STACK_CHECK(&F, 41u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        {
            uint8_t t4 = (uint8_t)(GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l2) + 24)) != 0);
            if (!t4) {
                goto gm_lb2;
            }
            void * t5 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l2) + 24));
            gm_l0 = t5;
            void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l0));
            gm_t9805qtonbsag t7 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l3));
            void * t8 = gm_l0;
            gm_b0_1 t9 = gm_f_store_result_fiq5f1j((void *)NULL, cx, NULL, t6, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_e2gqq97(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_e2gqq97 F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l0));
    gm_t9805qtonbsag t3 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l6));
    void * t4 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l2) + 32));
    gm_b0_1 t5 = gm_f_store_result_fiq5f1j((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_hhe3nbn(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_hhe3nbn F;
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)((((&F.h)->up)->up)->up))->l0));
    void * t3 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)((((&F.h)->up)->up)->up))->l2) + 24));
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)((((&F.h)->up)->up)->up))->l0));
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t7b7esi3n9r90 t8;
    gm_f_block_iujbbjb((void *)&t8, (void *)NULL, cx, NULL, t2, t3, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ojgkr7b(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_ojgkr7b F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stmt_k90qtjr *)((&F.h)->up))->l0));
    void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_stmt_k90qtjr *)((&F.h)->up))->l60));
    gm_t7b7esi3n9r90 t4;
    gm_f_expr_tp86bm9((void *)&t4, (void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rs9sedh(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_rs9sedh F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l0));
    gm_t9805qtonbsag t3 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l3));
    void * t4 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l2) + 16));
    gm_b0_1 t5 = gm_f_store_result_fiq5f1j((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_mgqfh8v(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mgqfh8v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6h1imen();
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
inline __attribute__((aligned(4))) void gm_f_list_mgqfh8v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mgqfh8v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6h1imen();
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
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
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
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kj45892ulfh)));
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
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2) {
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
    gm_t2utdmquh0c0o t4 = GM_LD(gm_t2utdmquh0c0o, ((uint8_t *)&F.l1));
    gm_tu9od693vb52r t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 84, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_t2utdmquh0c0o, ((uint8_t *)&t5 + 8), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 72), t3);
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kj45892ulfh)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_2qgfbfe(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_2qgfbfe F;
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
        memset(&(*(gm_tl1mt0n7v3pre *)gm_out), 0, sizeof (*(gm_tl1mt0n7v3pre *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 224), 224);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tubqsdh4i3i0g t27 = GM_LD(gm_tubqsdh4i3i0g, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl1mt0n7v3pre *)gm_out) + 225, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl1mt0n7v3pre *)gm_out) + 226, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl1mt0n7v3pre *)gm_out) + 228, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl1mt0n7v3pre *)gm_out) + 232, 0);
        GM_ST(gm_tubqsdh4i3i0g, ((uint8_t *)&(*(gm_tl1mt0n7v3pre *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tl1mt0n7v3pre *)gm_out))[224] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2v345ri(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_2v345ri F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6h1imen();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_s8usk1j((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)&F.l1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_2v345ri_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_2v345ri F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6h1imen();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_s8usk1j_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)&F.l1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e2qt8as(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e2qt8as F;
    void * gm_l0; /* l */
    gm_tp4rm55bg84ue gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d1l4euh();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_uue84k4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 20), ((uint8_t *)a1), 20);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_e2qt8as_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_e2qt8as F;
    void * gm_l0; /* l */
    gm_tp4rm55bg84ue gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d1l4euh();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_uue84k4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 20), ((uint8_t *)a1), 20);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pf02nv6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_5719f1b_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r4haklv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1) {
    struct gm_fr_push_r4haklv F;
    void * gm_l0; /* l */
    gm_t9805qtonbsag gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_hh33a3d();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0s9hfc3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t9805qtonbsag t15 = gm_l1;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r4haklv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1) {
    struct gm_fr_push_r4haklv F;
    void * gm_l0; /* l */
    gm_t9805qtonbsag gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_hh33a3d();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0s9hfc3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t9805qtonbsag t15 = gm_l1;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
inline __attribute__((aligned(4))) void gm_f_read_result_8csahoh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_read_result_8csahoh F;
    void * gm_l0; /* lw */
    gm_t9805qtonbsag gm_l1; /* res */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* r */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t t2 = (uint8_t)((((uint8_t *)&gm_l1))[4] != 0);
    if (t2) {
        uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_l4 = t3;
    } else {
        gm_t88rcucg1b7uk t4 = gm_l2;
        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t4));
        goto gm_fdone;
    }
    {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l4;
        gm_tlg23kb3oj23s t7;
        gm_f_local_place_qnf3mb2((void *)&t7, t6);
        gm_t88rcucg1b7uk t8 = gm_l2;
        gm_tl874t2atnlh3 t9 = gm_l3;
        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t5, &t7, t8, t9);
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
inline __attribute__((aligned(4))) void gm_f_read_result_8csahoh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_read_result_8csahoh F;
    void * gm_l0; /* lw */
    gm_t9805qtonbsag gm_l1; /* res */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* r */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t t2 = (uint8_t)((((uint8_t *)&gm_l1))[4] != 0);
    if (t2) {
        uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_l4 = t3;
    } else {
        gm_t88rcucg1b7uk t4 = gm_l2;
        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t4));
        goto gm_fdone;
    }
    {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l4;
        gm_tlg23kb3oj23s t7;
        gm_f_local_place_qnf3mb2((void *)&t7, t6);
        gm_t88rcucg1b7uk t8 = gm_l2;
        gm_tl874t2atnlh3 t9 = gm_l3;
        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t5, &t7, t8, t9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0s9hfc3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0s9hfc3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0s9hfc3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0s9hfc3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5719f1b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s8usk1j(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_s8usk1j F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s8usk1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_s8usk1j F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uue84k4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_uue84k4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)20ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_uue84k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_uue84k4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)20ULL), ((uint64_t)4ULL));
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
__attribute__((aligned(4))) void gm_f_block_iujbbjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_block_iujbbjb F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint8_t gm_l3; /* has_defers */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_trcmmd12cefb1 gm_l6; /* st */
    void * gm_l7; /* tail */
    uint8_t gm_l9; /* sized */
    uint32_t gm_l11; /* l */
    gm_b16_8 gm_l12; /* body */
    uint32_t gm_l13; /* r */
    GM_STACK_CHECK(&F, 949u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tbccvikg6b96e gm_l16;
    gm_l3 = ((uint8_t)0);
    void * t12 = F.l1;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l4 = t13;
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
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t18) + (uintptr_t)t20 * 32), 32);
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)5ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 10, 12);
                        }
gm_lb6:;
                        uint8_t t23 = gm_l14;
                        if (t23) {
                            gm_l3 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 9, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l5;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t25;
        }
    }
gm_lb1:;
    uint8_t t26 = gm_l3;
    uint8_t t27 = (uint8_t)!t26;
    if (t27) {
        void * t28 = F.l0;
        void * t29 = F.l1;
        gm_b0_1 t30 = gm_f_stmts_ctl06qt((void *)NULL, cx, NULL, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                void * t31 = F.l1;
                uint8_t t32 = (uint8_t)(GM_LD(void *, (((uint8_t *)t31) + 16)) != 0);
                if (!t32) {
                    goto gm_lb10;
                }
                void * t33 = GM_LD(void *, (((uint8_t *)t31) + 16));
                gm_l7 = t33;
                void * t34 = F.l0;
                void * t35 = gm_l7;
                gm_f_expr_tp86bm9((void *)&F.l8, (void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb9;
            }
gm_lb10:;
            void * t36 = F.l0;
            gm_f_unit_ggopu3h((void *)&F.l8, (void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb9:;
        void * t37 = F.l0;
        void * t38 = F.l1;
        gm_b0_1 t39 = gm_f_end_locals_acoq22l((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l8), 48);
        goto gm_fdone;
    }
    {
        void * t40 = F.l0;
        void * t41 = GM_LD(void *, ((uint8_t *)t40));
        gm_t88rcucg1b7uk t42 = gm_l2;
        gm_f_layout_a5ovnrm((void *)&gm_l16, (void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
    uint8_t t44 = (t43 > ((uint64_t)0ULL));
    if (t44) {
        void * t45 = F.l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_t88rcucg1b7uk t48 = gm_l2;
        gm_tlehlk3mrhb8h t49;
        gm_f_kind_jcnt4hm((void *)&t49, t47, GM_CONV(gm_csguankko4lmhd, t48));
        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&t49) + 0));
        uint8_t t51 = (uint8_t)(!(t50 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t52;
        memset(&t52, 0, sizeof t52);
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)5ULL));
        gm_l15 = t51;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t53 = gm_l15;
    gm_l9 = t53;
    uint8_t t54 = gm_l9;
    if (t54) {
        void * t55 = F.l0;
        gm_t88rcucg1b7uk t56 = gm_l2;
        uint32_t t57 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t58), t57);
        ((uint8_t *)&t58)[4] = 1;
        F.l10 = t58;
    } else {
        gm_t9805qtonbsag t59;
        memset(&t59, 0, sizeof t59);
        F.l10 = t59;
    }
    void * t60 = F.l0;
    uint32_t t61 = gm_f_label_3373lil(t60);
    gm_l11 = t61;
    void * t62 = F.l0;
    gm_closure t63 = ((gm_closure){(void *)gm_f_fn_oa9c0c4, (void *)&F.h, cx});
    gm_b16_8 t64 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t64;
    {
        void * t65 = F.l0;
        uint32_t t66 = gm_l11;
        gm_b16_8 t67 = gm_l12;
        gm_tiilmfd16v3fc t68;
        GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t68 + 0), t66);
        GM_ST(gm_b16_8, ((uint8_t *)&t68 + 8), t67);
        void * t69 = F.l1;
        gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 24));
        gm_t9i5p4vfocfbn t71;
        memset(&t71, 0, sizeof t71);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t71 + 16), t68);
        gm_b0_1 t72 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t65, &t71, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t73 = F.l0;
    void * t74 = F.l1;
    gm_b0_1 t75 = gm_f_end_locals_acoq22l((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t76 = (uint8_t)((((uint8_t *)&F.l10))[4] != 0);
    if (t76) {
        uint32_t t77 = GM_LD(uint32_t, ((uint8_t *)&F.l10));
        gm_l13 = t77;
    } else {
        gm_t88rcucg1b7uk t78 = gm_l2;
        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t78));
        goto gm_fdone;
    }
    {
        void * t79 = F.l0;
        uint32_t t80 = gm_l13;
        gm_tlg23kb3oj23s t81;
        gm_f_local_place_qnf3mb2((void *)&t81, t80);
        gm_t88rcucg1b7uk t82 = gm_l2;
        void * t83 = F.l1;
        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t83) + 24));
        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t79, &t81, t82, t84);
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
__attribute__((aligned(4))) void gm_f_block_iujbbjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_block_iujbbjb F;
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint8_t gm_l3; /* has_defers */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_trcmmd12cefb1 gm_l6; /* st */
    void * gm_l7; /* tail */
    uint8_t gm_l9; /* sized */
    uint32_t gm_l11; /* l */
    gm_b16_8 gm_l12; /* body */
    uint32_t gm_l13; /* r */
    GM_STACK_CHECK(&F, 949u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tbccvikg6b96e gm_l16;
    gm_l3 = ((uint8_t)0);
    void * t12 = F.l1;
    gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
    gm_l4 = t13;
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
                        memmove(((uint8_t *)&gm_l6), (((uint8_t *)t18) + (uintptr_t)t20 * 32), 32);
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)5ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_l14 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l14 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 10, 12);
                        }
gm_lb6:;
                        uint8_t t23 = gm_l14;
                        if (t23) {
                            gm_l3 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 9, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l5;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t25;
        }
    }
gm_lb1:;
    uint8_t t26 = gm_l3;
    uint8_t t27 = (uint8_t)!t26;
    if (t27) {
        void * t28 = F.l0;
        void * t29 = F.l1;
        gm_b0_1 t30 = gm_f_stmts_ctl06qt_sso7d0d((void *)NULL, cx, NULL, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                void * t31 = F.l1;
                uint8_t t32 = (uint8_t)(GM_LD(void *, (((uint8_t *)t31) + 16)) != 0);
                if (!t32) {
                    goto gm_lb10;
                }
                void * t33 = GM_LD(void *, (((uint8_t *)t31) + 16));
                gm_l7 = t33;
                void * t34 = F.l0;
                void * t35 = gm_l7;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l8, (void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb9;
            }
gm_lb10:;
            void * t36 = F.l0;
            gm_f_unit_ggopu3h_sso7d0d((void *)&F.l8, (void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb9:;
        void * t37 = F.l0;
        void * t38 = F.l1;
        gm_b0_1 t39 = gm_f_end_locals_acoq22l_sso7d0d((void *)NULL, cx, NULL, t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l8), 48);
        goto gm_fdone;
    }
    {
        void * t40 = F.l0;
        void * t41 = GM_LD(void *, ((uint8_t *)t40));
        gm_t88rcucg1b7uk t42 = gm_l2;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
    uint8_t t44 = (t43 > ((uint64_t)0ULL));
    if (t44) {
        void * t45 = F.l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_t88rcucg1b7uk t48 = gm_l2;
        gm_tlehlk3mrhb8h t49;
        gm_f_kind_jcnt4hm((void *)&t49, t47, GM_CONV(gm_csguankko4lmhd, t48));
        uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&t49) + 0));
        uint8_t t51 = (uint8_t)(!(t50 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t52;
        memset(&t52, 0, sizeof t52);
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)5ULL));
        gm_l15 = t51;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t53 = gm_l15;
    gm_l9 = t53;
    uint8_t t54 = gm_l9;
    if (t54) {
        void * t55 = F.l0;
        gm_t88rcucg1b7uk t56 = gm_l2;
        uint32_t t57 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t9805qtonbsag t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t58), t57);
        ((uint8_t *)&t58)[4] = 1;
        F.l10 = t58;
    } else {
        gm_t9805qtonbsag t59;
        memset(&t59, 0, sizeof t59);
        F.l10 = t59;
    }
    void * t60 = F.l0;
    uint32_t t61 = gm_f_label_3373lil(t60);
    gm_l11 = t61;
    void * t62 = F.l0;
    gm_closure t63 = ((gm_closure){(void *)gm_f_fn_oa9c0c4, (void *)&F.h, cx});
    gm_b16_8 t64 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t62, t63);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t64;
    {
        void * t65 = F.l0;
        uint32_t t66 = gm_l11;
        gm_b16_8 t67 = gm_l12;
        gm_tiilmfd16v3fc t68;
        GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t68 + 0), t66);
        GM_ST(gm_b16_8, ((uint8_t *)&t68 + 8), t67);
        void * t69 = F.l1;
        gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 24));
        gm_t9i5p4vfocfbn t71;
        memset(&t71, 0, sizeof t71);
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t71 + 16), t68);
        gm_b0_1 t72 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t65, &t71, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t73 = F.l0;
    void * t74 = F.l1;
    gm_b0_1 t75 = gm_f_end_locals_acoq22l_sso7d0d((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t76 = (uint8_t)((((uint8_t *)&F.l10))[4] != 0);
    if (t76) {
        uint32_t t77 = GM_LD(uint32_t, ((uint8_t *)&F.l10));
        gm_l13 = t77;
    } else {
        gm_t88rcucg1b7uk t78 = gm_l2;
        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t78));
        goto gm_fdone;
    }
    {
        void * t79 = F.l0;
        uint32_t t80 = gm_l13;
        gm_tlg23kb3oj23s t81;
        gm_f_local_place_qnf3mb2((void *)&t81, t80);
        gm_t88rcucg1b7uk t82 = gm_l2;
        void * t83 = F.l1;
        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t83) + 24));
        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t79, &t81, t82, t84);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_conds_sqc7llk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint32_t a2) {
    struct gm_fr_conds_sqc7llk F;
    void * gm_l0; /* lw */
    gm_b16_8 gm_l1; /* cond */
    uint32_t gm_l2; /* fail */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_tlr9dp305htm7 gm_l5; /* c */
    void * gm_l6; /* b */
    void * gm_l8; /* pat */
    void * gm_l9; /* value */
    uint32_t gm_l11; /* l */
    GM_STACK_CHECK(&F, 1250u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tfonjjajjj3jq gm_l13;
    gm_b16_8 t10 = gm_l1;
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
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t14) + (uintptr_t)t16 * 24), 24);
                        {
                            {
                                uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                void * t19 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t19;
                                {
                                    void * t20 = gm_l0;
                                    void * t21 = gm_l6;
                                    gm_f_expr_tp86bm9((void *)&F.l7, (void *)NULL, cx, NULL, t20, t21);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t22 = gm_l0;
                                    uint32_t t23 = gm_l2;
                                    gm_t7b7esi3n9r90 t24 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l7));
                                    gm_tejc6vv5sqno9 t25;
                                    GM_ST(uint8_t, (uint8_t *)&t25 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t25 + 50, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t25 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t25 + 0), t24);
                                    GM_ST(uint8_t, ((uint8_t *)&t25 + 48), ((uint8_t)1));
                                    GM_ST(uint32_t, ((uint8_t *)&t25 + 52), t23);
                                    void * t26 = gm_l6;
                                    gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
                                    gm_t9i5p4vfocfbn t28;
                                    memset(&t28, 0, sizeof t28);
                                    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)31ULL));
                                    GM_ST(gm_tejc6vv5sqno9, ((uint8_t *)&t28 + 16), t25);
                                    gm_b0_1 t29 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t22, &t28, t27);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
                                if (!t31) {
                                    goto gm_lb8;
                                }
                                void * t32 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l8 = t32;
                                void * t33 = GM_LD(void *, ((((uint8_t *)&gm_l5) + 8) + 8));
                                gm_l9 = t33;
                                {
                                    void * t34 = gm_l0;
                                    void * t35 = gm_l9;
                                    gm_f_operand_place_cdle4ls((void *)&gm_l13, (void *)NULL, cx, NULL, t34, t35);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l13))[56] != 0);
                                if (t36) {
                                    memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l13), 56);
                                } else {
                                    {
                                        void * t37 = gm_l0;
                                        void * t38 = gm_l9;
                                        gm_f_escape_avsr9t6((void *)&F.l10, (void *)NULL, cx, NULL, t37, t38);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t39 = gm_l0;
                                    void * t40 = gm_l9;
                                    gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t40));
                                    uint32_t t42 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t39, t41);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l11 = t42;
                                    {
                                        void * t43 = gm_l0;
                                        uint32_t t44 = gm_l11;
                                        gm_tlg23kb3oj23s t45;
                                        gm_f_local_place_qnf3mb2((void *)&t45, t44);
                                        gm_t7b7esi3n9r90 t46 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l10));
                                        gm_t6fp3q71vjrmk t47;
                                        GM_ST(uint64_t, (uint8_t *)&t47 + 56, 0);
                                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t47 + 0), t45);
                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t47 + 64), t46);
                                        void * t48 = gm_l9;
                                        gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 72));
                                        gm_t9i5p4vfocfbn t50;
                                        memset(&t50, 0, sizeof t50);
                                        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)25ULL));
                                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t50 + 16), t47);
                                        gm_b0_1 t51 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t43, &t50, t49);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        void * t52 = gm_l0;
                                        void * t53 = gm_l8;
                                        uint32_t t54 = gm_l11;
                                        gm_tlg23kb3oj23s t55;
                                        gm_f_local_place_qnf3mb2((void *)&t55, t54);
                                        uint32_t t56 = gm_l2;
                                        gm_b0_1 t57 = gm_f_pattern_od1h9r0((void *)NULL, cx, NULL, t52, t53, &t55, t56);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb3;
                                }
                                {
                                    memmove(((uint8_t *)&F.l12), ((uint8_t *)&F.l12), 56);
                                }
                                {
                                    void * t58 = gm_l0;
                                    void * t59 = gm_l8;
                                    uint32_t t60 = gm_l2;
                                    gm_b0_1 t61 = gm_f_pattern_od1h9r0((void *)NULL, cx, NULL, t58, t59, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l12)), t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 278, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 277, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t62 = gm_l4;
            uint64_t t63 = (uint64_t)((uint64_t)t62 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t63;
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
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_else_expr_lrum9ir F;
    uint8_t gm_l4; /* is_result */
    uint32_t gm_l8; /* present */
    gm_b16_8 gm_l10; /* then */
    gm_b16_8 gm_l11; /* otherwise */
    GM_STACK_CHECK(&F, 1290u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_tlehlk3mrhb8h gm_l12;
    gm_tkn42u7na3t81 gm_l13;
    gm_tfonjjajjj3jq gm_l14;
    void * t5 = F.l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    F.l3 = t6;
    {
        void * t7 = F.l3;
        void * t8 = (void *)(((uint8_t *)t7) + 8);
        void * t9 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
        gm_f_kind_jcnt4hm((void *)&gm_l12, t8, GM_CONV(gm_csguankko4lmhd, t10));
    }
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)14ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 357, 18);
    }
gm_lb1:;
    void * t13 = F.l0;
    void * t14 = GM_LD(void *, ((uint8_t *)&F.l2));
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
    gm_tkn42u7na3t81 t16 = gm_f_payload_ty_gn5u4tt(t13, GM_CONV(gm_csguankko4lmhd, t15));
    gm_l13 = t16;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
    if (t17) {
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l13));
        F.l5 = t18;
    } else {
        void * t19 = F.l0;
        void * t20 = F.l1;
        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t21 = F.l0;
    void * t22 = F.l1;
    gm_t9805qtonbsag t23 = gm_f_result_for_6fafafc((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t23;
    {
        void * t24 = F.l0;
        void * t25 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_f_operand_place_cdle4ls((void *)&gm_l14, (void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l14))[56] != 0);
    if (t26) {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)&gm_l14), 56);
    } else {
        void * t27 = F.l0;
        void * t28 = F.l1;
        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t29 = F.l0;
    void * t30 = F.l3;
    void * t31 = (void *)(((uint8_t *)t30) + 8);
    gm_t88rcucg1b7uk t32 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t33 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t29, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t33;
    {
        void * t34 = F.l0;
        uint32_t t35 = gm_l8;
        uint8_t t36 = gm_l4;
        gm_tlg23kb3oj23s t37 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l7));
        gm_t3349g713hmcr t38;
        GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t38 + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 68, 0);
        GM_ST(uint32_t, ((uint8_t *)&t38 + 0), t35);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t38 + 8), t37);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 64), t36);
        void * t39 = F.l1;
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
        gm_t9i5p4vfocfbn t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)23ULL));
        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t41 + 16), t38);
        gm_b0_1 t42 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t34, &t41, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t43 = F.l0;
    void * t44 = GM_LD(void *, ((uint8_t *)&F.l2));
    gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
    uint64_t t46 = gm_f_payload_off_o6q9s7n((void *)NULL, cx, NULL, t43, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l9 = t46;
    void * t47 = F.l0;
    gm_closure t48 = ((gm_closure){(void *)gm_f_fn_iumtk37, (void *)&F.h, cx});
    gm_b16_8 t49 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t49;
    void * t50 = F.l0;
    gm_closure t51 = ((gm_closure){(void *)gm_f_fn_ebmvbun, (void *)&F.h, cx});
    gm_b16_8 t52 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t52;
    {
        void * t53 = F.l0;
        uint32_t t54 = gm_l8;
        gm_b16_8 t55 = gm_l10;
        gm_b16_8 t56 = gm_l11;
        gm_t7b7esi3n9r90 t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t57 + 16), t54);
        gm_t1s3s9ds8udn4 t58;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t58 + 0), t57);
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 48), t55);
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 64), t56);
        void * t59 = F.l1;
        gm_tl874t2atnlh3 t60 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t59) + 72));
        gm_t9i5p4vfocfbn t61;
        memset(&t61, 0, sizeof t61);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t61 + 16), t58);
        gm_b0_1 t62 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t53, &t61, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t63 = F.l0;
        gm_t9805qtonbsag t64 = F.l6;
        void * t65 = F.l1;
        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
        void * t67 = F.l1;
        gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t67) + 72));
        gm_f_read_result_8csahoh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t63, t64, t66, t68);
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
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_else_expr_lrum9ir F;
    uint8_t gm_l4; /* is_result */
    uint32_t gm_l8; /* present */
    gm_b16_8 gm_l10; /* then */
    gm_b16_8 gm_l11; /* otherwise */
    GM_STACK_CHECK(&F, 1290u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_tlehlk3mrhb8h gm_l12;
    gm_tkn42u7na3t81 gm_l13;
    gm_tfonjjajjj3jq gm_l14;
    void * t5 = F.l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    F.l3 = t6;
    {
        void * t7 = F.l3;
        void * t8 = (void *)(((uint8_t *)t7) + 8);
        void * t9 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
        gm_f_kind_jcnt4hm((void *)&gm_l12, t8, GM_CONV(gm_csguankko4lmhd, t10));
    }
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)14ULL));
            if (!t12) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 357, 18);
    }
gm_lb1:;
    void * t13 = F.l0;
    void * t14 = GM_LD(void *, ((uint8_t *)&F.l2));
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
    gm_tkn42u7na3t81 t16 = gm_f_payload_ty_gn5u4tt(t13, GM_CONV(gm_csguankko4lmhd, t15));
    gm_l13 = t16;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
    if (t17) {
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l13));
        F.l5 = t18;
    } else {
        void * t19 = F.l0;
        void * t20 = F.l1;
        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t21 = F.l0;
    void * t22 = F.l1;
    gm_t9805qtonbsag t23 = gm_f_result_for_6fafafc_sso7d0d((void *)NULL, cx, NULL, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t23;
    {
        void * t24 = F.l0;
        void * t25 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t24, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l14))[56] != 0);
    if (t26) {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)&gm_l14), 56);
    } else {
        void * t27 = F.l0;
        void * t28 = F.l1;
        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t29 = F.l0;
    void * t30 = F.l3;
    void * t31 = (void *)(((uint8_t *)t30) + 8);
    gm_t88rcucg1b7uk t32 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t33 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t29, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t33;
    {
        void * t34 = F.l0;
        uint32_t t35 = gm_l8;
        uint8_t t36 = gm_l4;
        gm_tlg23kb3oj23s t37 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l7));
        gm_t3349g713hmcr t38;
        GM_ST(uint32_t, (uint8_t *)&t38 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t38 + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 68, 0);
        GM_ST(uint32_t, ((uint8_t *)&t38 + 0), t35);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t38 + 8), t37);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 64), t36);
        void * t39 = F.l1;
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
        gm_t9i5p4vfocfbn t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)23ULL));
        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t41 + 16), t38);
        gm_b0_1 t42 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t34, &t41, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t43 = F.l0;
    void * t44 = GM_LD(void *, ((uint8_t *)&F.l2));
    gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
    uint64_t t46 = gm_f_payload_off_o6q9s7n_sso7d0d((void *)NULL, cx, NULL, t43, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l9 = t46;
    void * t47 = F.l0;
    gm_closure t48 = ((gm_closure){(void *)gm_f_fn_iumtk37, (void *)&F.h, cx});
    gm_b16_8 t49 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t49;
    void * t50 = F.l0;
    gm_closure t51 = ((gm_closure){(void *)gm_f_fn_ebmvbun, (void *)&F.h, cx});
    gm_b16_8 t52 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t50, t51);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t52;
    {
        void * t53 = F.l0;
        uint32_t t54 = gm_l8;
        gm_b16_8 t55 = gm_l10;
        gm_b16_8 t56 = gm_l11;
        gm_t7b7esi3n9r90 t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t57 + 16), t54);
        gm_t1s3s9ds8udn4 t58;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t58 + 0), t57);
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 48), t55);
        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 64), t56);
        void * t59 = F.l1;
        gm_tl874t2atnlh3 t60 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t59) + 72));
        gm_t9i5p4vfocfbn t61;
        memset(&t61, 0, sizeof t61);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t61 + 16), t58);
        gm_b0_1 t62 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t53, &t61, t60);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t63 = F.l0;
        gm_t9805qtonbsag t64 = F.l6;
        void * t65 = F.l1;
        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
        void * t67 = F.l1;
        gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t67) + 72));
        gm_f_read_result_8csahoh_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t63, t64, t66, t68);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_conds_gcturkb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_end_conds_gcturkb F;
    void * gm_l0; /* lw */
    gm_b16_8 gm_l1; /* cond */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tlr9dp305htm7 gm_l4; /* c */
    void * gm_l5; /* pat */
    GM_STACK_CHECK(&F, 179u);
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
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t13) + (uintptr_t)t15 * 24), 24);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                void * t18 = GM_LD(void *, (((uint8_t *)&gm_l4) + 8));
                                gm_l5 = t18;
                                void * t19 = gm_l0;
                                void * t20 = gm_l5;
                                gm_b0_1 t21 = gm_f_end_pattern_7idfg59((void *)NULL, cx, NULL, t19, t20);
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
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 63, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t22 = gm_l3;
            uint64_t t23 = (uint64_t)((uint64_t)t22 + (uint64_t)((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_local_o1o9k5f(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_end_local_o1o9k5f F;
    void * gm_l0; /* lw */
    uint32_t gm_l1; /* l */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 535u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    gm_tdgfduqjheqdm gm_l5;
    gm_b16_8 gm_l6;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 72));
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s6bmkes68nfio));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(4));
    uint8_t t7 = (!gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
    if (t7) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t8 = gm_l0;
        gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 96));
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        uint8_t t11 = gm_f_leaves_2uhc28a(t10);
        gm_l4 = t11;
    }
    uint8_t t12 = gm_l4;
    if (t12) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = gm_l0;
        uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t15) + 8));
        gm_f_def_of_m512sbu((void *)&gm_l5, t14, t16);
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 24));
        gm_l6 = t17;
        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint32_t t20 = gm_l1;
        if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_src273937kcgkuc, 71, 61);
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)t20 * 40));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s1f440st4mnkp));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(1));
        uint8_t t23 = gm_f_starts_with_6vvt01e(t21, t22);
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t25 = gm_l0;
    uint32_t t26 = gm_l1;
    gm_tl874t2atnlh3 t27 = gm_l2;
    gm_t9i5p4vfocfbn t28;
    memset(&t28, 0, sizeof t28);
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)42ULL));
    GM_ST(uint32_t, ((uint8_t *)&t28 + 16), t26);
    gm_b0_1 t29 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t25, &t28, t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_local_o1o9k5f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_end_local_o1o9k5f F;
    void * gm_l0; /* lw */
    uint32_t gm_l1; /* l */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 535u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    gm_tdgfduqjheqdm gm_l5;
    gm_b16_8 gm_l6;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 72));
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_s6bmkes68nfio));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(4));
    uint8_t t7 = (!gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
    if (t7) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t8 = gm_l0;
        gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t8) + 96));
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        uint8_t t11 = gm_f_leaves_2uhc28a(t10);
        gm_l4 = t11;
    }
    uint8_t t12 = gm_l4;
    if (t12) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, ((uint8_t *)t13));
        void * t15 = gm_l0;
        uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t15) + 8));
        gm_f_def_of_m512sbu((void *)&gm_l5, t14, t16);
        gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 24));
        gm_l6 = t17;
        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l6));
        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint32_t t20 = gm_l1;
        if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_src273937kcgkuc, 71, 61);
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)t18) + (uintptr_t)t20 * 40));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s1f440st4mnkp));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(1));
        uint8_t t23 = gm_f_starts_with_6vvt01e(t21, t22);
        gm_l3 = t23;
    }
    uint8_t t24 = gm_l3;
    if (t24) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t25 = gm_l0;
    uint32_t t26 = gm_l1;
    gm_tl874t2atnlh3 t27 = gm_l2;
    gm_t9i5p4vfocfbn t28;
    memset(&t28, 0, sizeof t28);
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)42ULL));
    GM_ST(uint32_t, ((uint8_t *)&t28 + 16), t26);
    gm_b0_1 t29 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t25, &t28, t27);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_locals_acoq22l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_end_locals_acoq22l F;
    void * gm_l0; /* lw */
    void * gm_l1; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_trcmmd12cefb1 gm_l4; /* st */
    uint32_t gm_l5; /* l */
    gm_b16_8 gm_l6; /* ls */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t9805qtonbsag gm_l9; /* x */
    uint32_t gm_l10; /* l */
    GM_STACK_CHECK(&F, 383u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l1;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t23) + (uintptr_t)t25 * 32), 32);
                        {
                            {
                                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
                                gm_l5 = t28;
                                void * t29 = gm_l0;
                                uint32_t t30 = gm_l5;
                                void * t31 = gm_l1;
                                gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 24));
                                gm_b0_1 t33 = gm_f_end_local_o1o9k5f((void *)NULL, cx, NULL, t29, t30, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)1ULL));
                                if (!t35) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                                gm_l6 = t36;
                                gm_b16_8 t37 = gm_l6;
                                gm_l7 = t37;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t38 = gm_l8;
                                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t40 = (t38 < t39);
                                        if (!t40) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t43 = gm_l8;
                                            {
                                                {
                                                    gm_t9805qtonbsag t44 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t41) + (uintptr_t)t43 * 8));
                                                    gm_l9 = t44;
                                                    {
                                                        {
                                                            uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                                                            if (!t45) {
                                                                goto gm_lb15;
                                                            }
                                                            uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                                            gm_l10 = t46;
                                                            void * t47 = gm_l0;
                                                            uint32_t t48 = gm_l10;
                                                            void * t49 = gm_l1;
                                                            gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + 24));
                                                            gm_b0_1 t51 = gm_f_end_local_o1o9k5f((void *)NULL, cx, NULL, t47, t48, t50);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb14;
                                                        }
gm_lb15:;
                                                    }
gm_lb14:;
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 40, 33);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t52 = gm_l8;
                                        uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t53;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                goto gm_lb6;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 38, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 37, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t54 = gm_l3;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t55;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_end_locals_acoq22l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_end_locals_acoq22l F;
    void * gm_l0; /* lw */
    void * gm_l1; /* b */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_trcmmd12cefb1 gm_l4; /* st */
    uint32_t gm_l5; /* l */
    gm_b16_8 gm_l6; /* ls */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_t9805qtonbsag gm_l9; /* x */
    uint32_t gm_l10; /* l */
    GM_STACK_CHECK(&F, 383u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t18 = gm_l1;
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)t18));
    gm_l2 = t19;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t20 = gm_l3;
            uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t22 = (t20 < t21);
            if (!t22) {
                goto gm_lb1;
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t25 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t23) + (uintptr_t)t25 * 32), 32);
                        {
                            {
                                uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t27 = (uint8_t)(t26 == ((uint8_t)0ULL));
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 8));
                                gm_l5 = t28;
                                void * t29 = gm_l0;
                                uint32_t t30 = gm_l5;
                                void * t31 = gm_l1;
                                gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 24));
                                gm_b0_1 t33 = gm_f_end_local_o1o9k5f_sso7d0d((void *)NULL, cx, NULL, t29, t30, t32);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                uint8_t t35 = (uint8_t)(t34 == ((uint8_t)1ULL));
                                if (!t35) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
                                gm_l6 = t36;
                                gm_b16_8 t37 = gm_l6;
                                gm_l7 = t37;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t38 = gm_l8;
                                        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t40 = (t38 < t39);
                                        if (!t40) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t43 = gm_l8;
                                            {
                                                {
                                                    gm_t9805qtonbsag t44 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t41) + (uintptr_t)t43 * 8));
                                                    gm_l9 = t44;
                                                    {
                                                        {
                                                            uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                                                            if (!t45) {
                                                                goto gm_lb15;
                                                            }
                                                            uint32_t t46 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                                                            gm_l10 = t46;
                                                            void * t47 = gm_l0;
                                                            uint32_t t48 = gm_l10;
                                                            void * t49 = gm_l1;
                                                            gm_tl874t2atnlh3 t50 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t49) + 24));
                                                            gm_b0_1 t51 = gm_f_end_local_o1o9k5f_sso7d0d((void *)NULL, cx, NULL, t47, t48, t50);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb14;
                                                        }
gm_lb15:;
                                                    }
gm_lb14:;
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 40, 33);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t52 = gm_l8;
                                        uint64_t t53 = (uint64_t)((uint64_t)t52 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t53;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                goto gm_lb6;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 38, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 37, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t54 = gm_l3;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t55;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_end_pattern_7idfg59(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_end_pattern_7idfg59 F;
    void * gm_l0; /* lw */
    void * gm_l1; /* pat */
    uint32_t gm_l2; /* l */
    void * gm_l3; /* p */
    void * gm_l4; /* p */
    void * gm_l5; /* p */
    void * gm_l6; /* payload */
    void * gm_l7; /* p */
    gm_b16_8 gm_l8; /* fs */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_ttggq7ng4kp3p gm_l11; /* f */
    gm_b16_8 gm_l12; /* ps */
    GM_STACK_CHECK(&F, 440u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t25 = gm_l1;
    {
        {
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)1ULL));
            if (!t27) {
                goto gm_lb2;
            }
            uint32_t t28 = GM_LD(uint32_t, ((((uint8_t *)t25) + 8) + 8));
            gm_l2 = t28;
            void * t29 = gm_l0;
            uint32_t t30 = gm_l2;
            void * t31 = gm_l1;
            gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 120));
            gm_b0_1 t33 = gm_f_end_local_o1o9k5f((void *)NULL, cx, NULL, t29, t30, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t34 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
                    uint8_t t35 = (uint8_t)(t34 == ((uint8_t)5ULL));
                    if (!t35) {
                        goto gm_lb5;
                    }
                    void * t36 = GM_LD(void *, ((((uint8_t *)t25) + 8) + 8));
                    gm_l3 = t36;
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
                    uint8_t t38 = (uint8_t)(t37 == ((uint8_t)6ULL));
                    if (!t38) {
                        goto gm_lb6;
                    }
                    void * t39 = GM_LD(void *, ((((uint8_t *)t25) + 8) + 8));
                    gm_l3 = t39;
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)7ULL));
                    if (!t41) {
                        goto gm_lb7;
                    }
                    void * t42 = GM_LD(void *, ((((uint8_t *)t25) + 8) + 8));
                    gm_l3 = t42;
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            void * t43 = gm_l0;
            void * t44 = gm_l3;
            gm_b0_1 t45 = gm_f_end_pattern_7idfg59((void *)NULL, cx, NULL, t43, t44);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
            if (!t47) {
                goto gm_lb8;
            }
            void * t48 = GM_LD(void *, (((((uint8_t *)t25) + 8) + 8) + 8));
            gm_l6 = t48;
            {
                {
                    uint8_t t49 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
                    if (!t49) {
                        goto gm_lb10;
                    }
                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    gm_l7 = t50;
                    void * t51 = gm_l0;
                    void * t52 = gm_l7;
                    gm_b0_1 t53 = gm_f_end_pattern_7idfg59((void *)NULL, cx, NULL, t51, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb9;
                }
gm_lb10:;
            }
gm_lb9:;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)9ULL));
            if (!t55) {
                goto gm_lb11;
            }
            gm_b16_8 t56 = GM_LD(gm_b16_8, ((((uint8_t *)t25) + 8) + 8));
            gm_l8 = t56;
            gm_b16_8 t57 = gm_l8;
            gm_l9 = t57;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t58 = gm_l10;
                    uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t60 = (t58 < t59);
                    if (!t60) {
                        goto gm_lb12;
                    }
                    {
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t63 = gm_l10;
                        {
                            {
                                gm_ttggq7ng4kp3p t64 = GM_LD(gm_ttggq7ng4kp3p, (((uint8_t *)t61) + (uintptr_t)t63 * 16));
                                gm_l11 = t64;
                                void * t65 = gm_l0;
                                void * t66 = GM_LD(void *, (((uint8_t *)&gm_l11) + 8));
                                gm_b0_1 t67 = gm_f_end_pattern_7idfg59((void *)NULL, cx, NULL, t65, t66);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb15;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 54, 24);
                        }
gm_lb15:;
                    }
gm_lb14:;
                    uint64_t t68 = gm_l10;
                    uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t69;
                }
            }
gm_lb12:;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)10ULL));
            if (!t71) {
                goto gm_lb17;
            }
            gm_b16_8 t72 = GM_LD(gm_b16_8, ((((uint8_t *)t25) + 8) + 8));
            gm_l12 = t72;
            void * t73 = gm_l0;
            void * t74 = GM_LD(void *, ((uint8_t *)&gm_l12));
            uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t75, gm_src273937kcgkuc, 56, 35);
            void * t76 = GM_LD(void *, (((uint8_t *)t74) + (uintptr_t)((uint64_t)0ULL) * 8));
            gm_b0_1 t77 = gm_f_end_pattern_7idfg59((void *)NULL, cx, NULL, t73, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb17:;
        {
            {
                {
                    uint8_t t78 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
                    uint8_t t79 = (uint8_t)(t78 == ((uint8_t)0ULL));
                    if (!t79) {
                        goto gm_lb20;
                    }
                    goto gm_lb19;
                }
gm_lb20:;
                {
                    uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)2ULL));
                    if (!t81) {
                        goto gm_lb21;
                    }
                    goto gm_lb19;
                }
gm_lb21:;
                {
                    uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)3ULL));
                    if (!t83) {
                        goto gm_lb22;
                    }
                    goto gm_lb19;
                }
gm_lb22:;
                {
                    uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t25) + 8) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)4ULL));
                    if (!t85) {
                        goto gm_lb23;
                    }
                    goto gm_lb19;
                }
gm_lb23:;
                goto gm_lb18;
            }
gm_lb19:;
            goto gm_lb1;
        }
gm_lb18:;
        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 50, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_escape_stmt_g02tr5c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_escape_stmt_g02tr5c F;
    void * gm_l0; /* lw */
    void * gm_l1; /* st */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l4; /* b */
    void * gm_l5; /* e */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ir0h3tc_2((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        void * t4 = gm_l1;
        gm_b0_1 t5 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t3, &(*(gm_trcmmd12cefb1 *)((uint8_t *)t4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t7 = gm_l2;
        gm_tgabaikr08mjg t8;
        GM_ST(uint32_t, (uint8_t *)&t8 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t6);
        GM_ST(void *, ((uint8_t *)&t8 + 16), ((void *)0));
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t8 + 24), t7);
        void * t9 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t8, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kurhtg5s6of)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t9;
    }
    {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = (void *)(((uint8_t *)t11) + 8);
        gm_t88rcucg1b7uk t13 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l4;
        gm_tl874t2atnlh3 t15 = gm_l2;
        gm_t2utdmquh0c0o t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)47ULL));
        GM_ST(void *, ((uint8_t *)&t16 + 8), t14);
        void * t17 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t13, &t16, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t17;
    }
    {
        void * t18 = gm_l0;
        void * t19 = gm_l5;
        gm_t7b7esi3n9r90 t20;
        gm_f_escape_avsr9t6((void *)&t20, (void *)NULL, cx, NULL, t18, t19);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_escape_stmt_g02tr5c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_escape_stmt_g02tr5c F;
    void * gm_l0; /* lw */
    void * gm_l1; /* st */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l4; /* b */
    void * gm_l5; /* e */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l3);
        void * t4 = gm_l1;
        gm_b0_1 t5 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_trcmmd12cefb1 *)((uint8_t *)t4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t7 = gm_l2;
        gm_tgabaikr08mjg t8;
        GM_ST(uint32_t, (uint8_t *)&t8 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t6);
        GM_ST(void *, ((uint8_t *)&t8 + 16), ((void *)0));
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t8 + 24), t7);
        void * t9 = gm_f_new_dsbahke_sso7d0d((void *)NULL, cx, NULL, &t8, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kurhtg5s6of)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t9;
    }
    {
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = (void *)(((uint8_t *)t11) + 8);
        gm_t88rcucg1b7uk t13 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l4;
        gm_tl874t2atnlh3 t15 = gm_l2;
        gm_t2utdmquh0c0o t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)47ULL));
        GM_ST(void *, ((uint8_t *)&t16 + 8), t14);
        void * t17 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t13, &t16, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t17;
    }
    {
        void * t18 = gm_l0;
        void * t19 = gm_l5;
        gm_t7b7esi3n9r90 t20;
        gm_f_escape_avsr9t6_sso7d0d((void *)&t20, (void *)NULL, cx, NULL, t18, t19);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_0eclt0h(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_114lrf9(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_114lrf9 F;
    uint32_t gm_l1; /* d */
    gm_t88rcucg1b7uk gm_l2; /* err */
    uint32_t gm_l4; /* variant */
    gm_t88rcucg1b7uk gm_l5; /* ferr */
    uint32_t gm_l6; /* lifted */
    uint32_t gm_l7; /* d */
    GM_STACK_CHECK(&F, 2111u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf8kfhcnval78 gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    gm_tbccvikg6b96e gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l6));
    uint8_t t11 = (uint8_t)!t10;
    if (t11) {
        {
            {
                {
                    void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
                    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l5));
                    gm_f_word_1sfojus((void *)&gm_l8, (void *)NULL, cx, NULL, t12, t13, ((uint64_t)0ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l8))[48] != 0);
                if (!t14) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l0), ((uint8_t *)&gm_l8), 48);
                }
                {
                    gm_closure t15 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l10));
                    gm_closure t16 = t15;
                    gm_node *ccx17 = t16.cx;
                    void * t18 = t16.code;
                    gm_b0_1 t19;
                    if (GM_PTR_TAGGED(t18)) {
                        ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t18))((*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l0)));
                    } else {
                        t19 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t18)(t16.env, ccx17, NULL, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l0)));
                    }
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
        void * t20 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
        gm_t88rcucg1b7uk t21 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l5));
        uint32_t t22 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l1 = t22;
        {
            void * t23 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
            uint32_t t24 = gm_l1;
            gm_tf8kfhcnval78 t25;
            memset(&t25, 0, sizeof t25);
            gm_t9qkh0rsooc8d t26;
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
            gm_tg85uffmq8b38 t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
            GM_ST(uint64_t, (uint8_t *)&t27 + 8, 0);
            GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t24);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t27 + 4), t26);
            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t27 + 16), t25);
            void * t28 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l1));
            gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 72));
            gm_t9i5p4vfocfbn t30;
            memset(&t30, 0, sizeof t30);
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)15ULL));
            GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t30 + 16), t27);
            gm_b0_1 t31 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t23, &t30, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_closure t32 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l10));
            uint32_t t33 = gm_l1;
            gm_t7b7esi3n9r90 t34;
            memset(&t34, 0, sizeof t34);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t34 + 16), t33);
            gm_closure t35 = t32;
            gm_node *ccx36 = t35.cx;
            void * t37 = t35.code;
            gm_b0_1 t38;
            if (GM_PTR_TAGGED(t37)) {
                ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t37))(t34);
            } else {
                t38 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t37)(t35.env, ccx36, NULL, &t34);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l3));
                void * t40 = (void *)(((uint8_t *)t39) + 8);
                void * t41 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l2));
                gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t41));
                gm_f_kind_jcnt4hm((void *)&gm_l9, t40, GM_CONV(gm_csguankko4lmhd, t42));
            }
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)14ULL));
            if (!t44) {
                goto gm_lb4;
            }
            gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l9) + 8));
            gm_l2 = t45;
            {
                gm_t88rcucg1b7uk t46 = gm_l2;
                memset(&F.l3, 0, sizeof F.l3);
                GM_ST(uint8_t, ((uint8_t *)&F.l3 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l3 + 16), t46);
            }
            {
                void * t47 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l3));
                gm_t88rcucg1b7uk t48 = gm_l2;
                gm_f_layout_a5ovnrm((void *)&gm_l10, (void *)NULL, cx, NULL, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
            uint8_t t50 = (t49 > ((uint64_t)0ULL));
            if (t50) {
                void * t51 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
                uint64_t t52 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l9));
                gm_t88rcucg1b7uk t53 = gm_l2;
                gm_tlcm4lvu3g1a8 t54;
                GM_ST(uint32_t, (uint8_t *)&t54 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t54 + 0), t52);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t54 + 8), t53);
                gm_tfqmtuprvunod t55;
                memset(&t55, 0, sizeof t55);
                GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)4ULL));
                GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t55 + 16), t54);
                gm_tlg23kb3oj23s t56;
                gm_f_project_6hpd48e((void *)&t56, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l7)), &t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t57 = gm_l2;
                void * t58 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l1));
                gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t58) + 72));
                gm_f_load_go4fgkp((void *)&F.l3, (void *)NULL, cx, NULL, t51, &t56, t57, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t60 = (uint8_t)(((((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l2) + 8))[4] != 0);
                    if (!t60) {
                        goto gm_lb6;
                    }
                    uint32_t t61 = GM_LD(uint32_t, (((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l2) + 8));
                    gm_l4 = t61;
                    {
                        {
                            {
                                void * t62 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l3));
                                void * t63 = (void *)(((uint8_t *)t62) + 8);
                                gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l5));
                                gm_f_kind_jcnt4hm((void *)&gm_l11, t63, GM_CONV(gm_csguankko4lmhd, t64));
                            }
                            uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)14ULL));
                            if (!t66) {
                                goto gm_lb8;
                            }
                            gm_t88rcucg1b7uk t67 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l11) + 8));
                            gm_l5 = t67;
                            void * t68 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
                            gm_t88rcucg1b7uk t69 = gm_l5;
                            uint32_t t70 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t68, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l6 = t70;
                            {
                                void * t71 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
                                uint32_t t72 = gm_l6;
                                uint32_t t73 = gm_l4;
                                gm_t7b7esi3n9r90 t74 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l3));
                                gm_tf8kfhcnval78 t75;
                                GM_ST(uint8_t, (uint8_t *)&t75 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t75 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t75 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&t75 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t75), t74);
                                ((uint8_t *)&t75)[48] = 1;
                                gm_tvv8lnu6a3ppj t76;
                                GM_ST(uint64_t, (uint8_t *)&t76 + 8, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t76 + 0), t72);
                                GM_ST(uint32_t, ((uint8_t *)&t76 + 4), t73);
                                GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t76 + 16), t75);
                                void * t77 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l1));
                                gm_tl874t2atnlh3 t78 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t77) + 72));
                                gm_t9i5p4vfocfbn t79;
                                memset(&t79, 0, sizeof t79);
                                GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)14ULL));
                                GM_ST(gm_tvv8lnu6a3ppj, ((uint8_t *)&t79 + 16), t76);
                                gm_b0_1 t80 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t71, &t79, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                uint32_t t81 = gm_l6;
                                memset(&F.l3, 0, sizeof F.l3);
                                GM_ST(uint8_t, ((uint8_t *)&F.l3 + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&F.l3 + 16), t81);
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb7:;
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
            void * t82 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l5));
            uint32_t t84 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t82, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t84;
            {
                void * t85 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
                uint32_t t86 = gm_l7;
                gm_t7b7esi3n9r90 t87 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l3));
                gm_tf8kfhcnval78 t88;
                GM_ST(uint8_t, (uint8_t *)&t88 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t88 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&t88 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&t88 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t88), t87);
                ((uint8_t *)&t88)[48] = 1;
                gm_t9qkh0rsooc8d t89;
                GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)3ULL));
                gm_tg85uffmq8b38 t90;
                GM_ST(uint8_t, (uint8_t *)&t90 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t90 + 6, 0);
                GM_ST(uint64_t, (uint8_t *)&t90 + 8, 0);
                GM_ST(uint32_t, ((uint8_t *)&t90 + 0), t86);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t90 + 4), t89);
                GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t90 + 16), t88);
                void * t91 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l1));
                gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t91) + 72));
                gm_t9i5p4vfocfbn t93;
                memset(&t93, 0, sizeof t93);
                GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)15ULL));
                GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t93 + 16), t90);
                gm_b0_1 t94 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t85, &t93, t92);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_closure t95 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l10));
                uint32_t t96 = gm_l7;
                gm_t7b7esi3n9r90 t97;
                memset(&t97, 0, sizeof t97);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t97 + 16), t96);
                gm_closure t98 = t95;
                gm_node *ccx99 = t98.cx;
                void * t100 = t98.code;
                gm_b0_1 t101;
                if (GM_PTR_TAGGED(t100)) {
                    ((void (*)(gm_t7b7esi3n9r90))GM_PTR_UNTAG(t100))(t97);
                } else {
                    t101 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, const void *))t100)(t98.env, ccx99, NULL, &t97);
                }
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_3m7ln85(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_3m7ln85 F;
    gm_b16_8 gm_l0; /* inner */
    void * gm_l1; /* el */
    GM_STACK_CHECK(&F, 385u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l0));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_7g41293, (void *)&F.h, cx});
    gm_b16_8 t6 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l0 = t6;
    {
        void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l0));
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l9));
        gm_b16_8 t9 = gm_l0;
        gm_tiilmfd16v3fc t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t10 + 0), t8);
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 8), t9);
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 72));
        gm_t9i5p4vfocfbn t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t13 + 16), t10);
        gm_b0_1 t14 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t7, &t13, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t15 = (uint8_t)(GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l2) + 24)) != 0);
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l2) + 24));
            gm_l1 = t16;
            void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l0));
            gm_t9805qtonbsag t18 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)((&F.h)->up))->l3));
            void * t19 = gm_l1;
            gm_b0_1 t20 = gm_f_store_result_fiq5f1j((void *)NULL, cx, NULL, t17, t18, t19);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7g41293(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_7g41293 F;
    GM_STACK_CHECK(&F, 350u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l2));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l9));
    gm_b0_1 t5 = gm_f_conds_sqc7llk((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l0));
    gm_t9805qtonbsag t7 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l3));
    void * t8 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l2) + 16));
    gm_b0_1 t9 = gm_f_store_result_fiq5f1j((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l0));
    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l2));
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
    gm_b0_1 t13 = gm_f_end_conds_gcturkb((void *)NULL, cx, NULL, t10, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l0));
    void * t15 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l2) + 16));
    uint8_t t16 = gm_f_diverges_p3okmol(t14, t15);
    uint8_t t17 = (uint8_t)!t16;
    if (t17) {
        void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l0));
        uint32_t t19 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l8));
        void * t20 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_if_expr_bsdi44h *)(((&F.h)->up)->up))->l2) + 16));
        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
        gm_t9i5p4vfocfbn t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)30ULL));
        GM_ST(uint32_t, ((uint8_t *)&t22 + 16), t19);
        gm_b0_1 t23 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t18, &t22, t21);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_98dbrnh(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_98dbrnh F;
    gm_b16_8 gm_l0; /* looped */
    GM_STACK_CHECK(&F, 344u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)((&F.h)->up))->l0));
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_tvtdvh1, (void *)&F.h, cx});
    gm_b16_8 t4 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l0 = t4;
    {
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)((&F.h)->up))->l0));
        uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)((&F.h)->up))->l5));
        gm_b16_8 t7 = gm_l0;
        gm_tiilmfd16v3fc t8;
        GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t8 + 0), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 8), t7);
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 72));
        gm_t9i5p4vfocfbn t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)28ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t11 + 16), t8);
        gm_b0_1 t12 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t5, &t11, t10);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_e2gqq97(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ebmvbun(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_ebmvbun F;
    uint32_t gm_l0; /* c */
    gm_t88rcucg1b7uk gm_l1; /* err */
    uint32_t gm_l3; /* c */
    GM_STACK_CHECK(&F, 873u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tlehlk3mrhb8h gm_l4;
    gm_tbccvikg6b96e gm_l5;
    {
        {
            uint8_t t8 = (uint8_t)(((((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l2) + 8))[4] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l2) + 8));
            gm_l0 = t9;
            {
                {
                    {
                        void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l3));
                        void * t11 = (void *)(((uint8_t *)t10) + 8);
                        void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l2));
                        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
                        gm_f_kind_jcnt4hm((void *)&gm_l4, t11, GM_CONV(gm_csguankko4lmhd, t13));
                    }
                    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t15 = (uint8_t)(t14 == ((uint8_t)14ULL));
                    if (!t15) {
                        goto gm_lb4;
                    }
                    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l4) + 8));
                    gm_l1 = t16;
                    {
                        void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l3));
                        gm_t88rcucg1b7uk t18 = gm_l1;
                        gm_f_layout_a5ovnrm((void *)&gm_l5, (void *)NULL, cx, NULL, t17, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t19 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
                    uint8_t t20 = (t19 > ((uint64_t)0ULL));
                    if (t20) {
                        {
                            void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
                            uint64_t t22 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l9));
                            gm_t88rcucg1b7uk t23 = gm_l1;
                            gm_tlcm4lvu3g1a8 t24;
                            GM_ST(uint32_t, (uint8_t *)&t24 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t24 + 0), t22);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t24 + 8), t23);
                            gm_tfqmtuprvunod t25;
                            memset(&t25, 0, sizeof t25);
                            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t25 + 16), t24);
                            gm_tlg23kb3oj23s t26;
                            gm_f_project_6hpd48e((void *)&t26, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l7)), &t25);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t27 = gm_l1;
                            void * t28 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
                            gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 72));
                            gm_f_load_go4fgkp((void *)&F.l2, (void *)NULL, cx, NULL, t21, &t26, t27, t29);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t30 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
                            uint32_t t31 = gm_l0;
                            gm_tlg23kb3oj23s t32;
                            gm_f_local_place_qnf3mb2((void *)&t32, t31);
                            gm_t7b7esi3n9r90 t33 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
                            gm_t6fp3q71vjrmk t34;
                            GM_ST(uint64_t, (uint8_t *)&t34 + 56, 0);
                            GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t34 + 0), t32);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t34 + 64), t33);
                            void * t35 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
                            gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 72));
                            gm_t9i5p4vfocfbn t37;
                            memset(&t37, 0, sizeof t37);
                            GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)25ULL));
                            GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t37 + 16), t34);
                            gm_b0_1 t38 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t30, &t37, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t39 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
    gm_t9805qtonbsag t40 = GM_LD(gm_t9805qtonbsag, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l6));
    void * t41 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l2) + 16));
    gm_b0_1 t42 = gm_f_store_result_fiq5f1j((void *)NULL, cx, NULL, t39, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t43 = (uint8_t)(((((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l2) + 8))[4] != 0);
            if (!t43) {
                goto gm_lb6;
            }
            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l2) + 8));
            gm_l3 = t44;
            void * t45 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
            uint32_t t46 = gm_l3;
            void * t47 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
            gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
            gm_b0_1 t49 = gm_f_end_local_o1o9k5f((void *)NULL, cx, NULL, t45, t46, t48);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_hhe3nbn(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_iumtk37(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_iumtk37 F;
    uint32_t gm_l0; /* r */
    uint32_t gm_l3; /* w */
    GM_STACK_CHECK(&F, 1938u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbccvikg6b96e gm_l4;
    gm_t9qkh0rsooc8d gm_l5;
    uint8_t gm_l6;
    gm_tlehlk3mrhb8h gm_l7;
    gm_tbccvikg6b96e gm_l8;
    uint8_t t7 = (uint8_t)((((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l6))[4] != 0);
    if (t7) {
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l6));
        gm_l0 = t8;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
            void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l2));
            gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t11));
            uint8_t t13 = (gm_eq9m6mvtmgde(((uint8_t *)&t10), ((uint8_t *)&t12)));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
            gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
            gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l5));
            uint8_t t17 = (!gm_eq9m6mvtmgde(((uint8_t *)&t15), ((uint8_t *)&t16)));
            if (!t17) {
                goto gm_lb2;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
                void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
                gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t19));
                void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
                gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 72));
                gm_tlg23kb3oj23s t23 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l7));
                gm_f_load_go4fgkp((void *)&F.l1, (void *)NULL, cx, NULL, t18, &t23, t20, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
                uint32_t t25 = gm_l0;
                gm_tlg23kb3oj23s t26;
                gm_f_local_place_qnf3mb2((void *)&t26, t25);
                gm_t7b7esi3n9r90 t27 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l1));
                gm_t6fp3q71vjrmk t28;
                GM_ST(uint64_t, (uint8_t *)&t28 + 56, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t28 + 0), t26);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t28 + 64), t27);
                void * t29 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
                gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 72));
                gm_t9i5p4vfocfbn t31;
                memset(&t31, 0, sizeof t31);
                GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)25ULL));
                GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t31 + 16), t28);
                gm_b0_1 t32 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t24, &t31, t30);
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
    {
        gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l5));
        memset(&F.l2, 0, sizeof F.l2);
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l2 + 16), t33);
    }
    {
        void * t34 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l3));
        gm_t88rcucg1b7uk t35 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l5));
        gm_f_layout_a5ovnrm((void *)&gm_l4, (void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint8_t t37 = (t36 > ((uint64_t)0ULL));
    if (t37) {
        void * t38 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
        uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l9));
        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l5));
        gm_tlcm4lvu3g1a8 t41;
        GM_ST(uint32_t, (uint8_t *)&t41 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t41 + 0), t39);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 8), t40);
        gm_tfqmtuprvunod t42;
        memset(&t42, 0, sizeof t42);
        GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)4ULL));
        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t42 + 16), t41);
        gm_tlg23kb3oj23s t43;
        gm_f_project_6hpd48e((void *)&t43, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l7)), &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l5));
        void * t45 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t45) + 72));
        gm_f_load_go4fgkp((void *)&F.l2, (void *)NULL, cx, NULL, t38, &t43, t44, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t47 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l5));
    uint8_t t50 = (!gm_eq9m6mvtmgde(((uint8_t *)&t48), ((uint8_t *)&t49)));
    if (t50) {
        void * t51 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
        void * t52 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
        uint32_t t54 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t51, t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t54;
        {
            void * t55 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
            uint32_t t56 = gm_l3;
            void * t57 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l3));
            void * t58 = (void *)(((uint8_t *)t57) + 8);
            void * t59 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
            gm_t88rcucg1b7uk t60 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t59));
            gm_f_kind_jcnt4hm((void *)&gm_l7, t58, GM_CONV(gm_csguankko4lmhd, t60));
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)13ULL));
                    if (!t62) {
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
                gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 378, 33);
            }
gm_lb3:;
            uint8_t t63 = gm_l6;
            if (t63) {
                gm_t9qkh0rsooc8d t64;
                GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)1ULL));
                gm_l5 = t64;
            } else {
                gm_t9qkh0rsooc8d t65;
                GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)2ULL));
                gm_l5 = t65;
            }
            gm_t9qkh0rsooc8d t66 = gm_l5;
            gm_t7b7esi3n9r90 t67 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
            gm_tf8kfhcnval78 t68;
            GM_ST(uint8_t, (uint8_t *)&t68 + 49, 0);
            GM_ST(uint16_t, (uint8_t *)&t68 + 50, 0);
            GM_ST(uint32_t, (uint8_t *)&t68 + 52, 0);
            GM_ST(uint64_t, (uint8_t *)&t68 + 56, 0);
            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t68), t67);
            ((uint8_t *)&t68)[48] = 1;
            gm_tg85uffmq8b38 t69;
            GM_ST(uint8_t, (uint8_t *)&t69 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t69 + 6, 0);
            GM_ST(uint64_t, (uint8_t *)&t69 + 8, 0);
            GM_ST(uint32_t, ((uint8_t *)&t69 + 0), t56);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t69 + 4), t66);
            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t69 + 16), t68);
            void * t70 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
            gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t70) + 72));
            gm_t9i5p4vfocfbn t72;
            memset(&t72, 0, sizeof t72);
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)15ULL));
            GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t72 + 16), t69);
            gm_b0_1 t73 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t55, &t72, t71);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            uint32_t t74 = gm_l3;
            memset(&F.l2, 0, sizeof F.l2);
            GM_ST(uint8_t, ((uint8_t *)&F.l2 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&F.l2 + 16), t74);
        }
    } else {
        void * t75 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l3));
        gm_t88rcucg1b7uk t76 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l5));
        gm_f_layout_a5ovnrm((void *)&gm_l8, (void *)NULL, cx, NULL, t75, t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t77 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
        uint8_t t78 = ((t77 == ((uint64_t)0ULL)));
        if (t78) {
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        void * t79 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l0));
        uint32_t t80 = gm_l0;
        gm_tlg23kb3oj23s t81;
        gm_f_local_place_qnf3mb2((void *)&t81, t80);
        gm_t7b7esi3n9r90 t82 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_t6fp3q71vjrmk t83;
        GM_ST(uint64_t, (uint8_t *)&t83 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t83 + 0), t81);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t83 + 64), t82);
        void * t84 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_else_expr_lrum9ir *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 72));
        gm_t9i5p4vfocfbn t86;
        memset(&t86, 0, sizeof t86);
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t86 + 16), t83);
        gm_b0_1 t87 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t79, &t86, t85);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_oa9c0c4(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_oa9c0c4 F;
    void * gm_l0; /* tail */
    uint32_t gm_l2; /* r */
    GM_STACK_CHECK(&F, 522u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_block_iujbbjb *)((&F.h)->up))->l0));
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_block_iujbbjb *)((&F.h)->up))->l1));
    gm_b0_1 t8 = gm_f_stmts_ctl06qt((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_block_iujbbjb *)((&F.h)->up))->l1));
            uint8_t t10 = (uint8_t)(GM_LD(void *, (((uint8_t *)t9) + 16)) != 0);
            if (!t10) {
                goto gm_lb2;
            }
            void * t11 = GM_LD(void *, (((uint8_t *)t9) + 16));
            gm_l0 = t11;
            void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_block_iujbbjb *)((&F.h)->up))->l0));
            void * t13 = gm_l0;
            gm_f_expr_tp86bm9((void *)&F.l1, (void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t14 = (uint8_t)((((uint8_t *)&((struct gm_fr_block_iujbbjb *)((&F.h)->up))->l10))[4] != 0);
                    if (!t14) {
                        goto gm_lb4;
                    }
                    uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_block_iujbbjb *)((&F.h)->up))->l10));
                    gm_l2 = t15;
                    {
                        void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_block_iujbbjb *)((&F.h)->up))->l0));
                        uint32_t t17 = gm_l2;
                        gm_tlg23kb3oj23s t18;
                        gm_f_local_place_qnf3mb2((void *)&t18, t17);
                        gm_t7b7esi3n9r90 t19 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l1));
                        gm_t6fp3q71vjrmk t20;
                        GM_ST(uint64_t, (uint8_t *)&t20 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t20 + 0), t18);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t20 + 64), t19);
                        void * t21 = gm_l0;
                        gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 72));
                        gm_t9i5p4vfocfbn t23;
                        memset(&t23, 0, sizeof t23);
                        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t23 + 16), t20);
                        gm_b0_1 t24 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t16, &t23, t22);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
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
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_ojgkr7b(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_p46os9k(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_p46os9k F;
    gm_b16_8 gm_l0; /* <tmp> */
    uint64_t gm_l1; /* <tmp> */
    gm_t4lnf71mruqpt gm_l2; /* h */
    void * gm_l3; /* x */
    uint32_t gm_l4; /* id */
    uint32_t gm_l6; /* id */
    uint32_t gm_l7; /* i */
    gm_b16_8 gm_l8; /* decls */
    void * gm_l9; /* value */
    GM_STACK_CHECK(&F, 1545u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tlehlk3mrhb8h gm_l11;
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l2) + 8));
    gm_l0 = t14;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l1;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l1;
                {
                    {
                        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t18) + (uintptr_t)t20 * 32), 32);
                        {
                            {
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                void * t23 = GM_LD(void *, (((uint8_t *)&gm_l2) + 8));
                                gm_l3 = t23;
                                {
                                    {
                                        void * t24 = gm_l3;
                                        uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
                                        uint8_t t26 = (uint8_t)(t25 == ((uint8_t)29ULL));
                                        if (!t26) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t27 = GM_LD(uint32_t, ((((uint8_t *)t24) + 8) + 8));
                                        gm_l4 = t27;
                                        {
                                            void * t28 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l0));
                                            uint32_t t29 = gm_l4;
                                            gm_tkgci6o4gktbf t30;
                                            memset(&t30, 0, sizeof t30);
                                            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
                                            GM_ST(uint32_t, ((uint8_t *)&t30 + 16), t29);
                                            void * t31 = gm_l3;
                                            gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t31) + 72));
                                            gm_t9i5p4vfocfbn t33;
                                            memset(&t33, 0, sizeof t33);
                                            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)38ULL));
                                            GM_ST(gm_tkgci6o4gktbf, ((uint8_t *)&t33 + 16), t30);
                                            gm_b0_1 t34 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t28, &t33, t32);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                {
                                    void * t35 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l0));
                                    void * t36 = gm_l3;
                                    gm_f_expr_tp86bm9((void *)&F.l5, (void *)NULL, cx, NULL, t35, t36);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                gm_l6 = ((uint32_t)0ULL);
                                {
                                    {
                                        void * t37 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l3));
                                        void * t38 = (void *)(((uint8_t *)t37) + 8);
                                        void * t39 = gm_l3;
                                        gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t39));
                                        gm_f_kind_jcnt4hm((void *)&gm_l11, t38, GM_CONV(gm_csguankko4lmhd, t40));
                                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                                        uint8_t t42 = (uint8_t)(t41 == ((uint8_t)26ULL));
                                        if (!t42) {
                                            goto gm_lb11;
                                        }
                                        uint32_t t43 = GM_LD(uint32_t, (((uint8_t *)&gm_l11) + 8));
                                        gm_l7 = t43;
                                        uint32_t t44 = gm_l7;
                                        gm_l6 = t44;
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                }
gm_lb10:;
                                {
                                    void * t45 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l0));
                                    uint32_t t46 = gm_l6;
                                    gm_t7b7esi3n9r90 t47 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l5));
                                    gm_tf4lk4crue8vt t48;
                                    GM_ST(uint32_t, (uint8_t *)&t48 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t48 + 8, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t48 + 0), t46);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t48 + 16), t47);
                                    gm_tkgci6o4gktbf t49;
                                    GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t49 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t49 + 16), t48);
                                    void * t50 = gm_l3;
                                    gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72));
                                    gm_t9i5p4vfocfbn t52;
                                    memset(&t52, 0, sizeof t52);
                                    GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)38ULL));
                                    GM_ST(gm_tkgci6o4gktbf, ((uint8_t *)&t52 + 16), t49);
                                    gm_b0_1 t53 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t45, &t52, t51);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)1ULL));
                                if (!t55) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 8));
                                gm_l8 = t56;
                                void * t57 = GM_LD(void *, ((((uint8_t *)&gm_l2) + 8) + 16));
                                gm_l9 = t57;
                                {
                                    void * t58 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l0));
                                    void * t59 = gm_l9;
                                    gm_f_expr_tp86bm9((void *)&F.l10, (void *)NULL, cx, NULL, t58, t59);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t60 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_with_expr_g16bcnu *)((&F.h)->up))->l0));
                                    gm_b16_8 t61 = gm_l8;
                                    gm_t7b7esi3n9r90 t62 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l10));
                                    gm_tmvmieab1acso t63;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t61);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t63 + 16), t62);
                                    gm_tkgci6o4gktbf t64;
                                    GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t64 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)2ULL));
                                    GM_ST(gm_tmvmieab1acso, ((uint8_t *)&t64 + 16), t63);
                                    void * t65 = gm_l9;
                                    gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
                                    gm_t9i5p4vfocfbn t67;
                                    memset(&t67, 0, sizeof t67);
                                    GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)38ULL));
                                    GM_ST(gm_tkgci6o4gktbf, ((uint8_t *)&t67 + 16), t64);
                                    gm_b0_1 t68 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t60, &t67, t66);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 460, 13);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 459, 9);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l1;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l1 = t70;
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_rs9sedh(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_tvtdvh1(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_tvtdvh1 F;
    gm_b16_8 gm_l0; /* inner */
    void * gm_l1; /* st */
    GM_STACK_CHECK(&F, 493u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l0));
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l2) + 8));
    uint32_t t6 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l4));
    gm_b0_1 t7 = gm_f_conds_sqc7llk((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l0));
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_hhe3nbn, (void *)&F.h, cx});
    gm_b16_8 t10 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l0 = t10;
    {
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l0));
        uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l6));
        gm_b16_8 t13 = gm_l0;
        gm_tiilmfd16v3fc t14;
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 8), t13);
        void * t15 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l2) + 24));
        gm_tl874t2atnlh3 t16 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t15) + 24));
        gm_t9i5p4vfocfbn t17;
        memset(&t17, 0, sizeof t17);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t17 + 16), t14);
        gm_b0_1 t18 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t11, &t17, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t19 = (uint8_t)(GM_LD(void *, (((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l2) + 32)) != 0);
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = GM_LD(void *, (((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l2) + 32));
            gm_l1 = t20;
            void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l0));
            void * t22 = gm_l1;
            gm_t7b7esi3n9r90 t23;
            gm_f_expr_tp86bm9((void *)&t23, (void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t24 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l0));
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&((struct gm_fr_loop_expr_k6v92f2 *)(((&F.h)->up)->up))->l2) + 8));
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
    gm_b0_1 t27 = gm_f_end_conds_gcturkb((void *)NULL, cx, NULL, t24, t26);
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
inline __attribute__((aligned(4))) void gm_f_if_expr_bsdi44h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_if_expr_bsdi44h F;
    void * gm_l4; /* c */
    gm_b16_8 gm_l6; /* then */
    gm_b16_8 gm_l7; /* else_ */
    gm_b16_8 gm_l10; /* outer */
    GM_STACK_CHECK(&F, 1071u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * t4 = F.l0;
    void * t5 = F.l1;
    gm_t9805qtonbsag t6 = gm_f_result_for_6fafafc((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)1ULL)));
    if (t8) {
        {
            {
                void * t9 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t10, gm_src273937kcgkuc, 247, 23);
                uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 24) + 0));
                uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
                if (!t12) {
                    goto gm_lb2;
                }
                void * t13 = GM_LD(void *, ((((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 24) + 8));
                gm_l4 = t13;
                {
                    void * t14 = F.l0;
                    void * t15 = gm_l4;
                    gm_f_expr_tp86bm9((void *)&F.l5, (void *)NULL, cx, NULL, t14, t15);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t16 = F.l0;
                gm_closure t17 = ((gm_closure){(void *)gm_f_fn_rs9sedh, (void *)&F.h, cx});
                gm_b16_8 t18 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t18;
                void * t19 = F.l0;
                gm_closure t20 = ((gm_closure){(void *)gm_f_fn_0eclt0h, (void *)&F.h, cx});
                gm_b16_8 t21 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t19, t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t21;
                {
                    void * t22 = F.l0;
                    gm_b16_8 t23 = gm_l6;
                    gm_b16_8 t24 = gm_l7;
                    gm_t7b7esi3n9r90 t25 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l5));
                    gm_t1s3s9ds8udn4 t26;
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t26 + 0), t25);
                    GM_ST(gm_b16_8, ((uint8_t *)&t26 + 48), t23);
                    GM_ST(gm_b16_8, ((uint8_t *)&t26 + 64), t24);
                    void * t27 = F.l1;
                    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t27) + 72));
                    gm_t9i5p4vfocfbn t29;
                    memset(&t29, 0, sizeof t29);
                    GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)29ULL));
                    GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t29 + 16), t26);
                    gm_b0_1 t30 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t22, &t29, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t31 = F.l0;
                    gm_t9805qtonbsag t32 = F.l3;
                    void * t33 = F.l1;
                    gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
                    void * t35 = F.l1;
                    gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 72));
                    gm_f_read_result_8csahoh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t31, t32, t34, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t37 = F.l0;
    uint32_t t38 = gm_f_label_3373lil(t37);
    F.l8 = t38;
    void * t39 = F.l0;
    uint32_t t40 = gm_f_label_3373lil(t39);
    F.l9 = t40;
    void * t41 = F.l0;
    gm_closure t42 = ((gm_closure){(void *)gm_f_fn_3m7ln85, (void *)&F.h, cx});
    gm_b16_8 t43 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t41, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t43;
    {
        void * t44 = F.l0;
        uint32_t t45 = F.l8;
        gm_b16_8 t46 = gm_l10;
        gm_tiilmfd16v3fc t47;
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t45);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t46);
        void * t48 = F.l1;
        gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 72));
        gm_t9i5p4vfocfbn t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t50 + 16), t47);
        gm_b0_1 t51 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t44, &t50, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t52 = F.l0;
        gm_t9805qtonbsag t53 = F.l3;
        void * t54 = F.l1;
        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t54));
        void * t56 = F.l1;
        gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
        gm_f_read_result_8csahoh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t52, t53, t55, t57);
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
inline __attribute__((aligned(4))) void gm_f_if_expr_bsdi44h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_if_expr_bsdi44h F;
    void * gm_l4; /* c */
    gm_b16_8 gm_l6; /* then */
    gm_b16_8 gm_l7; /* else_ */
    gm_b16_8 gm_l10; /* outer */
    GM_STACK_CHECK(&F, 1071u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * t4 = F.l0;
    void * t5 = F.l1;
    gm_t9805qtonbsag t6 = gm_f_result_for_6fafafc_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)1ULL)));
    if (t8) {
        {
            {
                void * t9 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t10, gm_src273937kcgkuc, 247, 23);
                uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 24) + 0));
                uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
                if (!t12) {
                    goto gm_lb2;
                }
                void * t13 = GM_LD(void *, ((((uint8_t *)t9) + (uintptr_t)((uint64_t)0ULL) * 24) + 8));
                gm_l4 = t13;
                {
                    void * t14 = F.l0;
                    void * t15 = gm_l4;
                    gm_f_expr_tp86bm9_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, t14, t15);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t16 = F.l0;
                gm_closure t17 = ((gm_closure){(void *)gm_f_fn_rs9sedh, (void *)&F.h, cx});
                gm_b16_8 t18 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t16, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t18;
                void * t19 = F.l0;
                gm_closure t20 = ((gm_closure){(void *)gm_f_fn_0eclt0h, (void *)&F.h, cx});
                gm_b16_8 t21 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t19, t20);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t21;
                {
                    void * t22 = F.l0;
                    gm_b16_8 t23 = gm_l6;
                    gm_b16_8 t24 = gm_l7;
                    gm_t7b7esi3n9r90 t25 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l5));
                    gm_t1s3s9ds8udn4 t26;
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t26 + 0), t25);
                    GM_ST(gm_b16_8, ((uint8_t *)&t26 + 48), t23);
                    GM_ST(gm_b16_8, ((uint8_t *)&t26 + 64), t24);
                    void * t27 = F.l1;
                    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t27) + 72));
                    gm_t9i5p4vfocfbn t29;
                    memset(&t29, 0, sizeof t29);
                    GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)29ULL));
                    GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t29 + 16), t26);
                    gm_b0_1 t30 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t22, &t29, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t31 = F.l0;
                    gm_t9805qtonbsag t32 = F.l3;
                    void * t33 = F.l1;
                    gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
                    void * t35 = F.l1;
                    gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t35) + 72));
                    gm_f_read_result_8csahoh_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t31, t32, t34, t36);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t37 = F.l0;
    uint32_t t38 = gm_f_label_3373lil(t37);
    F.l8 = t38;
    void * t39 = F.l0;
    uint32_t t40 = gm_f_label_3373lil(t39);
    F.l9 = t40;
    void * t41 = F.l0;
    gm_closure t42 = ((gm_closure){(void *)gm_f_fn_3m7ln85, (void *)&F.h, cx});
    gm_b16_8 t43 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t41, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t43;
    {
        void * t44 = F.l0;
        uint32_t t45 = F.l8;
        gm_b16_8 t46 = gm_l10;
        gm_tiilmfd16v3fc t47;
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t45);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t46);
        void * t48 = F.l1;
        gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 72));
        gm_t9i5p4vfocfbn t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t50 + 16), t47);
        gm_b0_1 t51 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t44, &t50, t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t52 = F.l0;
        gm_t9805qtonbsag t53 = F.l3;
        void * t54 = F.l1;
        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t54));
        void * t56 = F.l1;
        gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
        gm_f_read_result_8csahoh_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t52, t53, t55, t57);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_leave_h31n044(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_leave_h31n044 F;
    GM_STACK_CHECK(&F, 918u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tf8kfhcnval78 gm_l1;
    gm_tbccvikg6b96e gm_l2;
    uint32_t t2 = GM_LD(uint32_t, (((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l2) + 16));
    uint8_t t3 = ((t2 == ((uint32_t)0ULL)));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
        gm_t7b7esi3n9r90 t5 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
        gm_tf8kfhcnval78 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&t6 + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t6), t5);
        ((uint8_t *)&t6)[48] = 1;
        void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
        gm_t9i5p4vfocfbn t9;
        memset(&t9, 0, sizeof t9);
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)32ULL));
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t9 + 16), t6);
        gm_b0_1 t10 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t4, &t9, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l0));
        uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l2) + 16));
        void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l3));
        gm_t88rcucg1b7uk t14 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l5));
        gm_t7pnmbsgd9mnq t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint64_t, (uint8_t *)&t15 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
        GM_ST(uint32_t, ((uint8_t *)&t15 + 4), t12);
        gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t13, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t16 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint8_t t17 = (t16 > ((uint64_t)0ULL));
        if (t17) {
            gm_t7b7esi3n9r90 t18 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
            GM_ST(uint8_t, (uint8_t *)&gm_l1 + 49, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l1 + 50, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l1 + 52, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l1 + 56, 0);
            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l1), t18);
            ((uint8_t *)&gm_l1)[48] = 1;
        } else {
            memset(&gm_l1, 0, sizeof gm_l1);
        }
        gm_tf8kfhcnval78 t19 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&gm_l1));
        gm_t7dcjsiqi95h3 t20;
        GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t20 + 0), t15);
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t20 + 16), t19);
        void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_try_expr_2gjs5f7 *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 72));
        gm_t9i5p4vfocfbn t23;
        memset(&t23, 0, sizeof t23);
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)39ULL));
        GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t23 + 16), t20);
        gm_b0_1 t24 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t11, &t23, t22);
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
extern __attribute__((aligned(4))) void gm_f_local_target_vvq8lnf(void *gm_out, void * a0, gm_te9hrk0u35rev a1);
__attribute__((aligned(4))) gm_t7isn7qnmqh8i gm_f_local_target_vvq8lnf_c(void * a0, gm_te9hrk0u35rev a1) { gm_t7isn7qnmqh8i gm_r; gm_f_local_target_vvq8lnf(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_loop_expr_k6v92f2 F;
    gm_t9805qtonbsag gm_l3; /* res */
    gm_b16_8 gm_l7; /* outer */
    GM_STACK_CHECK(&F, 609u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * t5 = F.l0;
    void * t6 = F.l1;
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t6));
    gm_t9805qtonbsag t8 = gm_f_result_local_pp1s755((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t8;
    void * t9 = F.l0;
    uint32_t t10 = gm_f_label_3373lil(t9);
    F.l4 = t10;
    void * t11 = F.l0;
    uint32_t t12 = gm_f_label_3373lil(t11);
    F.l5 = t12;
    void * t13 = F.l0;
    uint32_t t14 = gm_f_label_3373lil(t13);
    F.l6 = t14;
    {
        void * t15 = F.l0;
        void * t16 = (void *)(((uint8_t *)t15) + 144);
        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        uint32_t t18 = F.l4;
        uint32_t t19 = F.l6;
        gm_t9805qtonbsag t20 = gm_l3;
        gm_tp4rm55bg84ue t21;
        GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t17);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 4), t18);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 8), t19);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t21 + 12), t20);
        gm_b0_1 t22 = gm_f_push_e2qt8as((void *)NULL, cx, NULL, t16, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t24 = F.l0;
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 192) + 8));
            uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
            uint64_t t27 = (uint64_t)t26;
            uint8_t t28 = (t25 <= t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = F.l0;
                void * t30 = (void *)(((uint8_t *)t29) + 192);
                gm_t9805qtonbsag t31;
                memset(&t31, 0, sizeof t31);
                gm_b0_1 t32 = gm_f_push_r4haklv((void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_ll23;
                }
            }
gm_lb3:;
        }
    }
    goto gm_ls33;
gm_ll23:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls33:;
gm_lb1:;
    void * t34 = F.l0;
    void * t35 = GM_LD(void *, (((uint8_t *)t34) + 192));
    uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 192) + 8));
    uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
    if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_src273937kcgkuc, 324, 5);
    gm_t9805qtonbsag t38 = gm_l3;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t35) + (uintptr_t)t37 * 8), t38);
    void * t39 = F.l0;
    gm_closure t40 = ((gm_closure){(void *)gm_f_fn_98dbrnh, (void *)&F.h, cx});
    gm_b16_8 t41 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t39, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t41;
    {
        void * t42 = F.l0;
        uint32_t t43 = F.l4;
        gm_b16_8 t44 = gm_l7;
        gm_tiilmfd16v3fc t45;
        GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t45 + 0), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 8), t44);
        void * t46 = F.l1;
        gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 72));
        gm_t9i5p4vfocfbn t48;
        memset(&t48, 0, sizeof t48);
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t48 + 16), t45);
        gm_b0_1 t49 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t42, &t48, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t50 = F.l0;
        gm_t9805qtonbsag t51 = gm_l3;
        void * t52 = F.l1;
        gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
        void * t54 = F.l1;
        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
        gm_f_read_result_8csahoh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t50, t51, t53, t55);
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
inline __attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_loop_expr_k6v92f2 F;
    gm_t9805qtonbsag gm_l3; /* res */
    gm_b16_8 gm_l7; /* outer */
    GM_STACK_CHECK(&F, 609u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * t5 = F.l0;
    void * t6 = F.l1;
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t6));
    gm_t9805qtonbsag t8 = gm_f_result_local_pp1s755_sso7d0d((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t8;
    void * t9 = F.l0;
    uint32_t t10 = gm_f_label_3373lil(t9);
    F.l4 = t10;
    void * t11 = F.l0;
    uint32_t t12 = gm_f_label_3373lil(t11);
    F.l5 = t12;
    void * t13 = F.l0;
    uint32_t t14 = gm_f_label_3373lil(t13);
    F.l6 = t14;
    {
        void * t15 = F.l0;
        void * t16 = (void *)(((uint8_t *)t15) + 144);
        uint32_t t17 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        uint32_t t18 = F.l4;
        uint32_t t19 = F.l6;
        gm_t9805qtonbsag t20 = gm_l3;
        gm_tp4rm55bg84ue t21;
        GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t17);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 4), t18);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 8), t19);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t21 + 12), t20);
        gm_b0_1 t22 = gm_f_push_e2qt8as_sso7d0d((void *)NULL, cx, NULL, t16, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t24 = F.l0;
            uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t24) + 192) + 8));
            uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
            uint64_t t27 = (uint64_t)t26;
            uint8_t t28 = (t25 <= t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = F.l0;
                void * t30 = (void *)(((uint8_t *)t29) + 192);
                gm_t9805qtonbsag t31;
                memset(&t31, 0, sizeof t31);
                gm_b0_1 t32 = gm_f_push_r4haklv_sso7d0d((void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_ll23;
                }
            }
gm_lb3:;
        }
    }
    goto gm_ls33;
gm_ll23:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls33:;
gm_lb1:;
    void * t34 = F.l0;
    void * t35 = GM_LD(void *, (((uint8_t *)t34) + 192));
    uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 192) + 8));
    uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
    if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_src273937kcgkuc, 324, 5);
    gm_t9805qtonbsag t38 = gm_l3;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t35) + (uintptr_t)t37 * 8), t38);
    void * t39 = F.l0;
    gm_closure t40 = ((gm_closure){(void *)gm_f_fn_98dbrnh, (void *)&F.h, cx});
    gm_b16_8 t41 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t39, t40);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t41;
    {
        void * t42 = F.l0;
        uint32_t t43 = F.l4;
        gm_b16_8 t44 = gm_l7;
        gm_tiilmfd16v3fc t45;
        GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t45 + 0), t43);
        GM_ST(gm_b16_8, ((uint8_t *)&t45 + 8), t44);
        void * t46 = F.l1;
        gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 72));
        gm_t9i5p4vfocfbn t48;
        memset(&t48, 0, sizeof t48);
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)27ULL));
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t48 + 16), t45);
        gm_b0_1 t49 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t42, &t48, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t50 = F.l0;
        gm_t9805qtonbsag t51 = gm_l3;
        void * t52 = F.l1;
        gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
        void * t54 = F.l1;
        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
        gm_f_read_result_8csahoh_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t50, t51, t53, t55);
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
inline __attribute__((aligned(4))) void gm_f_loop_labels_uvqimfl(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_loop_labels_uvqimfl F;
    void * gm_l0; /* lw */
    uint32_t gm_l1; /* tl */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_tp4rm55bg84ue gm_l4; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 166u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 144));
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
                        memmove(((uint8_t *)&gm_l4), (((uint8_t *)t12) + (uintptr_t)t14 * 20), 20);
                        uint32_t t15 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                        uint32_t t16 = gm_l1;
                        uint8_t t17 = ((t15 == t16));
                        if (t17) {
                            gm_tp4rm55bg84ue t18 = GM_LD(gm_tp4rm55bg84ue, ((uint8_t *)&gm_l4));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t7isn7qnmqh8i *)gm_out) + 21, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t7isn7qnmqh8i *)gm_out) + 22, 0);
                            GM_ST(gm_tp4rm55bg84ue, ((uint8_t *)&(*(gm_t7isn7qnmqh8i *)gm_out)), t18);
                            ((uint8_t *)&(*(gm_t7isn7qnmqh8i *)gm_out))[20] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 305, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    memset(&(*(gm_t7isn7qnmqh8i *)gm_out), 0, sizeof (*(gm_t7isn7qnmqh8i *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t7isn7qnmqh8i gm_f_loop_labels_uvqimfl_c(void * a0, uint32_t a1) { gm_t7isn7qnmqh8i gm_r; gm_f_loop_labels_uvqimfl(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_payload_ty_gn5u4tt(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_payload_ty_gn5u4tt F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* inner */
    gm_t88rcucg1b7uk gm_l3; /* ok */
    GM_STACK_CHECK_SHALLOW(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tkn42u7na3t81 gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    void * t8 = (void *)(((uint8_t *)t7) + 8);
    gm_t88rcucg1b7uk t9 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l5, t8, GM_CONV(gm_csguankko4lmhd, t9));
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)13ULL));
            if (!t11) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t12;
            gm_t88rcucg1b7uk t13 = gm_l2;
            gm_tkn42u7na3t81 t14;
            GM_ST(uint8_t, (uint8_t *)&t14 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t14 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t14), t13);
            ((uint8_t *)&t14)[4] = 1;
            gm_l4 = t14;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)14ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 4));
            gm_l3 = t17;
            gm_t88rcucg1b7uk t18 = gm_l3;
            gm_tkn42u7na3t81 t19;
            GM_ST(uint8_t, (uint8_t *)&t19 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t19 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t19), t18);
            ((uint8_t *)&t19)[4] = 1;
            gm_l4 = t19;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_tkn42u7na3t81 t20;
            memset(&t20, 0, sizeof t20);
            gm_l4 = t20;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 347, 44);
    }
gm_lb1:;
    gm_tkn42u7na3t81 t21 = gm_l4;
    F.ret = t21;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_read_result_8csahoh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
extern __attribute__((aligned(4))) void gm_f_read_result_8csahoh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_for_6fafafc(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_result_for_6fafafc F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    gm_tbl8il92l97ut gm_l2; /* h */
    GM_STACK_CHECK(&F, 378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l3;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = (uint8_t)(((((uint8_t *)t6) + 240))[16] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            gm_tbl8il92l97ut t8 = GM_LD(gm_tbl8il92l97ut, (((uint8_t *)t6) + 240));
            gm_l2 = t8;
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
            void * t10 = gm_l1;
            uint8_t t11 = ((t9 == t10));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            gm_t5lf9i3n1r3co t13;
            memset(&t13, 0, sizeof t13);
            GM_ST(gm_t5lf9i3n1r3co, (((uint8_t *)t12) + 240), t13);
            {
                {
                    {
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)t14));
                        void * t16 = gm_l1;
                        gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t16));
                        gm_f_layout_a5ovnrm((void *)&gm_l3, (void *)NULL, cx, NULL, t15, t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
                    uint8_t t19 = (t18 > ((uint64_t)0ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    {
                        void * t20 = gm_l0;
                        void * t21 = GM_LD(void *, ((uint8_t *)t20));
                        void * t22 = (void *)(((uint8_t *)t21) + 8);
                        void * t23 = gm_l1;
                        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
                        gm_tlehlk3mrhb8h t25;
                        gm_f_kind_jcnt4hm((void *)&t25, t22, GM_CONV(gm_csguankko4lmhd, t24));
                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&t25) + 0));
                        uint8_t t27 = (uint8_t)(!(t26 == ((uint8_t)5ULL)));
                        if (!t27) {
                            goto gm_lb4;
                        }
                    }
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 16));
                    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 16) + 8));
                    uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_src273937kcgkuc, 222, 81);
                    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t29) + (uintptr_t)t31 * 32));
                    void * t33 = gm_l1;
                    gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
                    uint8_t t35 = (gm_eq9m6mvtmgde(((uint8_t *)&t32), ((uint8_t *)&t34)));
                    if (!t35) {
                        goto gm_lb4;
                    }
                    void * t36 = gm_l0;
                    GM_ST(uint8_t, (((uint8_t *)t36) + 264), ((uint8_t)1));
                    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                    gm_t9805qtonbsag t38;
                    GM_ST(uint8_t, (uint8_t *)&t38 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t38 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t38), t37);
                    ((uint8_t *)&t38)[4] = 1;
                    F.ret = t38;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t39 = gm_l0;
    void * t40 = gm_l1;
    gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t40));
    gm_t9805qtonbsag t42 = gm_f_result_local_pp1s755((void *)NULL, cx, NULL, t39, t41);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_for_6fafafc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_result_for_6fafafc F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    gm_tbl8il92l97ut gm_l2; /* h */
    GM_STACK_CHECK(&F, 378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l3;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = (uint8_t)(((((uint8_t *)t6) + 240))[16] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            gm_tbl8il92l97ut t8 = GM_LD(gm_tbl8il92l97ut, (((uint8_t *)t6) + 240));
            gm_l2 = t8;
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l2));
            void * t10 = gm_l1;
            uint8_t t11 = ((t9 == t10));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            gm_t5lf9i3n1r3co t13;
            memset(&t13, 0, sizeof t13);
            GM_ST(gm_t5lf9i3n1r3co, (((uint8_t *)t12) + 240), t13);
            {
                {
                    {
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)t14));
                        void * t16 = gm_l1;
                        gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t16));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t15, t17);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
                    uint8_t t19 = (t18 > ((uint64_t)0ULL));
                    if (!t19) {
                        goto gm_lb4;
                    }
                    {
                        void * t20 = gm_l0;
                        void * t21 = GM_LD(void *, ((uint8_t *)t20));
                        void * t22 = (void *)(((uint8_t *)t21) + 8);
                        void * t23 = gm_l1;
                        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
                        gm_tlehlk3mrhb8h t25;
                        gm_f_kind_jcnt4hm((void *)&t25, t22, GM_CONV(gm_csguankko4lmhd, t24));
                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&t25) + 0));
                        uint8_t t27 = (uint8_t)(!(t26 == ((uint8_t)5ULL)));
                        if (!t27) {
                            goto gm_lb4;
                        }
                    }
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 16));
                    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 16) + 8));
                    uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_src273937kcgkuc, 222, 81);
                    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t29) + (uintptr_t)t31 * 32));
                    void * t33 = gm_l1;
                    gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
                    uint8_t t35 = (gm_eq9m6mvtmgde(((uint8_t *)&t32), ((uint8_t *)&t34)));
                    if (!t35) {
                        goto gm_lb4;
                    }
                    void * t36 = gm_l0;
                    GM_ST(uint8_t, (((uint8_t *)t36) + 264), ((uint8_t)1));
                    uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 8));
                    gm_t9805qtonbsag t38;
                    GM_ST(uint8_t, (uint8_t *)&t38 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t38 + 6, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t38), t37);
                    ((uint8_t *)&t38)[4] = 1;
                    F.ret = t38;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t39 = gm_l0;
    void * t40 = gm_l1;
    gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t40));
    gm_t9805qtonbsag t42 = gm_f_result_local_pp1s755_sso7d0d((void *)NULL, cx, NULL, t39, t41);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_local_pp1s755(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_result_local_pp1s755 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tbccvikg6b96e gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l3, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = (void *)(((uint8_t *)t8) + 8);
        gm_t88rcucg1b7uk t10 = gm_l1;
        gm_tlehlk3mrhb8h t11;
        gm_f_kind_jcnt4hm((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
        uint8_t t13 = (uint8_t)((t12 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)5ULL));
        gm_l2 = t13;
    }
    uint8_t t15 = gm_l2;
    if (t15) {
        gm_t9805qtonbsag t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    void * t17 = gm_l0;
    gm_t88rcucg1b7uk t18 = gm_l1;
    uint32_t t19 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t20;
    GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t20), t19);
    ((uint8_t *)&t20)[4] = 1;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_local_pp1s755_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_result_local_pp1s755 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tbccvikg6b96e gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    uint8_t t6 = ((t5 == ((uint64_t)0ULL)));
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = (void *)(((uint8_t *)t8) + 8);
        gm_t88rcucg1b7uk t10 = gm_l1;
        gm_tlehlk3mrhb8h t11;
        gm_f_kind_jcnt4hm((void *)&t11, t9, GM_CONV(gm_csguankko4lmhd, t10));
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
        uint8_t t13 = (uint8_t)((t12 == ((uint8_t)5ULL)));
        gm_tlehlk3mrhb8h t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)5ULL));
        gm_l2 = t13;
    }
    uint8_t t15 = gm_l2;
    if (t15) {
        gm_t9805qtonbsag t16;
        memset(&t16, 0, sizeof t16);
        F.ret = t16;
        goto gm_fret;
    }
    void * t17 = gm_l0;
    gm_t88rcucg1b7uk t18 = gm_l1;
    uint32_t t19 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9805qtonbsag t20;
    GM_ST(uint8_t, (uint8_t *)&t20 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t20 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t20), t19);
    ((uint8_t *)&t20)[4] = 1;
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
extern __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_of_9m0s9vd(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_slice_dup5j25(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_slice_dup5j25 F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    gm_tao63pk3r18v5 gm_l2; /* sl */
    void * gm_l3; /* s */
    gm_t88rcucg1b7uk gm_l4; /* usize_ty */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    uint64_t gm_l6; /* esz */
    uint64_t gm_l9; /* n */
    uint32_t gm_l11; /* d */
    uint8_t gm_l12; /* is_const */
    gm_t88rcucg1b7uk gm_l14; /* pointee */
    uint64_t gm_l15; /* n */
    void * gm_l17; /* x */
    uint8_t gm_l19; /* inclusive */
    void * gm_l20; /* x */
    uint32_t gm_l21; /* d */
    GM_STACK_CHECK(&F, 3613u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7b7esi3n9r90 gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_tbccvikg6b96e gm_l24;
    gm_tlehlk3mrhb8h gm_l25;
    gm_tfonjjajjj3jq gm_l26;
    gm_tfonjjajjj3jq gm_l27;
    uint8_t gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_t7b7esi3n9r90 gm_l30;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, ((uint8_t *)t19));
        gm_l3 = t20;
        void * t21 = gm_l3;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        gm_t88rcucg1b7uk t23 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
        {
            {
                {
                    {
                        void * t24 = gm_l3;
                        void * t25 = (void *)(((uint8_t *)t24) + 8);
                        void * t26 = gm_l1;
                        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
                        gm_f_kind_jcnt4hm((void *)&gm_l23, t25, GM_CONV(gm_csguankko4lmhd, t27));
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)10ULL));
                        if (!t29) {
                            goto gm_lb2;
                        }
                        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 4));
                        gm_l5 = t30;
                        void * t31 = gm_l3;
                        gm_t88rcucg1b7uk t32 = gm_l5;
                        gm_f_layout_a5ovnrm((void *)&gm_l24, (void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                        gm_l6 = t33;
                        gm_t88rcucg1b7uk t34 = gm_l4;
                        memset(&F.l7, 0, sizeof F.l7);
                        GM_ST(uint8_t, ((uint8_t *)&F.l7 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l7 + 16), t34);
                        memset(&F.l8, 0, sizeof F.l8);
                        void * t35 = gm_l3;
                        void * t36 = (void *)(((uint8_t *)t35) + 8);
                        void * t37 = GM_LD(void *, ((uint8_t *)a2));
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
                        gm_f_kind_jcnt4hm((void *)&gm_l25, t36, GM_CONV(gm_csguankko4lmhd, t38));
                        {
                            {
                                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                                if (!t40) {
                                    goto gm_lb4;
                                }
                                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                gm_l9 = t41;
                                void * t42 = gm_l3;
                                void * t43 = GM_LD(void *, ((uint8_t *)a2));
                                uint8_t t44 = gm_f_is_place_expr_6llket3(t42, t43);
                                uint8_t t45 = (uint8_t)!t44;
                                if (t45) {
                                    void * t46 = gm_l0;
                                    void * t47 = gm_l1;
                                    gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t46, t47);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                {
                                    void * t48 = gm_l0;
                                    void * t49 = GM_LD(void *, ((uint8_t *)a2));
                                    gm_f_place_oohr45n((void *)&gm_l26, (void *)NULL, cx, NULL, t48, t49);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l26))[56] != 0);
                                if (t50) {
                                    memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l26), 56);
                                } else {
                                    void * t51 = gm_l0;
                                    void * t52 = gm_l1;
                                    gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t51, t52);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                void * t53 = gm_l0;
                                void * t54 = (void *)((uint8_t *)&F.l10);
                                gm_f_mark_addressed_t8qojin(t53, t54);
                                {
                                    void * t55 = gm_l0;
                                    void * t56 = gm_l3;
                                    void * t57 = (void *)(((uint8_t *)t56) + 8);
                                    gm_t88rcucg1b7uk t58 = gm_l5;
                                    gm_tbngattl1fo51 t59;
                                    GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0));
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 4), t58);
                                    gm_tlehlk3mrhb8h t60;
                                    memset(&t60, 0, sizeof t60);
                                    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)9ULL));
                                    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t60 + 8), t59);
                                    gm_t88rcucg1b7uk t61 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t57, &t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint32_t t62 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t55, t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l11 = t62;
                                }
                                {
                                    void * t63 = gm_l0;
                                    uint32_t t64 = gm_l11;
                                    gm_tlg23kb3oj23s t65 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l10));
                                    gm_tlpcrb3vu6o2d t66;
                                    GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), t64);
                                    GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t66 + 8), t65);
                                    void * t67 = gm_l1;
                                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t67) + 72));
                                    gm_t9i5p4vfocfbn t69;
                                    memset(&t69, 0, sizeof t69);
                                    GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)2ULL));
                                    GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t69 + 16), t66);
                                    gm_b0_1 t70 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t63, &t69, t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    uint32_t t71 = gm_l11;
                                    memset(&F.l7, 0, sizeof F.l7);
                                    GM_ST(uint8_t, ((uint8_t *)&F.l7 + 0), ((uint8_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l7 + 16), t71);
                                }
                                {
                                    gm_t88rcucg1b7uk t72 = gm_l4;
                                    uint64_t t73 = gm_l9;
                                    gm_tfbnciphf3261 t74;
                                    GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t74 + 0), t72);
                                    GM_ST(uint64_t, ((uint8_t *)&t74 + 8), t73);
                                    gm_t7b7esi3n9r90 t75;
                                    GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t75 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t75 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t75 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t75 + 16), t74);
                                    GM_ST(uint8_t, (uint8_t *)&F.l8 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l8 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l8 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l8 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l8), t75);
                                    ((uint8_t *)&F.l8)[48] = 1;
                                }
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t77 = (uint8_t)(t76 == ((uint8_t)10ULL));
                                if (!t77) {
                                    goto gm_lb5;
                                }
                                uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 8));
                                gm_l12 = t78;
                                {
                                    void * t79 = gm_l0;
                                    void * t80 = GM_LD(void *, ((uint8_t *)a2));
                                    gm_f_operand_place_cdle4ls((void *)&gm_l27, (void *)NULL, cx, NULL, t79, t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l27))[56] != 0);
                                if (t81) {
                                    memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l27), 56);
                                } else {
                                    void * t82 = gm_l0;
                                    void * t83 = gm_l1;
                                    gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t82, t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                {
                                    void * t84 = gm_l0;
                                    gm_tb31k5l794t7p t85;
                                    GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t85 + 0), ((uint32_t)0ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t85 + 8), ((uint64_t)0ULL));
                                    gm_tfqmtuprvunod t86;
                                    memset(&t86, 0, sizeof t86);
                                    GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t86 + 16), t85);
                                    gm_tlg23kb3oj23s t87;
                                    gm_f_project_6hpd48e((void *)&t87, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t86);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t88 = gm_l3;
                                    void * t89 = (void *)(((uint8_t *)t88) + 8);
                                    uint8_t t90 = gm_l12;
                                    gm_t88rcucg1b7uk t91 = gm_l5;
                                    gm_tbngattl1fo51 t92;
                                    GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t92 + 0), t90);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t92 + 4), t91);
                                    gm_tlehlk3mrhb8h t93;
                                    memset(&t93, 0, sizeof t93);
                                    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
                                    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t93 + 8), t92);
                                    gm_t88rcucg1b7uk t94 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t89, &t93);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t95 = gm_l1;
                                    gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 72));
                                    gm_f_load_go4fgkp((void *)&F.l7, (void *)NULL, cx, NULL, t84, &t87, t94, t96);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t97 = gm_l0;
                                    void * t98 = gm_l0;
                                    gm_tlg23kb3oj23s t99 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l13));
                                    uint64_t t100 = gm_f_ptr_size_lig81gu((void *)NULL, cx, NULL, t98);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tb31k5l794t7p t101;
                                    GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t101 + 0), ((uint32_t)1ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t101 + 8), t100);
                                    gm_tfqmtuprvunod t102;
                                    memset(&t102, 0, sizeof t102);
                                    GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t102 + 16), t101);
                                    gm_tlg23kb3oj23s t103;
                                    gm_f_project_6hpd48e((void *)&t103, (void *)NULL, cx, NULL, &t99, &t102);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t88rcucg1b7uk t104 = gm_l4;
                                    void * t105 = gm_l1;
                                    gm_tl874t2atnlh3 t106 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t105) + 72));
                                    gm_t7b7esi3n9r90 t107;
                                    gm_f_load_go4fgkp((void *)&t107, (void *)NULL, cx, NULL, t97, &t103, t104, t106);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&F.l8 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l8 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l8 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l8 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l8), t107);
                                    ((uint8_t *)&F.l8)[48] = 1;
                                }
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t109 = (uint8_t)(t108 == ((uint8_t)9ULL));
                                if (!t109) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        uint8_t t110 = (uint8_t)(GM_LD(void *, (((uint8_t *)a2) + 16)) != 0);
                                        if (t110) {
                                            goto gm_lb8;
                                        }
                                        gm_l28 = ((uint8_t)1);
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    {
                                        gm_l28 = ((uint8_t)0);
                                        goto gm_lb7;
                                    }
gm_lb9:;
                                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 507, 16);
                                }
gm_lb7:;
                                uint8_t t111 = gm_l28;
                                if (t111) {
                                    void * t112 = gm_l0;
                                    void * t113 = gm_l1;
                                    gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                void * t114 = gm_l0;
                                void * t115 = GM_LD(void *, ((uint8_t *)a2));
                                gm_f_expr_tp86bm9((void *)&F.l7, (void *)NULL, cx, NULL, t114, t115);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb6:;
                            {
                                uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t117 = (uint8_t)(t116 == ((uint8_t)8ULL));
                                if (!t117) {
                                    goto gm_lb10;
                                }
                                gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l25) + 8) + 4));
                                gm_l14 = t118;
                                {
                                    {
                                        {
                                            void * t119 = gm_l3;
                                            void * t120 = (void *)(((uint8_t *)t119) + 8);
                                            gm_t88rcucg1b7uk t121 = gm_l14;
                                            gm_f_kind_jcnt4hm((void *)&gm_l29, t120, GM_CONV(gm_csguankko4lmhd, t121));
                                        }
                                        uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                        uint8_t t123 = (uint8_t)(t122 == ((uint8_t)11ULL));
                                        if (!t123) {
                                            goto gm_lb12;
                                        }
                                        uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        gm_l15 = t124;
                                        {
                                            void * t125 = gm_l0;
                                            void * t126 = GM_LD(void *, ((uint8_t *)a2));
                                            gm_f_expr_tp86bm9((void *)&F.l7, (void *)NULL, cx, NULL, t125, t126);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        {
                                            gm_t88rcucg1b7uk t127 = gm_l4;
                                            uint64_t t128 = gm_l15;
                                            gm_tfbnciphf3261 t129;
                                            GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t129 + 0), t127);
                                            GM_ST(uint64_t, ((uint8_t *)&t129 + 8), t128);
                                            gm_t7b7esi3n9r90 t130;
                                            GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t130 + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t130 + 8, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t130 + 32, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t130 + 40, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)1ULL));
                                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t130 + 16), t129);
                                            GM_ST(uint8_t, (uint8_t *)&F.l8 + 49, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l8 + 50, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l8 + 52, 0);
                                            GM_ST(uint64_t, (uint8_t *)&F.l8 + 56, 0);
                                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l8), t130);
                                            ((uint8_t *)&F.l8)[48] = 1;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    void * t131 = gm_l0;
                                    void * t132 = gm_l1;
                                    gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t131, t132);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
gm_lb11:;
                                goto gm_lb3;
                            }
gm_lb10:;
                            {
                                void * t133 = gm_l0;
                                void * t134 = gm_l1;
                                gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t133, t134);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 491, 5);
                        }
gm_lb3:;
                    }
                    {
                        gm_t88rcucg1b7uk t135 = gm_l4;
                        gm_tfbnciphf3261 t136;
                        GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t136 + 0), t135);
                        GM_ST(uint64_t, ((uint8_t *)&t136 + 8), ((uint64_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&F.l16 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l16 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l16 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l16 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l16 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l16 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l16 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l16 + 16), t136);
                        {
                            {
                                uint8_t t137 = (uint8_t)(GM_LD(void *, (((uint8_t *)a2) + 8)) != 0);
                                if (!t137) {
                                    goto gm_lb15;
                                }
                                void * t138 = GM_LD(void *, (((uint8_t *)a2) + 8));
                                gm_l17 = t138;
                                void * t139 = gm_l0;
                                void * t140 = gm_l17;
                                gm_f_expr_tp86bm9((void *)&F.l16, (void *)NULL, cx, NULL, t139, t140);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                        }
gm_lb14:;
                        gm_t88rcucg1b7uk t141 = gm_l4;
                        gm_tfbnciphf3261 t142;
                        GM_ST(uint32_t, (uint8_t *)&t142 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t142 + 0), t141);
                        GM_ST(uint64_t, ((uint8_t *)&t142 + 8), ((uint64_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&F.l18 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l18 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l18 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l18 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l18 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l18 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l18 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l18 + 16), t142);
                        uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)a2) + 24));
                        gm_l19 = t143;
                        {
                            {
                                uint8_t t144 = (uint8_t)(GM_LD(void *, (((uint8_t *)a2) + 16)) != 0);
                                if (!t144) {
                                    goto gm_lb17;
                                }
                                void * t145 = GM_LD(void *, (((uint8_t *)a2) + 16));
                                gm_l20 = t145;
                                void * t146 = gm_l0;
                                void * t147 = gm_l20;
                                gm_f_expr_tp86bm9((void *)&F.l18, (void *)NULL, cx, NULL, t146, t147);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            uint8_t t148 = (uint8_t)((((uint8_t *)&F.l8))[48] != 0);
                            if (t148) {
                                memmove(((uint8_t *)&gm_l30), ((uint8_t *)&F.l8), 48);
                            } else {
                                void * t149 = gm_l0;
                                void * t150 = gm_l1;
                                gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t149, t150);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                            memmove(((uint8_t *)&F.l18), ((uint8_t *)&gm_l30), 48);
                            gm_l19 = ((uint8_t)0);
                        }
gm_lb16:;
                        void * t151 = gm_l0;
                        void * t152 = gm_l0;
                        uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t152) + 232));
                        uint32_t r154; bool o155 = __builtin_add_overflow(t153, ((uint32_t)1ULL), &r154);
                        if (o155) gm_trap("integer overflow in `+`", gm_src273937kcgkuc, 527, 5);
                        uint32_t t156 = r154;
                        GM_ST(uint32_t, (((uint8_t *)t151) + 232), t156);
                        void * t157 = gm_l0;
                        uint8_t t158 = gm_l19;
                        gm_t7b7esi3n9r90 t159 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                        gm_t7b7esi3n9r90 t160 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l18));
                        gm_tf8kfhcnval78 t161 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l8));
                        gm_thvv7nb91atip t162;
                        GM_ST(uint8_t, (uint8_t *)&t162 + 161, 0);
                        GM_ST(uint16_t, (uint8_t *)&t162 + 162, 0);
                        GM_ST(uint32_t, (uint8_t *)&t162 + 164, 0);
                        GM_ST(uint64_t, (uint8_t *)&t162 + 168, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t162 + 0), t159);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t162 + 48), t160);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t162 + 96), t161);
                        GM_ST(uint8_t, ((uint8_t *)&t162 + 160), t158);
                        gm_tkj0hg83g38nr t163;
                        GM_ST(uint8_t, (uint8_t *)&t163 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t163 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t163 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t163 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_thvv7nb91atip, ((uint8_t *)&t163 + 16), t162);
                        void * t164 = gm_l1;
                        gm_tl874t2atnlh3 t165 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t164) + 72));
                        gm_t9i5p4vfocfbn t166;
                        GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t166 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t166 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)26ULL));
                        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t166 + 16), t163);
                        gm_b0_1 t167 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t157, &t166, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t168 = gm_l0;
                        void * t169 = gm_l1;
                        gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t169));
                        uint32_t t171 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t168, t170);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l21 = t171;
                    }
                    {
                        void * t172 = gm_l0;
                        uint32_t t173 = gm_l21;
                        uint8_t t174 = gm_l19;
                        uint64_t t175 = gm_l6;
                        gm_t7b7esi3n9r90 t176 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l7));
                        gm_t7b7esi3n9r90 t177 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                        gm_t7b7esi3n9r90 t178 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l18));
                        gm_tgroihbjsmdvm t179;
                        GM_ST(uint32_t, (uint8_t *)&t179 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t179 + 8, 0);
                        GM_ST(uint8_t, (uint8_t *)&t179 + 161, 0);
                        GM_ST(uint16_t, (uint8_t *)&t179 + 162, 0);
                        GM_ST(uint32_t, (uint8_t *)&t179 + 164, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t179 + 0), t173);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t179 + 16), t176);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t179 + 64), t177);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t179 + 112), t178);
                        GM_ST(uint8_t, ((uint8_t *)&t179 + 160), t174);
                        GM_ST(uint64_t, ((uint8_t *)&t179 + 168), t175);
                        void * t180 = gm_l1;
                        gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 72));
                        gm_t9i5p4vfocfbn t182;
                        GM_ST(uint8_t, (uint8_t *)&t182 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t182 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t182 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t182 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t182 + 192, 0);
                        GM_ST(uint64_t, (uint8_t *)&t182 + 200, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)12ULL));
                        GM_ST(gm_tgroihbjsmdvm, ((uint8_t *)&t182 + 16), t179);
                        gm_b0_1 t183 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t172, &t182, t181);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t184 = gm_l21;
                        memset(&gm_l22, 0, sizeof gm_l22);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l22 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l22 + 16), t184);
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                void * t185 = gm_l0;
                void * t186 = gm_l1;
                gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t185, t186);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
                gm_l22 = GM_ZERO(gm_t7b7esi3n9r90);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 48);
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
__attribute__((aligned(4))) void gm_f_slice_dup5j25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_slice_dup5j25 F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    gm_tao63pk3r18v5 gm_l2; /* sl */
    void * gm_l3; /* s */
    gm_t88rcucg1b7uk gm_l4; /* usize_ty */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    uint64_t gm_l6; /* esz */
    uint64_t gm_l9; /* n */
    uint32_t gm_l11; /* d */
    uint8_t gm_l12; /* is_const */
    gm_t88rcucg1b7uk gm_l14; /* pointee */
    uint64_t gm_l15; /* n */
    void * gm_l17; /* x */
    uint8_t gm_l19; /* inclusive */
    void * gm_l20; /* x */
    uint32_t gm_l21; /* d */
    GM_STACK_CHECK(&F, 3613u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7b7esi3n9r90 gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_tbccvikg6b96e gm_l24;
    gm_tlehlk3mrhb8h gm_l25;
    gm_tfonjjajjj3jq gm_l26;
    gm_tfonjjajjj3jq gm_l27;
    uint8_t gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_t7b7esi3n9r90 gm_l30;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, ((uint8_t *)t19));
        gm_l3 = t20;
        void * t21 = gm_l3;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        gm_t88rcucg1b7uk t23 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
        {
            {
                {
                    {
                        void * t24 = gm_l3;
                        void * t25 = (void *)(((uint8_t *)t24) + 8);
                        void * t26 = gm_l1;
                        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
                        gm_f_kind_jcnt4hm((void *)&gm_l23, t25, GM_CONV(gm_csguankko4lmhd, t27));
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)10ULL));
                        if (!t29) {
                            goto gm_lb2;
                        }
                        gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l23) + 8) + 4));
                        gm_l5 = t30;
                        void * t31 = gm_l3;
                        gm_t88rcucg1b7uk t32 = gm_l5;
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t33 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
                        gm_l6 = t33;
                        gm_t88rcucg1b7uk t34 = gm_l4;
                        memset(&F.l7, 0, sizeof F.l7);
                        GM_ST(uint8_t, ((uint8_t *)&F.l7 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l7 + 16), t34);
                        memset(&F.l8, 0, sizeof F.l8);
                        void * t35 = gm_l3;
                        void * t36 = (void *)(((uint8_t *)t35) + 8);
                        void * t37 = GM_LD(void *, ((uint8_t *)a2));
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
                        gm_f_kind_jcnt4hm((void *)&gm_l25, t36, GM_CONV(gm_csguankko4lmhd, t38));
                        {
                            {
                                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                                if (!t40) {
                                    goto gm_lb4;
                                }
                                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                gm_l9 = t41;
                                void * t42 = gm_l3;
                                void * t43 = GM_LD(void *, ((uint8_t *)a2));
                                uint8_t t44 = gm_f_is_place_expr_6llket3(t42, t43);
                                uint8_t t45 = (uint8_t)!t44;
                                if (t45) {
                                    void * t46 = gm_l0;
                                    void * t47 = gm_l1;
                                    gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t46, t47);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                {
                                    void * t48 = gm_l0;
                                    void * t49 = GM_LD(void *, ((uint8_t *)a2));
                                    gm_f_place_oohr45n_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t48, t49);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l26))[56] != 0);
                                if (t50) {
                                    memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l26), 56);
                                } else {
                                    void * t51 = gm_l0;
                                    void * t52 = gm_l1;
                                    gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t51, t52);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                void * t53 = gm_l0;
                                void * t54 = (void *)((uint8_t *)&F.l10);
                                gm_f_mark_addressed_t8qojin(t53, t54);
                                {
                                    void * t55 = gm_l0;
                                    void * t56 = gm_l3;
                                    void * t57 = (void *)(((uint8_t *)t56) + 8);
                                    gm_t88rcucg1b7uk t58 = gm_l5;
                                    gm_tbngattl1fo51 t59;
                                    GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0));
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 4), t58);
                                    gm_tlehlk3mrhb8h t60;
                                    memset(&t60, 0, sizeof t60);
                                    GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)9ULL));
                                    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t60 + 8), t59);
                                    gm_t88rcucg1b7uk t61 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t57, &t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint32_t t62 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t55, t61);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l11 = t62;
                                }
                                {
                                    void * t63 = gm_l0;
                                    uint32_t t64 = gm_l11;
                                    gm_tlg23kb3oj23s t65 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l10));
                                    gm_tlpcrb3vu6o2d t66;
                                    GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), t64);
                                    GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t66 + 8), t65);
                                    void * t67 = gm_l1;
                                    gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t67) + 72));
                                    gm_t9i5p4vfocfbn t69;
                                    memset(&t69, 0, sizeof t69);
                                    GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)2ULL));
                                    GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t69 + 16), t66);
                                    gm_b0_1 t70 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t63, &t69, t68);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    uint32_t t71 = gm_l11;
                                    memset(&F.l7, 0, sizeof F.l7);
                                    GM_ST(uint8_t, ((uint8_t *)&F.l7 + 0), ((uint8_t)0ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&F.l7 + 16), t71);
                                }
                                {
                                    gm_t88rcucg1b7uk t72 = gm_l4;
                                    uint64_t t73 = gm_l9;
                                    gm_tfbnciphf3261 t74;
                                    GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t74 + 0), t72);
                                    GM_ST(uint64_t, ((uint8_t *)&t74 + 8), t73);
                                    gm_t7b7esi3n9r90 t75;
                                    GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t75 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t75 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t75 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t75 + 16), t74);
                                    GM_ST(uint8_t, (uint8_t *)&F.l8 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l8 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l8 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l8 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l8), t75);
                                    ((uint8_t *)&F.l8)[48] = 1;
                                }
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t77 = (uint8_t)(t76 == ((uint8_t)10ULL));
                                if (!t77) {
                                    goto gm_lb5;
                                }
                                uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 8));
                                gm_l12 = t78;
                                {
                                    void * t79 = gm_l0;
                                    void * t80 = GM_LD(void *, ((uint8_t *)a2));
                                    gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t79, t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l27))[56] != 0);
                                if (t81) {
                                    memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l27), 56);
                                } else {
                                    void * t82 = gm_l0;
                                    void * t83 = gm_l1;
                                    gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t82, t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                {
                                    void * t84 = gm_l0;
                                    gm_tb31k5l794t7p t85;
                                    GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t85 + 0), ((uint32_t)0ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t85 + 8), ((uint64_t)0ULL));
                                    gm_tfqmtuprvunod t86;
                                    memset(&t86, 0, sizeof t86);
                                    GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t86 + 16), t85);
                                    gm_tlg23kb3oj23s t87;
                                    gm_f_project_6hpd48e_sso7d0d((void *)&t87, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t86);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t88 = gm_l3;
                                    void * t89 = (void *)(((uint8_t *)t88) + 8);
                                    uint8_t t90 = gm_l12;
                                    gm_t88rcucg1b7uk t91 = gm_l5;
                                    gm_tbngattl1fo51 t92;
                                    GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t92 + 0), t90);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t92 + 4), t91);
                                    gm_tlehlk3mrhb8h t93;
                                    memset(&t93, 0, sizeof t93);
                                    GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)9ULL));
                                    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t93 + 8), t92);
                                    gm_t88rcucg1b7uk t94 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t89, &t93);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t95 = gm_l1;
                                    gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 72));
                                    gm_f_load_go4fgkp_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, t84, &t87, t94, t96);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t97 = gm_l0;
                                    void * t98 = gm_l0;
                                    gm_tlg23kb3oj23s t99 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l13));
                                    uint64_t t100 = gm_f_ptr_size_lig81gu_sso7d0d((void *)NULL, cx, NULL, t98);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tb31k5l794t7p t101;
                                    GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t101 + 0), ((uint32_t)1ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t101 + 8), t100);
                                    gm_tfqmtuprvunod t102;
                                    memset(&t102, 0, sizeof t102);
                                    GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t102 + 16), t101);
                                    gm_tlg23kb3oj23s t103;
                                    gm_f_project_6hpd48e_sso7d0d((void *)&t103, (void *)NULL, cx, NULL, &t99, &t102);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t88rcucg1b7uk t104 = gm_l4;
                                    void * t105 = gm_l1;
                                    gm_tl874t2atnlh3 t106 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t105) + 72));
                                    gm_t7b7esi3n9r90 t107;
                                    gm_f_load_go4fgkp_sso7d0d((void *)&t107, (void *)NULL, cx, NULL, t97, &t103, t104, t106);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&F.l8 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l8 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l8 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l8 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l8), t107);
                                    ((uint8_t *)&F.l8)[48] = 1;
                                }
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t109 = (uint8_t)(t108 == ((uint8_t)9ULL));
                                if (!t109) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        uint8_t t110 = (uint8_t)(GM_LD(void *, (((uint8_t *)a2) + 16)) != 0);
                                        if (t110) {
                                            goto gm_lb8;
                                        }
                                        gm_l28 = ((uint8_t)1);
                                        goto gm_lb7;
                                    }
gm_lb8:;
                                    {
                                        gm_l28 = ((uint8_t)0);
                                        goto gm_lb7;
                                    }
gm_lb9:;
                                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 507, 16);
                                }
gm_lb7:;
                                uint8_t t111 = gm_l28;
                                if (t111) {
                                    void * t112 = gm_l0;
                                    void * t113 = gm_l1;
                                    gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t112, t113);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
                                void * t114 = gm_l0;
                                void * t115 = GM_LD(void *, ((uint8_t *)a2));
                                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, t114, t115);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb6:;
                            {
                                uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 0));
                                uint8_t t117 = (uint8_t)(t116 == ((uint8_t)8ULL));
                                if (!t117) {
                                    goto gm_lb10;
                                }
                                gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l25) + 8) + 4));
                                gm_l14 = t118;
                                {
                                    {
                                        {
                                            void * t119 = gm_l3;
                                            void * t120 = (void *)(((uint8_t *)t119) + 8);
                                            gm_t88rcucg1b7uk t121 = gm_l14;
                                            gm_f_kind_jcnt4hm((void *)&gm_l29, t120, GM_CONV(gm_csguankko4lmhd, t121));
                                        }
                                        uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                        uint8_t t123 = (uint8_t)(t122 == ((uint8_t)11ULL));
                                        if (!t123) {
                                            goto gm_lb12;
                                        }
                                        uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                                        gm_l15 = t124;
                                        {
                                            void * t125 = gm_l0;
                                            void * t126 = GM_LD(void *, ((uint8_t *)a2));
                                            gm_f_expr_tp86bm9_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, t125, t126);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        {
                                            gm_t88rcucg1b7uk t127 = gm_l4;
                                            uint64_t t128 = gm_l15;
                                            gm_tfbnciphf3261 t129;
                                            GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t129 + 0), t127);
                                            GM_ST(uint64_t, ((uint8_t *)&t129 + 8), t128);
                                            gm_t7b7esi3n9r90 t130;
                                            GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t130 + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t130 + 8, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t130 + 32, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t130 + 40, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)1ULL));
                                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t130 + 16), t129);
                                            GM_ST(uint8_t, (uint8_t *)&F.l8 + 49, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l8 + 50, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l8 + 52, 0);
                                            GM_ST(uint64_t, (uint8_t *)&F.l8 + 56, 0);
                                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l8), t130);
                                            ((uint8_t *)&F.l8)[48] = 1;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    void * t131 = gm_l0;
                                    void * t132 = gm_l1;
                                    gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t131, t132);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_fdone;
                                }
gm_lb11:;
                                goto gm_lb3;
                            }
gm_lb10:;
                            {
                                void * t133 = gm_l0;
                                void * t134 = gm_l1;
                                gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t133, t134);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 491, 5);
                        }
gm_lb3:;
                    }
                    {
                        gm_t88rcucg1b7uk t135 = gm_l4;
                        gm_tfbnciphf3261 t136;
                        GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t136 + 0), t135);
                        GM_ST(uint64_t, ((uint8_t *)&t136 + 8), ((uint64_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&F.l16 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l16 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l16 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l16 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l16 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l16 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l16 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l16 + 16), t136);
                        {
                            {
                                uint8_t t137 = (uint8_t)(GM_LD(void *, (((uint8_t *)a2) + 8)) != 0);
                                if (!t137) {
                                    goto gm_lb15;
                                }
                                void * t138 = GM_LD(void *, (((uint8_t *)a2) + 8));
                                gm_l17 = t138;
                                void * t139 = gm_l0;
                                void * t140 = gm_l17;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l16, (void *)NULL, cx, NULL, t139, t140);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                        }
gm_lb14:;
                        gm_t88rcucg1b7uk t141 = gm_l4;
                        gm_tfbnciphf3261 t142;
                        GM_ST(uint32_t, (uint8_t *)&t142 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t142 + 0), t141);
                        GM_ST(uint64_t, ((uint8_t *)&t142 + 8), ((uint64_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&F.l18 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l18 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l18 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l18 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l18 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l18 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l18 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l18 + 16), t142);
                        uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)a2) + 24));
                        gm_l19 = t143;
                        {
                            {
                                uint8_t t144 = (uint8_t)(GM_LD(void *, (((uint8_t *)a2) + 16)) != 0);
                                if (!t144) {
                                    goto gm_lb17;
                                }
                                void * t145 = GM_LD(void *, (((uint8_t *)a2) + 16));
                                gm_l20 = t145;
                                void * t146 = gm_l0;
                                void * t147 = gm_l20;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l18, (void *)NULL, cx, NULL, t146, t147);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            uint8_t t148 = (uint8_t)((((uint8_t *)&F.l8))[48] != 0);
                            if (t148) {
                                memmove(((uint8_t *)&gm_l30), ((uint8_t *)&F.l8), 48);
                            } else {
                                void * t149 = gm_l0;
                                void * t150 = gm_l1;
                                gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t149, t150);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                            memmove(((uint8_t *)&F.l18), ((uint8_t *)&gm_l30), 48);
                            gm_l19 = ((uint8_t)0);
                        }
gm_lb16:;
                        void * t151 = gm_l0;
                        void * t152 = gm_l0;
                        uint32_t t153 = GM_LD(uint32_t, (((uint8_t *)t152) + 232));
                        uint32_t r154; bool o155 = __builtin_add_overflow(t153, ((uint32_t)1ULL), &r154);
                        if (o155) gm_trap("integer overflow in `+`", gm_src273937kcgkuc, 527, 5);
                        uint32_t t156 = r154;
                        GM_ST(uint32_t, (((uint8_t *)t151) + 232), t156);
                        void * t157 = gm_l0;
                        uint8_t t158 = gm_l19;
                        gm_t7b7esi3n9r90 t159 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                        gm_t7b7esi3n9r90 t160 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l18));
                        gm_tf8kfhcnval78 t161 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l8));
                        gm_thvv7nb91atip t162;
                        GM_ST(uint8_t, (uint8_t *)&t162 + 161, 0);
                        GM_ST(uint16_t, (uint8_t *)&t162 + 162, 0);
                        GM_ST(uint32_t, (uint8_t *)&t162 + 164, 0);
                        GM_ST(uint64_t, (uint8_t *)&t162 + 168, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t162 + 0), t159);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t162 + 48), t160);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t162 + 96), t161);
                        GM_ST(uint8_t, ((uint8_t *)&t162 + 160), t158);
                        gm_tkj0hg83g38nr t163;
                        GM_ST(uint8_t, (uint8_t *)&t163 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t163 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t163 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t163 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_thvv7nb91atip, ((uint8_t *)&t163 + 16), t162);
                        void * t164 = gm_l1;
                        gm_tl874t2atnlh3 t165 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t164) + 72));
                        gm_t9i5p4vfocfbn t166;
                        GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t166 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t166 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)26ULL));
                        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t166 + 16), t163);
                        gm_b0_1 t167 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t157, &t166, t165);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t168 = gm_l0;
                        void * t169 = gm_l1;
                        gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t169));
                        uint32_t t171 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t168, t170);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l21 = t171;
                    }
                    {
                        void * t172 = gm_l0;
                        uint32_t t173 = gm_l21;
                        uint8_t t174 = gm_l19;
                        uint64_t t175 = gm_l6;
                        gm_t7b7esi3n9r90 t176 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l7));
                        gm_t7b7esi3n9r90 t177 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                        gm_t7b7esi3n9r90 t178 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l18));
                        gm_tgroihbjsmdvm t179;
                        GM_ST(uint32_t, (uint8_t *)&t179 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t179 + 8, 0);
                        GM_ST(uint8_t, (uint8_t *)&t179 + 161, 0);
                        GM_ST(uint16_t, (uint8_t *)&t179 + 162, 0);
                        GM_ST(uint32_t, (uint8_t *)&t179 + 164, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t179 + 0), t173);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t179 + 16), t176);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t179 + 64), t177);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t179 + 112), t178);
                        GM_ST(uint8_t, ((uint8_t *)&t179 + 160), t174);
                        GM_ST(uint64_t, ((uint8_t *)&t179 + 168), t175);
                        void * t180 = gm_l1;
                        gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 72));
                        gm_t9i5p4vfocfbn t182;
                        GM_ST(uint8_t, (uint8_t *)&t182 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t182 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t182 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t182 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t182 + 192, 0);
                        GM_ST(uint64_t, (uint8_t *)&t182 + 200, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)12ULL));
                        GM_ST(gm_tgroihbjsmdvm, ((uint8_t *)&t182 + 16), t179);
                        gm_b0_1 t183 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t172, &t182, t181);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t184 = gm_l21;
                        memset(&gm_l22, 0, sizeof gm_l22);
                        GM_ST(uint8_t, ((uint8_t *)&gm_l22 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&gm_l22 + 16), t184);
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                void * t185 = gm_l0;
                void * t186 = gm_l1;
                gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t185, t186);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
                gm_l22 = GM_ZERO(gm_t7b7esi3n9r90);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 48);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_k90qtjr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmt_k90qtjr F;
    void * gm_l1; /* st */
    uint32_t gm_l2; /* l */
    void * gm_l3; /* init */
    void * gm_l4; /* x */
    uint8_t gm_l6; /* taken */
    void * gm_l7; /* last */
    uint32_t gm_l8; /* d */
    gm_b16_8 gm_l10; /* locals */
    void * gm_l11; /* init */
    gm_b16_8 gm_l13; /* offs */
    gm_b16_8 gm_l14; /* elems */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    gm_t9805qtonbsag gm_l18; /* x */
    uint32_t gm_l19; /* l */
    void * gm_l21; /* place */
    void * gm_l22; /* value */
    void * gm_l24; /* root */
    void * gm_l25; /* base */
    uint64_t gm_l29; /* k */
    uint32_t gm_l30; /* index */
    uint32_t gm_l31; /* d */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* j */
    void * gm_l36; /* base */
    uint32_t gm_l37; /* index */
    uint32_t gm_l38; /* d */
    gm_b16_8 gm_l41; /* places */
    void * gm_l42; /* value */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    void * gm_l46; /* x */
    void * gm_l47; /* q */
    uint32_t gm_l49; /* l */
    gm_b16_8 gm_l50; /* offs */
    gm_b16_8 gm_l51; /* elems */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* i */
    void * gm_l58; /* x */
    uint8_t gm_l59; /* is_err */
    gm_b16_8 gm_l61; /* insts */
    GM_STACK_CHECK(&F, 8412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l62;
    gm_tfonjjajjj3jq gm_l63;
    gm_tbccvikg6b96e gm_l64;
    gm_tlehlk3mrhb8h gm_l65;
    gm_tp0pp2cmr6tvd gm_l66;
    gm_tbccvikg6b96e gm_l67;
    gm_tfonjjajjj3jq gm_l68;
    gm_tfonjjajjj3jq gm_l69;
    uint8_t gm_l70;
    gm_tbccvikg6b96e gm_l71;
    gm_tlg23kb3oj23s gm_l72;
    gm_tfonjjajjj3jq gm_l73;
    gm_tbccvikg6b96e gm_l74;
    gm_tlehlk3mrhb8h gm_l75;
    gm_t30kh7ksmrtsb gm_l76;
    gm_tbccvikg6b96e gm_l77;
    {
        void * t49 = gm_l1;
        {
            {
                {
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)0ULL));
                    if (!t51) {
                        goto gm_lb2;
                    }
                    uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t49) + 8));
                    gm_l2 = t52;
                    void * t53 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 8));
                    gm_l3 = t53;
                    uint8_t t54 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                    if (t54) {
                        void * t55 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        gm_l4 = t55;
                    } else {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t56 = F.l0;
                        void * t57 = gm_l4;
                        uint32_t t58 = gm_l2;
                        gm_tbl8il92l97ut t59;
                        GM_ST(uint32_t, (uint8_t *)&t59 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t59 + 0), t57);
                        GM_ST(uint32_t, ((uint8_t *)&t59 + 8), t58);
                        gm_t5lf9i3n1r3co t60;
                        GM_ST(uint8_t, (uint8_t *)&t60 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t60 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t60 + 20, 0);
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t60), t59);
                        ((uint8_t *)&t60)[16] = 1;
                        GM_ST(gm_t5lf9i3n1r3co, (((uint8_t *)t56) + 240), t60);
                    }
                    void * t61 = F.l0;
                    GM_ST(uint8_t, (((uint8_t *)t61) + 264), ((uint8_t)0));
                    {
                        void * t62 = F.l0;
                        void * t63 = gm_l4;
                        gm_f_expr_tp86bm9((void *)&F.l5, (void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t64 = F.l0;
                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t64) + 264));
                    gm_l6 = t65;
                    {
                        void * t66 = F.l0;
                        gm_t5lf9i3n1r3co t67;
                        memset(&t67, 0, sizeof t67);
                        GM_ST(gm_t5lf9i3n1r3co, (((uint8_t *)t66) + 240), t67);
                    }
                    void * t68 = F.l0;
                    GM_ST(uint8_t, (((uint8_t *)t68) + 264), ((uint8_t)0));
                    void * t69 = F.l0;
                    void * t70 = gm_l4;
                    uint8_t t71 = gm_f_diverges_p3okmol(t69, t70);
                    if (t71) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t72 = F.l0;
                        void * t73 = GM_LD(void *, ((uint8_t *)t72));
                        void * t74 = gm_l4;
                        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                        gm_f_layout_a5ovnrm((void *)&gm_l62, (void *)NULL, cx, NULL, t73, t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)&gm_l62));
                    uint8_t t77 = ((t76 == ((uint64_t)0ULL)));
                    if (t77) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        {
                            uint8_t t78 = gm_l6;
                            if (!t78) {
                                goto gm_lb4;
                            }
                            void * t79 = F.l0;
                            uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t79) + 96) + 8));
                            uint8_t t81 = (t80 > ((uint64_t)0ULL));
                            if (!t81) {
                                goto gm_lb4;
                            }
                            void * t82 = F.l0;
                            void * t83 = GM_LD(void *, (((uint8_t *)t82) + 96));
                            uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)t82) + 96) + 8));
                            void * t85 = F.l0;
                            uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t85) + 96) + 8));
                            uint64_t x89 = t86;
                            uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                            if (o88) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 93, 33);
                            uint64_t t90 = r87;
                            if ((uintptr_t)t90 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t90, t84, gm_src273937kcgkuc, 93, 26);
                            void * t91 = (void *)(((uint8_t *)t83) + (uintptr_t)t90 * 224);
                            gm_l7 = t91;
                            {
                                {
                                    {
                                        void * t92 = gm_l7;
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t92) + 0));
                                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                                        if (!t94) {
                                            goto gm_lb6;
                                        }
                                        uint32_t t95 = GM_LD(uint32_t, (((uint8_t *)t92) + 16));
                                        gm_l8 = t95;
                                        memmove(((uint8_t *)&F.l9), ((((uint8_t *)t92) + 16) + 8), 56);
                                    }
                                    {
                                        uint32_t t96 = gm_l8;
                                        gm_t7b7esi3n9r90 t97 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l5));
                                        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&t97) + 0));
                                        uint8_t t99 = (uint8_t)(t98 == ((uint8_t)0ULL));
                                        if (t99) {
                                            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&t97) + 16));
                                            t99 = (uint8_t)(t100 == t96);
                                        }
                                        uint8_t t101 = (uint8_t)(t99);
                                        if (!t101) {
                                            goto gm_lb6;
                                        }
                                    }
                                    uint64_t t102 = GM_LD(uint64_t, ((((uint8_t *)&F.l9) + 40) + 8));
                                    uint8_t t103 = ((t102 == ((uint64_t)0ULL)));
                                    if (!t103) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint32_t t104 = gm_l2;
                                        gm_tu78tssgij60g t105 = GM_LD(gm_tu78tssgij60g, ((uint8_t *)&F.l9));
                                        uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&t105) + 0));
                                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
                                        if (t107) {
                                            uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)&t105) + 8));
                                            t107 = (uint8_t)(t108 == t104);
                                        }
                                        uint8_t t109 = (uint8_t)(t107);
                                        if (!t109) {
                                            goto gm_lb6;
                                        }
                                    }
                                    {
                                        void * t110 = F.l0;
                                        void * t111 = (void *)(((uint8_t *)t110) + 96);
                                        gm_tl1mt0n7v3pre t112;
                                        gm_f_pop_2qgfbfe((void *)&t112, t111);
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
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
                    {
                        void * t113 = F.l0;
                        uint32_t t114 = gm_l2;
                        gm_tlg23kb3oj23s t115;
                        gm_f_local_place_qnf3mb2((void *)&t115, t114);
                        gm_t7b7esi3n9r90 t116 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l5));
                        gm_t6fp3q71vjrmk t117;
                        GM_ST(uint64_t, (uint8_t *)&t117 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t117 + 0), t115);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t117 + 64), t116);
                        void * t118 = gm_l4;
                        gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t118) + 72));
                        gm_t9i5p4vfocfbn t120;
                        memset(&t120, 0, sizeof t120);
                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t120 + 16), t117);
                        gm_b0_1 t121 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t113, &t120, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)1ULL));
                    if (!t123) {
                        goto gm_lb7;
                    }
                    gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)t49) + 8));
                    gm_l10 = t124;
                    void * t125 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 16));
                    gm_l11 = t125;
                    {
                        void * t126 = F.l0;
                        void * t127 = gm_l11;
                        gm_f_operand_place_cdle4ls((void *)&gm_l63, (void *)NULL, cx, NULL, t126, t127);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l63))[56] != 0);
                    if (t128) {
                        memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l63), 56);
                    } else {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t129 = F.l0;
                        void * t130 = GM_LD(void *, ((uint8_t *)t129));
                        void * t131 = gm_l11;
                        gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t131));
                        gm_f_layout_a5ovnrm((void *)&gm_l64, (void *)NULL, cx, NULL, t130, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l64) + 16));
                    gm_l13 = t133;
                    {
                        {
                            void * t134 = F.l0;
                            void * t135 = GM_LD(void *, ((uint8_t *)t134));
                            void * t136 = (void *)(((uint8_t *)t135) + 8);
                            void * t137 = gm_l11;
                            gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                            gm_f_kind_jcnt4hm((void *)&gm_l65, t136, GM_CONV(gm_csguankko4lmhd, t138));
                            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)12ULL));
                            if (!t140) {
                                goto gm_lb9;
                            }
                            gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l65) + 8));
                            gm_l14 = t141;
                            gm_b16_8 t142 = gm_l10;
                            gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                            gm_l15 = t143;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t145 = gm_l16;
                                    uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t147 = (t145 < t146);
                                    if (!t147) {
                                        goto gm_lb10;
                                    }
                                    {
                                        uint64_t t148 = gm_l16;
                                        void * t149 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t151 = gm_l16;
                                        gm_t9805qtonbsag t152 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t149) + (uintptr_t)t151 * 8));
                                        gm_tp0pp2cmr6tvd t153;
                                        GM_ST(uint64_t, ((uint8_t *)&t153 + 0), t148);
                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t153 + 8), t152);
                                        gm_l66 = t153;
                                        {
                                            {
                                                uint64_t t154 = GM_LD(uint64_t, ((uint8_t *)&gm_l66));
                                                gm_l17 = t154;
                                                gm_t9805qtonbsag t155 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l66) + 8));
                                                gm_l18 = t155;
                                                uint8_t t156 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                                if (t156) {
                                                    uint32_t t157 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                                    gm_l19 = t157;
                                                } else {
                                                    goto gm_lb12;
                                                }
                                                {
                                                    void * t158 = F.l0;
                                                    void * t159 = GM_LD(void *, ((uint8_t *)t158));
                                                    void * t160 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                    uint64_t t162 = gm_l17;
                                                    if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_src273937kcgkuc, 107, 32);
                                                    gm_t88rcucg1b7uk t163 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t160) + (uintptr_t)t162 * 4));
                                                    gm_f_layout_a5ovnrm((void *)&gm_l67, (void *)NULL, cx, NULL, t159, t163);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                }
                                                uint64_t t164 = GM_LD(uint64_t, ((uint8_t *)&gm_l67));
                                                uint8_t t165 = ((t164 == ((uint64_t)0ULL)));
                                                if (t165) {
                                                    goto gm_lb12;
                                                }
                                                {
                                                    void * t166 = F.l0;
                                                    uint64_t t167 = gm_l17;
                                                    gm_tlg23kb3oj23s t168 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l12));
                                                    if (!((uint64_t)(t167) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src273937kcgkuc, 108, 48);
                                                    uint32_t t169 = (uint32_t)t167;
                                                    void * t170 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                    uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                    uint64_t t172 = gm_l17;
                                                    if ((uintptr_t)t172 >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)t172, t171, gm_src273937kcgkuc, 108, 59);
                                                    uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t170) + (uintptr_t)t172 * 8));
                                                    gm_tb31k5l794t7p t174;
                                                    GM_ST(uint32_t, (uint8_t *)&t174 + 4, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t174 + 0), t169);
                                                    GM_ST(uint64_t, ((uint8_t *)&t174 + 8), t173);
                                                    gm_tfqmtuprvunod t175;
                                                    memset(&t175, 0, sizeof t175);
                                                    GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t175 + 16), t174);
                                                    gm_tlg23kb3oj23s t176;
                                                    gm_f_project_6hpd48e((void *)&t176, (void *)NULL, cx, NULL, &t168, &t175);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                    void * t177 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                    uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                    uint64_t t179 = gm_l17;
                                                    if ((uintptr_t)t179 >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)t179, t178, gm_src273937kcgkuc, 108, 70);
                                                    gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t177) + (uintptr_t)t179 * 4));
                                                    void * t181 = gm_l11;
                                                    gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                                                    gm_f_load_go4fgkp((void *)&F.l20, (void *)NULL, cx, NULL, t166, &t176, t180, t182);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                }
                                                {
                                                    void * t183 = F.l0;
                                                    uint32_t t184 = gm_l19;
                                                    gm_tlg23kb3oj23s t185;
                                                    gm_f_local_place_qnf3mb2((void *)&t185, t184);
                                                    gm_t7b7esi3n9r90 t186 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l20));
                                                    gm_t6fp3q71vjrmk t187;
                                                    GM_ST(uint64_t, (uint8_t *)&t187 + 56, 0);
                                                    GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t187 + 0), t185);
                                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t187 + 64), t186);
                                                    void * t188 = gm_l11;
                                                    gm_tl874t2atnlh3 t189 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t188) + 72));
                                                    gm_t9i5p4vfocfbn t190;
                                                    memset(&t190, 0, sizeof t190);
                                                    GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)25ULL));
                                                    GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t190 + 16), t187);
                                                    gm_b0_1 t191 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t183, &t190, t189);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                }
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 105, 13);
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    uint64_t t192 = gm_l16;
                                    uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t193;
                                }
                            }
                            goto gm_ls194;
gm_ll144:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb10; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb12; }
                            }
                            goto gm_lad;
gm_ls194:;
gm_lb10:;
                            goto gm_lb8;
                        }
gm_lb9:;
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb8:;
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)2ULL));
                    if (!t196) {
                        goto gm_lb15;
                    }
                    void * t197 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    gm_l21 = t197;
                    void * t198 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 8));
                    gm_l22 = t198;
                    void * t199 = F.l0;
                    void * t200 = gm_l21;
                    uint8_t t201 = gm_f_bits_field_cdqu5on(t199, t200);
                    if (t201) {
                        {
                            gm_trqfvmjtt4sij t202;
                            gm_f_list_s1kpkpr((void *)&t202, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l23 = t202;
                        }
                        void * t203 = gm_l21;
                        gm_l24 = t203;
                        {
                            for (;;) {
                                void * t205 = F.l0;
                                void * t206 = gm_l24;
                                uint8_t t207 = gm_f_bits_field_cdqu5on(t205, t206);
                                if (!t207) {
                                    goto gm_lb16;
                                }
                                {
                                    void * t208 = (void *)((uint8_t *)&F.l23);
                                    void * t209 = gm_l24;
                                    gm_b0_1 t210 = gm_f_push_pf02nv6((void *)NULL, cx, NULL, t208, t209);
                                    if (gm_unw.kind) {
                                        goto gm_ll204;
                                    }
                                    {
                                        {
                                            void * t211 = gm_l24;
                                            uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t211) + 8) + 0));
                                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)19ULL));
                                            if (!t213) {
                                                goto gm_lb20;
                                            }
                                            void * t214 = GM_LD(void *, ((((uint8_t *)t211) + 8) + 8));
                                            gm_l25 = t214;
                                            void * t215 = gm_l25;
                                            gm_l24 = t215;
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        goto gm_lb16;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                            }
                        }
                        goto gm_ls216;
gm_ll204:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb16; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb18; }
                        }
                        goto gm_lad;
gm_ls216:;
gm_lb16:;
                        {
                            void * t217 = F.l0;
                            void * t218 = gm_l24;
                            gm_f_place_oohr45n((void *)&gm_l68, (void *)NULL, cx, NULL, t217, t218);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t219 = (uint8_t)((((uint8_t *)&gm_l68))[56] != 0);
                        if (t219) {
                            memmove(((uint8_t *)&F.l26), ((uint8_t *)&gm_l68), 56);
                        } else {
                            void * t220 = F.l0;
                            void * t221 = gm_l1;
                            void * t222 = gm_l21;
                            gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t222) + 72));
                            gm_b0_1 t224 = gm_f_escape_stmt_g02tr5c((void *)NULL, cx, NULL, t220, t221, t223);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        {
                            void * t225 = F.l0;
                            void * t226 = gm_l22;
                            gm_f_expr_tp86bm9((void *)&F.l27, (void *)NULL, cx, NULL, t225, t226);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t227 = F.l0;
                        void * t228 = gm_l22;
                        uint8_t t229 = gm_f_diverges_p3okmol(t227, t228);
                        if (t229) {
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        {
                            gm_trqfvmjtt4sij t230;
                            gm_f_list_0202sdh((void *)&t230, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l28 = t230;
                        }
                        {
                            void * t231 = (void *)((uint8_t *)&F.l28);
                            void * t232 = F.l0;
                            void * t233 = gm_l24;
                            gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t233));
                            void * t235 = gm_l21;
                            gm_tl874t2atnlh3 t236 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t235) + 72));
                            gm_t7b7esi3n9r90 t237;
                            gm_f_load_go4fgkp((void *)&t237, (void *)NULL, cx, NULL, t232, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l26)), t234, t236);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t238 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t231, &t237);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                        gm_l29 = t239;
                        {
                            for (;;) {
                                uint64_t t241 = gm_l29;
                                uint8_t t242 = (t241 > ((uint64_t)1ULL));
                                if (!t242) {
                                    goto gm_lb21;
                                }
                                {
                                    uint64_t t243 = gm_l29;
                                    uint64_t x246 = t243;
                                    uint64_t r244 = (uint64_t)(x246 - ((uint64_t)1ULL)); bool o245 = r244 > x246;
                                    if (o245) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 135, 21);
                                    uint64_t t247 = r244;
                                    gm_l29 = t247;
                                    {
                                        {
                                            void * t248 = GM_LD(void *, ((uint8_t *)&F.l23));
                                            uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                            uint64_t t250 = gm_l29;
                                            if ((uintptr_t)t250 >= (uintptr_t)(t249)) gm_trap_index((uintptr_t)t250, t249, gm_src273937kcgkuc, 136, 40);
                                            void * t251 = GM_LD(void *, (((uint8_t *)t248) + (uintptr_t)t250 * 8));
                                            uint8_t t252 = GM_LD(uint8_t, ((((uint8_t *)t251) + 8) + 0));
                                            uint8_t t253 = (uint8_t)(t252 == ((uint8_t)19ULL));
                                            if (!t253) {
                                                goto gm_lb25;
                                            }
                                            uint32_t t254 = GM_LD(uint32_t, (((((uint8_t *)t251) + 8) + 8) + 8));
                                            gm_l30 = t254;
                                            void * t255 = F.l0;
                                            void * t256 = GM_LD(void *, ((uint8_t *)&F.l23));
                                            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                            uint64_t t258 = gm_l29;
                                            if ((uintptr_t)t258 >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)t258, t257, gm_src273937kcgkuc, 137, 34);
                                            void * t259 = GM_LD(void *, (((uint8_t *)t256) + (uintptr_t)t258 * 8));
                                            gm_t88rcucg1b7uk t260 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t259));
                                            uint32_t t261 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t255, t260);
                                            if (gm_unw.kind) {
                                                goto gm_ll240;
                                            }
                                            gm_l31 = t261;
                                            {
                                                void * t262 = F.l0;
                                                uint32_t t263 = gm_l31;
                                                void * t264 = GM_LD(void *, ((uint8_t *)&F.l28));
                                                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                uint64_t x269 = t266;
                                                uint64_t r267 = (uint64_t)(x269 - ((uint64_t)1ULL)); bool o268 = r267 > x269;
                                                if (o268) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 138, 48);
                                                uint64_t t270 = r267;
                                                if ((uintptr_t)t270 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t270, t265, gm_src273937kcgkuc, 138, 41);
                                                uint32_t t271 = gm_l30;
                                                gm_t7b7esi3n9r90 t272 = GM_LD(gm_t7b7esi3n9r90, (((uint8_t *)t264) + (uintptr_t)t270 * 48));
                                                gm_tcpisgbff1dqv t273;
                                                GM_ST(uint32_t, (uint8_t *)&t273 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t273 + 8, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t273 + 68, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t273 + 72, 0);
                                                GM_ST(uint32_t, ((uint8_t *)&t273 + 0), t263);
                                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t273 + 16), t272);
                                                GM_ST(uint32_t, ((uint8_t *)&t273 + 64), t271);
                                                void * t274 = gm_l21;
                                                gm_tl874t2atnlh3 t275 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t274) + 72));
                                                gm_t9i5p4vfocfbn t276;
                                                memset(&t276, 0, sizeof t276);
                                                GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)21ULL));
                                                GM_ST(gm_tcpisgbff1dqv, ((uint8_t *)&t276 + 16), t273);
                                                gm_b0_1 t277 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t262, &t276, t275);
                                                if (gm_unw.kind) {
                                                    goto gm_ll240;
                                                }
                                            }
                                            {
                                                void * t278 = (void *)((uint8_t *)&F.l28);
                                                uint32_t t279 = gm_l31;
                                                gm_t7b7esi3n9r90 t280;
                                                memset(&t280, 0, sizeof t280);
                                                GM_ST(uint8_t, ((uint8_t *)&t280 + 0), ((uint8_t)0ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t280 + 16), t279);
                                                gm_b0_1 t281 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t278, &t280);
                                                if (gm_unw.kind) {
                                                    goto gm_ll240;
                                                }
                                            }
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                        goto gm_lb21;
                                    }
gm_lb24:;
                                }
gm_lb23:;
                            }
                        }
                        goto gm_ls282;
gm_ll240:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb21; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb23; }
                        }
                        goto gm_lad;
gm_ls282:;
gm_lb21:;
                        {
                            memmove(((uint8_t *)&F.l32), ((uint8_t *)&F.l27), 48);
                        }
                        gm_l34 = ((uint64_t)0ULL);
                        uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                        gm_l33 = t283;
                        {
                            for (;;) {
                                uint64_t t285 = gm_l34;
                                uint64_t t286 = gm_l33;
                                uint8_t t287 = (t285 < t286);
                                if (!t287) {
                                    goto gm_lb26;
                                }
                                {
                                    {
                                        {
                                            uint64_t t288 = gm_l34;
                                            gm_l35 = t288;
                                            {
                                                {
                                                    void * t289 = GM_LD(void *, ((uint8_t *)&F.l23));
                                                    uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                                    uint64_t t291 = gm_l35;
                                                    if ((uintptr_t)t291 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t291, t290, gm_src273937kcgkuc, 144, 43);
                                                    void * t292 = GM_LD(void *, (((uint8_t *)t289) + (uintptr_t)t291 * 8));
                                                    uint8_t t293 = GM_LD(uint8_t, ((((uint8_t *)t292) + 8) + 0));
                                                    uint8_t t294 = (uint8_t)(t293 == ((uint8_t)19ULL));
                                                    if (!t294) {
                                                        goto gm_lb32;
                                                    }
                                                    void * t295 = GM_LD(void *, ((((uint8_t *)t292) + 8) + 8));
                                                    gm_l36 = t295;
                                                    uint32_t t296 = GM_LD(uint32_t, (((((uint8_t *)t292) + 8) + 8) + 8));
                                                    gm_l37 = t296;
                                                    void * t297 = F.l0;
                                                    void * t298 = gm_l36;
                                                    gm_t88rcucg1b7uk t299 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t298));
                                                    uint32_t t300 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t297, t299);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll284;
                                                    }
                                                    gm_l38 = t300;
                                                    {
                                                        void * t301 = F.l0;
                                                        uint32_t t302 = gm_l38;
                                                        void * t303 = GM_LD(void *, ((uint8_t *)&F.l28));
                                                        uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                        uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                                        uint64_t x308 = t305;
                                                        uint64_t r306 = (uint64_t)(x308 - ((uint64_t)1ULL)); bool o307 = r306 > x308;
                                                        if (o307) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 146, 48);
                                                        uint64_t t309 = r306;
                                                        uint64_t t310 = gm_l35;
                                                        uint64_t x313 = t309;
                                                        uint64_t r311 = (uint64_t)(x313 - t310); bool o312 = r311 > x313;
                                                        if (o312) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 146, 48);
                                                        uint64_t t314 = r311;
                                                        if ((uintptr_t)t314 >= (uintptr_t)(t304)) gm_trap_index((uintptr_t)t314, t304, gm_src273937kcgkuc, 146, 41);
                                                        uint32_t t315 = gm_l37;
                                                        gm_t7b7esi3n9r90 t316 = GM_LD(gm_t7b7esi3n9r90, (((uint8_t *)t303) + (uintptr_t)t314 * 48));
                                                        gm_t7b7esi3n9r90 t317 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l32));
                                                        gm_t8rrrcunvsibs t318;
                                                        GM_ST(uint32_t, (uint8_t *)&t318 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t318 + 8, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t318 + 68, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t318 + 72, 0);
                                                        GM_ST(uint32_t, ((uint8_t *)&t318 + 0), t302);
                                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t318 + 16), t316);
                                                        GM_ST(uint32_t, ((uint8_t *)&t318 + 64), t315);
                                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t318 + 80), t317);
                                                        void * t319 = gm_l21;
                                                        gm_tl874t2atnlh3 t320 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t319) + 72));
                                                        gm_t9i5p4vfocfbn t321;
                                                        memset(&t321, 0, sizeof t321);
                                                        GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)22ULL));
                                                        GM_ST(gm_t8rrrcunvsibs, ((uint8_t *)&t321 + 16), t318);
                                                        gm_b0_1 t322 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t301, &t321, t320);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll284;
                                                        }
                                                    }
                                                    {
                                                        uint32_t t323 = gm_l38;
                                                        memset(&F.l32, 0, sizeof F.l32);
                                                        GM_ST(uint8_t, ((uint8_t *)&F.l32 + 0), ((uint8_t)0ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&F.l32 + 16), t323);
                                                    }
                                                    goto gm_lb31;
                                                }
gm_lb32:;
                                                goto gm_lb26;
                                            }
gm_lb31:;
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 143, 17);
                                    }
gm_lb29:;
                                }
gm_lb28:;
                                uint64_t t324 = gm_l34;
                                uint64_t t325 = (uint64_t)((uint64_t)t324 + (uint64_t)((uint64_t)1ULL));
                                gm_l34 = t325;
                            }
                        }
                        goto gm_ls326;
gm_ll284:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb26; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb28; }
                        }
                        goto gm_lad;
gm_ls326:;
gm_lb26:;
                        {
                            void * t327 = F.l0;
                            gm_tlg23kb3oj23s t328 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l26));
                            gm_t7b7esi3n9r90 t329 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l32));
                            gm_t6fp3q71vjrmk t330;
                            GM_ST(uint64_t, (uint8_t *)&t330 + 56, 0);
                            GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t330 + 0), t328);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t330 + 64), t329);
                            void * t331 = gm_l22;
                            gm_tl874t2atnlh3 t332 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t331) + 72));
                            gm_t9i5p4vfocfbn t333;
                            memset(&t333, 0, sizeof t333);
                            GM_ST(uint8_t, ((uint8_t *)&t333 + 0), ((uint8_t)25ULL));
                            GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t333 + 16), t330);
                            gm_b0_1 t334 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t327, &t333, t332);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t335 = F.l0;
                        void * t336 = gm_l21;
                        gm_f_place_oohr45n((void *)&gm_l69, (void *)NULL, cx, NULL, t335, t336);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t337 = (uint8_t)((((uint8_t *)&gm_l69))[56] != 0);
                    if (t337) {
                        memmove(((uint8_t *)&F.l39), ((uint8_t *)&gm_l69), 56);
                    } else {
                        void * t338 = F.l0;
                        void * t339 = gm_l1;
                        void * t340 = gm_l21;
                        gm_tl874t2atnlh3 t341 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t340) + 72));
                        gm_b0_1 t342 = gm_f_escape_stmt_g02tr5c((void *)NULL, cx, NULL, t338, t339, t341);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t343 = F.l0;
                        void * t344 = gm_l22;
                        gm_f_expr_tp86bm9((void *)&F.l40, (void *)NULL, cx, NULL, t343, t344);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t345 = F.l0;
                    void * t346 = gm_l22;
                    uint8_t t347 = gm_f_diverges_p3okmol(t345, t346);
                    if (t347) {
                        gm_l70 = ((uint8_t)1);
                    } else {
                        void * t348 = F.l0;
                        void * t349 = GM_LD(void *, ((uint8_t *)t348));
                        void * t350 = gm_l22;
                        gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t350));
                        gm_f_layout_a5ovnrm((void *)&gm_l71, (void *)NULL, cx, NULL, t349, t351);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t352 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                        uint8_t t353 = ((t352 == ((uint64_t)0ULL)));
                        gm_l70 = t353;
                    }
                    uint8_t t354 = gm_l70;
                    if (t354) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t355 = F.l0;
                        gm_tlg23kb3oj23s t356 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l39));
                        gm_t7b7esi3n9r90 t357 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l40));
                        gm_t6fp3q71vjrmk t358;
                        GM_ST(uint64_t, (uint8_t *)&t358 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t358 + 0), t356);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t358 + 64), t357);
                        void * t359 = gm_l22;
                        gm_tl874t2atnlh3 t360 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t359) + 72));
                        gm_t9i5p4vfocfbn t361;
                        memset(&t361, 0, sizeof t361);
                        GM_ST(uint8_t, ((uint8_t *)&t361 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t361 + 16), t358);
                        gm_b0_1 t362 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t355, &t361, t360);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t364 = (uint8_t)(t363 == ((uint8_t)3ULL));
                    if (!t364) {
                        goto gm_lb33;
                    }
                    gm_b16_8 t365 = GM_LD(gm_b16_8, (((uint8_t *)t49) + 8));
                    gm_l41 = t365;
                    void * t366 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 16));
                    gm_l42 = t366;
                    {
                        gm_trqfvmjtt4sij t367;
                        gm_f_list_mgqfh8v((void *)&t367, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l43 = t367;
                    }
                    gm_b16_8 t368 = gm_l41;
                    gm_l44 = t368;
                    gm_l45 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t370 = gm_l45;
                            uint64_t t371 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                            uint8_t t372 = (t370 < t371);
                            if (!t372) {
                                goto gm_lb34;
                            }
                            {
                                void * t373 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                uint64_t t375 = gm_l45;
                                {
                                    {
                                        void * t376 = GM_LD(void *, (((uint8_t *)t373) + (uintptr_t)t375 * 8));
                                        gm_l46 = t376;
                                        uint8_t t377 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l46)) != 0);
                                        if (t377) {
                                            void * t378 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                            gm_l47 = t378;
                                        } else {
                                            void * t379 = (void *)((uint8_t *)&F.l43);
                                            gm_tfonjjajjj3jq t380;
                                            memset(&t380, 0, sizeof t380);
                                            gm_b0_1 t381 = gm_f_push_2v345ri((void *)NULL, cx, NULL, t379, &t380);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                            goto gm_lb36;
                                        }
                                        void * t382 = F.l0;
                                        void * t383 = gm_l47;
                                        uint8_t t384 = gm_f_bits_field_cdqu5on(t382, t383);
                                        if (t384) {
                                            void * t385 = F.l0;
                                            void * t386 = gm_l1;
                                            void * t387 = gm_l42;
                                            gm_tl874t2atnlh3 t388 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t387) + 72));
                                            gm_b0_1 t389 = gm_f_escape_stmt_g02tr5c((void *)NULL, cx, NULL, t385, t386, t388);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                            F.ret = GM_ZERO(gm_b0_1);
                                            goto gm_fret;
                                        }
                                        {
                                            void * t390 = (void *)((uint8_t *)&F.l43);
                                            void * t391 = F.l0;
                                            void * t392 = gm_l47;
                                            gm_f_place_oohr45n((void *)&gm_l73, (void *)NULL, cx, NULL, t391, t392);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                            uint8_t t393 = (uint8_t)((((uint8_t *)&gm_l73))[56] != 0);
                                            if (t393) {
                                                memmove(((uint8_t *)&gm_l72), ((uint8_t *)&gm_l73), 56);
                                            } else {
                                                void * t394 = F.l0;
                                                void * t395 = gm_l1;
                                                void * t396 = gm_l42;
                                                gm_tl874t2atnlh3 t397 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t396) + 72));
                                                gm_b0_1 t398 = gm_f_escape_stmt_g02tr5c((void *)NULL, cx, NULL, t394, t395, t397);
                                                if (gm_unw.kind) {
                                                    goto gm_ll369;
                                                }
                                                F.ret = GM_ZERO(gm_b0_1);
                                                goto gm_fret;
                                            }
                                            gm_tlg23kb3oj23s t399 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l72));
                                            gm_tfonjjajjj3jq t400;
                                            GM_ST(uint8_t, (uint8_t *)&t400 + 57, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t400 + 58, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t400 + 60, 0);
                                            GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t400), t399);
                                            ((uint8_t *)&t400)[56] = 1;
                                            gm_b0_1 t401 = gm_f_push_2v345ri((void *)NULL, cx, NULL, t390, &t400);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                        }
                                        goto gm_lb37;
                                    }
gm_lb38:;
                                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 164, 13);
                                }
gm_lb37:;
                            }
gm_lb36:;
                            uint64_t t402 = gm_l45;
                            uint64_t t403 = (uint64_t)((uint64_t)t402 + (uint64_t)((uint64_t)1ULL));
                            gm_l45 = t403;
                        }
                    }
                    goto gm_ls404;
gm_ll369:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb34; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb36; }
                    }
                    goto gm_lad;
gm_ls404:;
gm_lb34:;
                    {
                        void * t405 = F.l0;
                        void * t406 = gm_l42;
                        gm_f_expr_tp86bm9((void *)&F.l48, (void *)NULL, cx, NULL, t405, t406);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t407 = F.l0;
                    void * t408 = gm_l42;
                    uint8_t t409 = gm_f_diverges_p3okmol(t407, t408);
                    if (t409) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    void * t410 = F.l0;
                    void * t411 = gm_l42;
                    gm_t88rcucg1b7uk t412 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t411));
                    uint32_t t413 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t410, t412);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l49 = t413;
                    {
                        void * t414 = F.l0;
                        uint32_t t415 = gm_l49;
                        gm_tlg23kb3oj23s t416;
                        gm_f_local_place_qnf3mb2((void *)&t416, t415);
                        gm_t7b7esi3n9r90 t417 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l48));
                        gm_t6fp3q71vjrmk t418;
                        GM_ST(uint64_t, (uint8_t *)&t418 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t418 + 0), t416);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t418 + 64), t417);
                        void * t419 = gm_l42;
                        gm_tl874t2atnlh3 t420 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t419) + 72));
                        gm_t9i5p4vfocfbn t421;
                        memset(&t421, 0, sizeof t421);
                        GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t421 + 16), t418);
                        gm_b0_1 t422 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t414, &t421, t420);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t423 = F.l0;
                        void * t424 = GM_LD(void *, ((uint8_t *)t423));
                        void * t425 = gm_l42;
                        gm_t88rcucg1b7uk t426 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t425));
                        gm_f_layout_a5ovnrm((void *)&gm_l74, (void *)NULL, cx, NULL, t424, t426);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t427 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l74) + 16));
                    gm_l50 = t427;
                    {
                        {
                            void * t428 = F.l0;
                            void * t429 = GM_LD(void *, ((uint8_t *)t428));
                            void * t430 = (void *)(((uint8_t *)t429) + 8);
                            void * t431 = gm_l42;
                            gm_t88rcucg1b7uk t432 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t431));
                            gm_f_kind_jcnt4hm((void *)&gm_l75, t430, GM_CONV(gm_csguankko4lmhd, t432));
                            uint8_t t433 = GM_LD(uint8_t, (((uint8_t *)&gm_l75) + 0));
                            uint8_t t434 = (uint8_t)(t433 == ((uint8_t)12ULL));
                            if (!t434) {
                                goto gm_lb40;
                            }
                            gm_b16_8 t435 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l75) + 8));
                            gm_l51 = t435;
                            gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                            gm_b16_8 t437 = GM_LD(gm_b16_8, ((uint8_t *)&t436));
                            gm_l52 = t437;
                            gm_l53 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t439 = gm_l53;
                                    uint64_t t440 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                    uint8_t t441 = (t439 < t440);
                                    if (!t441) {
                                        goto gm_lb41;
                                    }
                                    {
                                        {
                                            uint64_t t442 = gm_l53;
                                            void * t443 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                            uint64_t t445 = gm_l53;
                                            gm_tfonjjajjj3jq t446 = GM_LD(gm_tfonjjajjj3jq, (((uint8_t *)t443) + (uintptr_t)t445 * 64));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l76 + 0), t442);
                                            GM_ST(gm_tfonjjajjj3jq, ((uint8_t *)&gm_l76 + 8), t446);
                                        }
                                        {
                                            {
                                                uint64_t t447 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                                gm_l54 = t447;
                                                {
                                                    memmove(((uint8_t *)&F.l55), (((uint8_t *)&gm_l76) + 8), 64);
                                                }
                                                uint8_t t448 = (uint8_t)((((uint8_t *)&F.l55))[56] != 0);
                                                if (t448) {
                                                    memmove(((uint8_t *)&F.l56), ((uint8_t *)&F.l55), 56);
                                                } else {
                                                    goto gm_lb43;
                                                }
                                                {
                                                    void * t449 = F.l0;
                                                    void * t450 = GM_LD(void *, ((uint8_t *)t449));
                                                    void * t451 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                                    uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                                    uint64_t t453 = gm_l54;
                                                    if ((uintptr_t)t453 >= (uintptr_t)(t452)) gm_trap_index((uintptr_t)t453, t452, gm_src273937kcgkuc, 186, 32);
                                                    gm_t88rcucg1b7uk t454 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t451) + (uintptr_t)t453 * 4));
                                                    gm_f_layout_a5ovnrm((void *)&gm_l77, (void *)NULL, cx, NULL, t450, t454);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                }
                                                uint64_t t455 = GM_LD(uint64_t, ((uint8_t *)&gm_l77));
                                                uint8_t t456 = ((t455 == ((uint64_t)0ULL)));
                                                if (t456) {
                                                    goto gm_lb43;
                                                }
                                                {
                                                    void * t457 = F.l0;
                                                    uint32_t t458 = gm_l49;
                                                    gm_tlg23kb3oj23s t459;
                                                    gm_f_local_place_qnf3mb2((void *)&t459, t458);
                                                    uint64_t t460 = gm_l54;
                                                    if (!((uint64_t)(t460) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src273937kcgkuc, 187, 61);
                                                    uint32_t t461 = (uint32_t)t460;
                                                    void * t462 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                    uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                    uint64_t t464 = gm_l54;
                                                    if ((uintptr_t)t464 >= (uintptr_t)(t463)) gm_trap_index((uintptr_t)t464, t463, gm_src273937kcgkuc, 187, 72);
                                                    uint64_t t465 = GM_LD(uint64_t, (((uint8_t *)t462) + (uintptr_t)t464 * 8));
                                                    gm_tb31k5l794t7p t466;
                                                    GM_ST(uint32_t, (uint8_t *)&t466 + 4, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t466 + 0), t461);
                                                    GM_ST(uint64_t, ((uint8_t *)&t466 + 8), t465);
                                                    gm_tfqmtuprvunod t467;
                                                    memset(&t467, 0, sizeof t467);
                                                    GM_ST(uint8_t, ((uint8_t *)&t467 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t467 + 16), t466);
                                                    gm_tlg23kb3oj23s t468;
                                                    gm_f_project_6hpd48e((void *)&t468, (void *)NULL, cx, NULL, &t459, &t467);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                    void * t469 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                                    uint64_t t470 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                                    uint64_t t471 = gm_l54;
                                                    if ((uintptr_t)t471 >= (uintptr_t)(t470)) gm_trap_index((uintptr_t)t471, t470, gm_src273937kcgkuc, 187, 83);
                                                    gm_t88rcucg1b7uk t472 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t469) + (uintptr_t)t471 * 4));
                                                    void * t473 = gm_l42;
                                                    gm_tl874t2atnlh3 t474 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t473) + 72));
                                                    gm_f_load_go4fgkp((void *)&F.l57, (void *)NULL, cx, NULL, t457, &t468, t472, t474);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                }
                                                {
                                                    void * t475 = F.l0;
                                                    gm_tlg23kb3oj23s t476 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l56));
                                                    gm_t7b7esi3n9r90 t477 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l57));
                                                    gm_t6fp3q71vjrmk t478;
                                                    GM_ST(uint64_t, (uint8_t *)&t478 + 56, 0);
                                                    GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t478 + 0), t476);
                                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t478 + 64), t477);
                                                    void * t479 = gm_l42;
                                                    gm_tl874t2atnlh3 t480 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t479) + 72));
                                                    gm_t9i5p4vfocfbn t481;
                                                    memset(&t481, 0, sizeof t481);
                                                    GM_ST(uint8_t, ((uint8_t *)&t481 + 0), ((uint8_t)25ULL));
                                                    GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t481 + 16), t478);
                                                    gm_b0_1 t482 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t475, &t481, t480);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                }
                                                goto gm_lb44;
                                            }
gm_lb45:;
                                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 184, 13);
                                        }
gm_lb44:;
                                    }
gm_lb43:;
                                    uint64_t t483 = gm_l53;
                                    uint64_t t484 = (uint64_t)((uint64_t)t483 + (uint64_t)((uint64_t)1ULL));
                                    gm_l53 = t484;
                                }
                            }
                            goto gm_ls485;
gm_ll438:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb41; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb43; }
                            }
                            goto gm_lad;
gm_ls485:;
gm_lb41:;
                            goto gm_lb39;
                        }
gm_lb40:;
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb39:;
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t487 = (uint8_t)(t486 == ((uint8_t)4ULL));
                    if (!t487) {
                        goto gm_lb46;
                    }
                    void * t488 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    gm_l58 = t488;
                    void * t489 = F.l0;
                    void * t490 = gm_l58;
                    gm_t7b7esi3n9r90 t491;
                    gm_f_expr_tp86bm9((void *)&t491, (void *)NULL, cx, NULL, t489, t490);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb46:;
                {
                    uint8_t t492 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t493 = (uint8_t)(t492 == ((uint8_t)5ULL));
                    if (!t493) {
                        goto gm_lb47;
                    }
                    uint8_t t494 = GM_LD(uint8_t, (((uint8_t *)t49) + 8));
                    gm_l59 = t494;
                    void * t495 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 8));
                    F.l60 = t495;
                    void * t496 = F.l0;
                    gm_closure t497 = ((gm_closure){(void *)gm_f_fn_ojgkr7b, (void *)&F.h, cx});
                    gm_b16_8 t498 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t496, t497);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l61 = t498;
                    {
                        void * t499 = F.l0;
                        uint8_t t500 = gm_l59;
                        gm_b16_8 t501 = gm_l61;
                        gm_thervm8j23qet t502;
                        GM_ST(uint8_t, (uint8_t *)&t502 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t502 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t502 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t502 + 0), t500);
                        GM_ST(gm_b16_8, ((uint8_t *)&t502 + 8), t501);
                        void * t503 = F.l60;
                        gm_tl874t2atnlh3 t504 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t503) + 72));
                        gm_t9i5p4vfocfbn t505;
                        memset(&t505, 0, sizeof t505);
                        GM_ST(uint8_t, ((uint8_t *)&t505 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_thervm8j23qet, ((uint8_t *)&t505 + 16), t502);
                        gm_b0_1 t506 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t499, &t505, t504);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb47:;
                gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 80, 5);
            }
        }
gm_lb1:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_stmt_k90qtjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmt_k90qtjr F;
    void * gm_l1; /* st */
    uint32_t gm_l2; /* l */
    void * gm_l3; /* init */
    void * gm_l4; /* x */
    uint8_t gm_l6; /* taken */
    void * gm_l7; /* last */
    uint32_t gm_l8; /* d */
    gm_b16_8 gm_l10; /* locals */
    void * gm_l11; /* init */
    gm_b16_8 gm_l13; /* offs */
    gm_b16_8 gm_l14; /* elems */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    gm_t9805qtonbsag gm_l18; /* x */
    uint32_t gm_l19; /* l */
    void * gm_l21; /* place */
    void * gm_l22; /* value */
    void * gm_l24; /* root */
    void * gm_l25; /* base */
    uint64_t gm_l29; /* k */
    uint32_t gm_l30; /* index */
    uint32_t gm_l31; /* d */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* j */
    void * gm_l36; /* base */
    uint32_t gm_l37; /* index */
    uint32_t gm_l38; /* d */
    gm_b16_8 gm_l41; /* places */
    void * gm_l42; /* value */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    void * gm_l46; /* x */
    void * gm_l47; /* q */
    uint32_t gm_l49; /* l */
    gm_b16_8 gm_l50; /* offs */
    gm_b16_8 gm_l51; /* elems */
    gm_b16_8 gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* i */
    void * gm_l58; /* x */
    uint8_t gm_l59; /* is_err */
    gm_b16_8 gm_l61; /* insts */
    GM_STACK_CHECK(&F, 8412u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l62;
    gm_tfonjjajjj3jq gm_l63;
    gm_tbccvikg6b96e gm_l64;
    gm_tlehlk3mrhb8h gm_l65;
    gm_tp0pp2cmr6tvd gm_l66;
    gm_tbccvikg6b96e gm_l67;
    gm_tfonjjajjj3jq gm_l68;
    gm_tfonjjajjj3jq gm_l69;
    uint8_t gm_l70;
    gm_tbccvikg6b96e gm_l71;
    gm_tlg23kb3oj23s gm_l72;
    gm_tfonjjajjj3jq gm_l73;
    gm_tbccvikg6b96e gm_l74;
    gm_tlehlk3mrhb8h gm_l75;
    gm_t30kh7ksmrtsb gm_l76;
    gm_tbccvikg6b96e gm_l77;
    {
        void * t49 = gm_l1;
        {
            {
                {
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)0ULL));
                    if (!t51) {
                        goto gm_lb2;
                    }
                    uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t49) + 8));
                    gm_l2 = t52;
                    void * t53 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 8));
                    gm_l3 = t53;
                    uint8_t t54 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                    if (t54) {
                        void * t55 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        gm_l4 = t55;
                    } else {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t56 = F.l0;
                        void * t57 = gm_l4;
                        uint32_t t58 = gm_l2;
                        gm_tbl8il92l97ut t59;
                        GM_ST(uint32_t, (uint8_t *)&t59 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t59 + 0), t57);
                        GM_ST(uint32_t, ((uint8_t *)&t59 + 8), t58);
                        gm_t5lf9i3n1r3co t60;
                        GM_ST(uint8_t, (uint8_t *)&t60 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t60 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t60 + 20, 0);
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t60), t59);
                        ((uint8_t *)&t60)[16] = 1;
                        GM_ST(gm_t5lf9i3n1r3co, (((uint8_t *)t56) + 240), t60);
                    }
                    void * t61 = F.l0;
                    GM_ST(uint8_t, (((uint8_t *)t61) + 264), ((uint8_t)0));
                    {
                        void * t62 = F.l0;
                        void * t63 = gm_l4;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t64 = F.l0;
                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)t64) + 264));
                    gm_l6 = t65;
                    {
                        void * t66 = F.l0;
                        gm_t5lf9i3n1r3co t67;
                        memset(&t67, 0, sizeof t67);
                        GM_ST(gm_t5lf9i3n1r3co, (((uint8_t *)t66) + 240), t67);
                    }
                    void * t68 = F.l0;
                    GM_ST(uint8_t, (((uint8_t *)t68) + 264), ((uint8_t)0));
                    void * t69 = F.l0;
                    void * t70 = gm_l4;
                    uint8_t t71 = gm_f_diverges_p3okmol(t69, t70);
                    if (t71) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t72 = F.l0;
                        void * t73 = GM_LD(void *, ((uint8_t *)t72));
                        void * t74 = gm_l4;
                        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l62, (void *)NULL, cx, NULL, t73, t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t76 = GM_LD(uint64_t, ((uint8_t *)&gm_l62));
                    uint8_t t77 = ((t76 == ((uint64_t)0ULL)));
                    if (t77) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        {
                            uint8_t t78 = gm_l6;
                            if (!t78) {
                                goto gm_lb4;
                            }
                            void * t79 = F.l0;
                            uint64_t t80 = GM_LD(uint64_t, ((((uint8_t *)t79) + 96) + 8));
                            uint8_t t81 = (t80 > ((uint64_t)0ULL));
                            if (!t81) {
                                goto gm_lb4;
                            }
                            void * t82 = F.l0;
                            void * t83 = GM_LD(void *, (((uint8_t *)t82) + 96));
                            uint64_t t84 = GM_LD(uint64_t, ((((uint8_t *)t82) + 96) + 8));
                            void * t85 = F.l0;
                            uint64_t t86 = GM_LD(uint64_t, ((((uint8_t *)t85) + 96) + 8));
                            uint64_t x89 = t86;
                            uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                            if (o88) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 93, 33);
                            uint64_t t90 = r87;
                            if ((uintptr_t)t90 >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)t90, t84, gm_src273937kcgkuc, 93, 26);
                            void * t91 = (void *)(((uint8_t *)t83) + (uintptr_t)t90 * 224);
                            gm_l7 = t91;
                            {
                                {
                                    {
                                        void * t92 = gm_l7;
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t92) + 0));
                                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                                        if (!t94) {
                                            goto gm_lb6;
                                        }
                                        uint32_t t95 = GM_LD(uint32_t, (((uint8_t *)t92) + 16));
                                        gm_l8 = t95;
                                        memmove(((uint8_t *)&F.l9), ((((uint8_t *)t92) + 16) + 8), 56);
                                    }
                                    {
                                        uint32_t t96 = gm_l8;
                                        gm_t7b7esi3n9r90 t97 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l5));
                                        uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&t97) + 0));
                                        uint8_t t99 = (uint8_t)(t98 == ((uint8_t)0ULL));
                                        if (t99) {
                                            uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)&t97) + 16));
                                            t99 = (uint8_t)(t100 == t96);
                                        }
                                        uint8_t t101 = (uint8_t)(t99);
                                        if (!t101) {
                                            goto gm_lb6;
                                        }
                                    }
                                    uint64_t t102 = GM_LD(uint64_t, ((((uint8_t *)&F.l9) + 40) + 8));
                                    uint8_t t103 = ((t102 == ((uint64_t)0ULL)));
                                    if (!t103) {
                                        goto gm_lb6;
                                    }
                                    {
                                        uint32_t t104 = gm_l2;
                                        gm_tu78tssgij60g t105 = GM_LD(gm_tu78tssgij60g, ((uint8_t *)&F.l9));
                                        uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&t105) + 0));
                                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
                                        if (t107) {
                                            uint32_t t108 = GM_LD(uint32_t, (((uint8_t *)&t105) + 8));
                                            t107 = (uint8_t)(t108 == t104);
                                        }
                                        uint8_t t109 = (uint8_t)(t107);
                                        if (!t109) {
                                            goto gm_lb6;
                                        }
                                    }
                                    {
                                        void * t110 = F.l0;
                                        void * t111 = (void *)(((uint8_t *)t110) + 96);
                                        gm_tl1mt0n7v3pre t112;
                                        gm_f_pop_2qgfbfe((void *)&t112, t111);
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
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
                    {
                        void * t113 = F.l0;
                        uint32_t t114 = gm_l2;
                        gm_tlg23kb3oj23s t115;
                        gm_f_local_place_qnf3mb2((void *)&t115, t114);
                        gm_t7b7esi3n9r90 t116 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l5));
                        gm_t6fp3q71vjrmk t117;
                        GM_ST(uint64_t, (uint8_t *)&t117 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t117 + 0), t115);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t117 + 64), t116);
                        void * t118 = gm_l4;
                        gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t118) + 72));
                        gm_t9i5p4vfocfbn t120;
                        memset(&t120, 0, sizeof t120);
                        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t120 + 16), t117);
                        gm_b0_1 t121 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t113, &t120, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t123 = (uint8_t)(t122 == ((uint8_t)1ULL));
                    if (!t123) {
                        goto gm_lb7;
                    }
                    gm_b16_8 t124 = GM_LD(gm_b16_8, (((uint8_t *)t49) + 8));
                    gm_l10 = t124;
                    void * t125 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 16));
                    gm_l11 = t125;
                    {
                        void * t126 = F.l0;
                        void * t127 = gm_l11;
                        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, t126, t127);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l63))[56] != 0);
                    if (t128) {
                        memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l63), 56);
                    } else {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t129 = F.l0;
                        void * t130 = GM_LD(void *, ((uint8_t *)t129));
                        void * t131 = gm_l11;
                        gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t131));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l64, (void *)NULL, cx, NULL, t130, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l64) + 16));
                    gm_l13 = t133;
                    {
                        {
                            void * t134 = F.l0;
                            void * t135 = GM_LD(void *, ((uint8_t *)t134));
                            void * t136 = (void *)(((uint8_t *)t135) + 8);
                            void * t137 = gm_l11;
                            gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                            gm_f_kind_jcnt4hm((void *)&gm_l65, t136, GM_CONV(gm_csguankko4lmhd, t138));
                            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l65) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)12ULL));
                            if (!t140) {
                                goto gm_lb9;
                            }
                            gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l65) + 8));
                            gm_l14 = t141;
                            gm_b16_8 t142 = gm_l10;
                            gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&t142));
                            gm_l15 = t143;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t145 = gm_l16;
                                    uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t147 = (t145 < t146);
                                    if (!t147) {
                                        goto gm_lb10;
                                    }
                                    {
                                        uint64_t t148 = gm_l16;
                                        void * t149 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t151 = gm_l16;
                                        gm_t9805qtonbsag t152 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t149) + (uintptr_t)t151 * 8));
                                        gm_tp0pp2cmr6tvd t153;
                                        GM_ST(uint64_t, ((uint8_t *)&t153 + 0), t148);
                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t153 + 8), t152);
                                        gm_l66 = t153;
                                        {
                                            {
                                                uint64_t t154 = GM_LD(uint64_t, ((uint8_t *)&gm_l66));
                                                gm_l17 = t154;
                                                gm_t9805qtonbsag t155 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l66) + 8));
                                                gm_l18 = t155;
                                                uint8_t t156 = (uint8_t)((((uint8_t *)&gm_l18))[4] != 0);
                                                if (t156) {
                                                    uint32_t t157 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                                    gm_l19 = t157;
                                                } else {
                                                    goto gm_lb12;
                                                }
                                                {
                                                    void * t158 = F.l0;
                                                    void * t159 = GM_LD(void *, ((uint8_t *)t158));
                                                    void * t160 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                    uint64_t t162 = gm_l17;
                                                    if ((uintptr_t)t162 >= (uintptr_t)(t161)) gm_trap_index((uintptr_t)t162, t161, gm_src273937kcgkuc, 107, 32);
                                                    gm_t88rcucg1b7uk t163 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t160) + (uintptr_t)t162 * 4));
                                                    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l67, (void *)NULL, cx, NULL, t159, t163);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                }
                                                uint64_t t164 = GM_LD(uint64_t, ((uint8_t *)&gm_l67));
                                                uint8_t t165 = ((t164 == ((uint64_t)0ULL)));
                                                if (t165) {
                                                    goto gm_lb12;
                                                }
                                                {
                                                    void * t166 = F.l0;
                                                    uint64_t t167 = gm_l17;
                                                    gm_tlg23kb3oj23s t168 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l12));
                                                    if (!((uint64_t)(t167) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src273937kcgkuc, 108, 48);
                                                    uint32_t t169 = (uint32_t)t167;
                                                    void * t170 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                                    uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                                    uint64_t t172 = gm_l17;
                                                    if ((uintptr_t)t172 >= (uintptr_t)(t171)) gm_trap_index((uintptr_t)t172, t171, gm_src273937kcgkuc, 108, 59);
                                                    uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t170) + (uintptr_t)t172 * 8));
                                                    gm_tb31k5l794t7p t174;
                                                    GM_ST(uint32_t, (uint8_t *)&t174 + 4, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t174 + 0), t169);
                                                    GM_ST(uint64_t, ((uint8_t *)&t174 + 8), t173);
                                                    gm_tfqmtuprvunod t175;
                                                    memset(&t175, 0, sizeof t175);
                                                    GM_ST(uint8_t, ((uint8_t *)&t175 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t175 + 16), t174);
                                                    gm_tlg23kb3oj23s t176;
                                                    gm_f_project_6hpd48e_sso7d0d((void *)&t176, (void *)NULL, cx, NULL, &t168, &t175);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                    void * t177 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                    uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                    uint64_t t179 = gm_l17;
                                                    if ((uintptr_t)t179 >= (uintptr_t)(t178)) gm_trap_index((uintptr_t)t179, t178, gm_src273937kcgkuc, 108, 70);
                                                    gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t177) + (uintptr_t)t179 * 4));
                                                    void * t181 = gm_l11;
                                                    gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                                                    gm_f_load_go4fgkp_sso7d0d((void *)&F.l20, (void *)NULL, cx, NULL, t166, &t176, t180, t182);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                }
                                                {
                                                    void * t183 = F.l0;
                                                    uint32_t t184 = gm_l19;
                                                    gm_tlg23kb3oj23s t185;
                                                    gm_f_local_place_qnf3mb2((void *)&t185, t184);
                                                    gm_t7b7esi3n9r90 t186 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l20));
                                                    gm_t6fp3q71vjrmk t187;
                                                    GM_ST(uint64_t, (uint8_t *)&t187 + 56, 0);
                                                    GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t187 + 0), t185);
                                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t187 + 64), t186);
                                                    void * t188 = gm_l11;
                                                    gm_tl874t2atnlh3 t189 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t188) + 72));
                                                    gm_t9i5p4vfocfbn t190;
                                                    memset(&t190, 0, sizeof t190);
                                                    GM_ST(uint8_t, ((uint8_t *)&t190 + 0), ((uint8_t)25ULL));
                                                    GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t190 + 16), t187);
                                                    gm_b0_1 t191 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t183, &t190, t189);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll144;
                                                    }
                                                }
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 105, 13);
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    uint64_t t192 = gm_l16;
                                    uint64_t t193 = (uint64_t)((uint64_t)t192 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t193;
                                }
                            }
                            goto gm_ls194;
gm_ll144:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb10; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb12; }
                            }
                            goto gm_lad;
gm_ls194:;
gm_lb10:;
                            goto gm_lb8;
                        }
gm_lb9:;
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb8:;
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t196 = (uint8_t)(t195 == ((uint8_t)2ULL));
                    if (!t196) {
                        goto gm_lb15;
                    }
                    void * t197 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    gm_l21 = t197;
                    void * t198 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 8));
                    gm_l22 = t198;
                    void * t199 = F.l0;
                    void * t200 = gm_l21;
                    uint8_t t201 = gm_f_bits_field_cdqu5on(t199, t200);
                    if (t201) {
                        {
                            gm_trqfvmjtt4sij t202;
                            gm_f_list_s1kpkpr_sso7d0d((void *)&t202, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l23 = t202;
                        }
                        void * t203 = gm_l21;
                        gm_l24 = t203;
                        {
                            for (;;) {
                                void * t205 = F.l0;
                                void * t206 = gm_l24;
                                uint8_t t207 = gm_f_bits_field_cdqu5on(t205, t206);
                                if (!t207) {
                                    goto gm_lb16;
                                }
                                {
                                    void * t208 = (void *)((uint8_t *)&F.l23);
                                    void * t209 = gm_l24;
                                    gm_b0_1 t210 = gm_f_push_pf02nv6_sso7d0d((void *)NULL, cx, NULL, t208, t209);
                                    if (gm_unw.kind) {
                                        goto gm_ll204;
                                    }
                                    {
                                        {
                                            void * t211 = gm_l24;
                                            uint8_t t212 = GM_LD(uint8_t, ((((uint8_t *)t211) + 8) + 0));
                                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)19ULL));
                                            if (!t213) {
                                                goto gm_lb20;
                                            }
                                            void * t214 = GM_LD(void *, ((((uint8_t *)t211) + 8) + 8));
                                            gm_l25 = t214;
                                            void * t215 = gm_l25;
                                            gm_l24 = t215;
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        goto gm_lb16;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                            }
                        }
                        goto gm_ls216;
gm_ll204:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb16; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb18; }
                        }
                        goto gm_lad;
gm_ls216:;
gm_lb16:;
                        {
                            void * t217 = F.l0;
                            void * t218 = gm_l24;
                            gm_f_place_oohr45n_sso7d0d((void *)&gm_l68, (void *)NULL, cx, NULL, t217, t218);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t219 = (uint8_t)((((uint8_t *)&gm_l68))[56] != 0);
                        if (t219) {
                            memmove(((uint8_t *)&F.l26), ((uint8_t *)&gm_l68), 56);
                        } else {
                            void * t220 = F.l0;
                            void * t221 = gm_l1;
                            void * t222 = gm_l21;
                            gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t222) + 72));
                            gm_b0_1 t224 = gm_f_escape_stmt_g02tr5c_sso7d0d((void *)NULL, cx, NULL, t220, t221, t223);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        {
                            void * t225 = F.l0;
                            void * t226 = gm_l22;
                            gm_f_expr_tp86bm9_sso7d0d((void *)&F.l27, (void *)NULL, cx, NULL, t225, t226);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t227 = F.l0;
                        void * t228 = gm_l22;
                        uint8_t t229 = gm_f_diverges_p3okmol(t227, t228);
                        if (t229) {
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
                        {
                            gm_trqfvmjtt4sij t230;
                            gm_f_list_0202sdh_sso7d0d((void *)&t230, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l28 = t230;
                        }
                        {
                            void * t231 = (void *)((uint8_t *)&F.l28);
                            void * t232 = F.l0;
                            void * t233 = gm_l24;
                            gm_t88rcucg1b7uk t234 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t233));
                            void * t235 = gm_l21;
                            gm_tl874t2atnlh3 t236 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t235) + 72));
                            gm_t7b7esi3n9r90 t237;
                            gm_f_load_go4fgkp_sso7d0d((void *)&t237, (void *)NULL, cx, NULL, t232, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l26)), t234, t236);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t238 = gm_f_push_0pgacsj_sso7d0d((void *)NULL, cx, NULL, t231, &t237);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                        gm_l29 = t239;
                        {
                            for (;;) {
                                uint64_t t241 = gm_l29;
                                uint8_t t242 = (t241 > ((uint64_t)1ULL));
                                if (!t242) {
                                    goto gm_lb21;
                                }
                                {
                                    uint64_t t243 = gm_l29;
                                    uint64_t x246 = t243;
                                    uint64_t r244 = (uint64_t)(x246 - ((uint64_t)1ULL)); bool o245 = r244 > x246;
                                    if (o245) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 135, 21);
                                    uint64_t t247 = r244;
                                    gm_l29 = t247;
                                    {
                                        {
                                            void * t248 = GM_LD(void *, ((uint8_t *)&F.l23));
                                            uint64_t t249 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                            uint64_t t250 = gm_l29;
                                            if ((uintptr_t)t250 >= (uintptr_t)(t249)) gm_trap_index((uintptr_t)t250, t249, gm_src273937kcgkuc, 136, 40);
                                            void * t251 = GM_LD(void *, (((uint8_t *)t248) + (uintptr_t)t250 * 8));
                                            uint8_t t252 = GM_LD(uint8_t, ((((uint8_t *)t251) + 8) + 0));
                                            uint8_t t253 = (uint8_t)(t252 == ((uint8_t)19ULL));
                                            if (!t253) {
                                                goto gm_lb25;
                                            }
                                            uint32_t t254 = GM_LD(uint32_t, (((((uint8_t *)t251) + 8) + 8) + 8));
                                            gm_l30 = t254;
                                            void * t255 = F.l0;
                                            void * t256 = GM_LD(void *, ((uint8_t *)&F.l23));
                                            uint64_t t257 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                            uint64_t t258 = gm_l29;
                                            if ((uintptr_t)t258 >= (uintptr_t)(t257)) gm_trap_index((uintptr_t)t258, t257, gm_src273937kcgkuc, 137, 34);
                                            void * t259 = GM_LD(void *, (((uint8_t *)t256) + (uintptr_t)t258 * 8));
                                            gm_t88rcucg1b7uk t260 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t259));
                                            uint32_t t261 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t255, t260);
                                            if (gm_unw.kind) {
                                                goto gm_ll240;
                                            }
                                            gm_l31 = t261;
                                            {
                                                void * t262 = F.l0;
                                                uint32_t t263 = gm_l31;
                                                void * t264 = GM_LD(void *, ((uint8_t *)&F.l28));
                                                uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                uint64_t x269 = t266;
                                                uint64_t r267 = (uint64_t)(x269 - ((uint64_t)1ULL)); bool o268 = r267 > x269;
                                                if (o268) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 138, 48);
                                                uint64_t t270 = r267;
                                                if ((uintptr_t)t270 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t270, t265, gm_src273937kcgkuc, 138, 41);
                                                uint32_t t271 = gm_l30;
                                                gm_t7b7esi3n9r90 t272 = GM_LD(gm_t7b7esi3n9r90, (((uint8_t *)t264) + (uintptr_t)t270 * 48));
                                                gm_tcpisgbff1dqv t273;
                                                GM_ST(uint32_t, (uint8_t *)&t273 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t273 + 8, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t273 + 68, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t273 + 72, 0);
                                                GM_ST(uint32_t, ((uint8_t *)&t273 + 0), t263);
                                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t273 + 16), t272);
                                                GM_ST(uint32_t, ((uint8_t *)&t273 + 64), t271);
                                                void * t274 = gm_l21;
                                                gm_tl874t2atnlh3 t275 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t274) + 72));
                                                gm_t9i5p4vfocfbn t276;
                                                memset(&t276, 0, sizeof t276);
                                                GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)21ULL));
                                                GM_ST(gm_tcpisgbff1dqv, ((uint8_t *)&t276 + 16), t273);
                                                gm_b0_1 t277 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t262, &t276, t275);
                                                if (gm_unw.kind) {
                                                    goto gm_ll240;
                                                }
                                            }
                                            {
                                                void * t278 = (void *)((uint8_t *)&F.l28);
                                                uint32_t t279 = gm_l31;
                                                gm_t7b7esi3n9r90 t280;
                                                memset(&t280, 0, sizeof t280);
                                                GM_ST(uint8_t, ((uint8_t *)&t280 + 0), ((uint8_t)0ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t280 + 16), t279);
                                                gm_b0_1 t281 = gm_f_push_0pgacsj_sso7d0d((void *)NULL, cx, NULL, t278, &t280);
                                                if (gm_unw.kind) {
                                                    goto gm_ll240;
                                                }
                                            }
                                            goto gm_lb24;
                                        }
gm_lb25:;
                                        goto gm_lb21;
                                    }
gm_lb24:;
                                }
gm_lb23:;
                            }
                        }
                        goto gm_ls282;
gm_ll240:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb21; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb23; }
                        }
                        goto gm_lad;
gm_ls282:;
gm_lb21:;
                        {
                            memmove(((uint8_t *)&F.l32), ((uint8_t *)&F.l27), 48);
                        }
                        gm_l34 = ((uint64_t)0ULL);
                        uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                        gm_l33 = t283;
                        {
                            for (;;) {
                                uint64_t t285 = gm_l34;
                                uint64_t t286 = gm_l33;
                                uint8_t t287 = (t285 < t286);
                                if (!t287) {
                                    goto gm_lb26;
                                }
                                {
                                    {
                                        {
                                            uint64_t t288 = gm_l34;
                                            gm_l35 = t288;
                                            {
                                                {
                                                    void * t289 = GM_LD(void *, ((uint8_t *)&F.l23));
                                                    uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                                    uint64_t t291 = gm_l35;
                                                    if ((uintptr_t)t291 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t291, t290, gm_src273937kcgkuc, 144, 43);
                                                    void * t292 = GM_LD(void *, (((uint8_t *)t289) + (uintptr_t)t291 * 8));
                                                    uint8_t t293 = GM_LD(uint8_t, ((((uint8_t *)t292) + 8) + 0));
                                                    uint8_t t294 = (uint8_t)(t293 == ((uint8_t)19ULL));
                                                    if (!t294) {
                                                        goto gm_lb32;
                                                    }
                                                    void * t295 = GM_LD(void *, ((((uint8_t *)t292) + 8) + 8));
                                                    gm_l36 = t295;
                                                    uint32_t t296 = GM_LD(uint32_t, (((((uint8_t *)t292) + 8) + 8) + 8));
                                                    gm_l37 = t296;
                                                    void * t297 = F.l0;
                                                    void * t298 = gm_l36;
                                                    gm_t88rcucg1b7uk t299 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t298));
                                                    uint32_t t300 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t297, t299);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll284;
                                                    }
                                                    gm_l38 = t300;
                                                    {
                                                        void * t301 = F.l0;
                                                        uint32_t t302 = gm_l38;
                                                        void * t303 = GM_LD(void *, ((uint8_t *)&F.l28));
                                                        uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 8));
                                                        uint64_t t305 = GM_LD(uint64_t, (((uint8_t *)&F.l23) + 8));
                                                        uint64_t x308 = t305;
                                                        uint64_t r306 = (uint64_t)(x308 - ((uint64_t)1ULL)); bool o307 = r306 > x308;
                                                        if (o307) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 146, 48);
                                                        uint64_t t309 = r306;
                                                        uint64_t t310 = gm_l35;
                                                        uint64_t x313 = t309;
                                                        uint64_t r311 = (uint64_t)(x313 - t310); bool o312 = r311 > x313;
                                                        if (o312) gm_trap("integer overflow in `-`", gm_src273937kcgkuc, 146, 48);
                                                        uint64_t t314 = r311;
                                                        if ((uintptr_t)t314 >= (uintptr_t)(t304)) gm_trap_index((uintptr_t)t314, t304, gm_src273937kcgkuc, 146, 41);
                                                        uint32_t t315 = gm_l37;
                                                        gm_t7b7esi3n9r90 t316 = GM_LD(gm_t7b7esi3n9r90, (((uint8_t *)t303) + (uintptr_t)t314 * 48));
                                                        gm_t7b7esi3n9r90 t317 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l32));
                                                        gm_t8rrrcunvsibs t318;
                                                        GM_ST(uint32_t, (uint8_t *)&t318 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t318 + 8, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t318 + 68, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t318 + 72, 0);
                                                        GM_ST(uint32_t, ((uint8_t *)&t318 + 0), t302);
                                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t318 + 16), t316);
                                                        GM_ST(uint32_t, ((uint8_t *)&t318 + 64), t315);
                                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t318 + 80), t317);
                                                        void * t319 = gm_l21;
                                                        gm_tl874t2atnlh3 t320 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t319) + 72));
                                                        gm_t9i5p4vfocfbn t321;
                                                        memset(&t321, 0, sizeof t321);
                                                        GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)22ULL));
                                                        GM_ST(gm_t8rrrcunvsibs, ((uint8_t *)&t321 + 16), t318);
                                                        gm_b0_1 t322 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t301, &t321, t320);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll284;
                                                        }
                                                    }
                                                    {
                                                        uint32_t t323 = gm_l38;
                                                        memset(&F.l32, 0, sizeof F.l32);
                                                        GM_ST(uint8_t, ((uint8_t *)&F.l32 + 0), ((uint8_t)0ULL));
                                                        GM_ST(uint32_t, ((uint8_t *)&F.l32 + 16), t323);
                                                    }
                                                    goto gm_lb31;
                                                }
gm_lb32:;
                                                goto gm_lb26;
                                            }
gm_lb31:;
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 143, 17);
                                    }
gm_lb29:;
                                }
gm_lb28:;
                                uint64_t t324 = gm_l34;
                                uint64_t t325 = (uint64_t)((uint64_t)t324 + (uint64_t)((uint64_t)1ULL));
                                gm_l34 = t325;
                            }
                        }
                        goto gm_ls326;
gm_ll284:;
                        if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                        if (gm_unw.kind == GM_BREAK) {
                        gm_unw.kind = GM_NONE; goto gm_lb26; }
                        if (gm_unw.kind == GM_CONTINUE) {
                        gm_unw.kind = GM_NONE; goto gm_lb28; }
                        }
                        goto gm_lad;
gm_ls326:;
gm_lb26:;
                        {
                            void * t327 = F.l0;
                            gm_tlg23kb3oj23s t328 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l26));
                            gm_t7b7esi3n9r90 t329 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l32));
                            gm_t6fp3q71vjrmk t330;
                            GM_ST(uint64_t, (uint8_t *)&t330 + 56, 0);
                            GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t330 + 0), t328);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t330 + 64), t329);
                            void * t331 = gm_l22;
                            gm_tl874t2atnlh3 t332 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t331) + 72));
                            gm_t9i5p4vfocfbn t333;
                            memset(&t333, 0, sizeof t333);
                            GM_ST(uint8_t, ((uint8_t *)&t333 + 0), ((uint8_t)25ULL));
                            GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t333 + 16), t330);
                            gm_b0_1 t334 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t327, &t333, t332);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t335 = F.l0;
                        void * t336 = gm_l21;
                        gm_f_place_oohr45n_sso7d0d((void *)&gm_l69, (void *)NULL, cx, NULL, t335, t336);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t337 = (uint8_t)((((uint8_t *)&gm_l69))[56] != 0);
                    if (t337) {
                        memmove(((uint8_t *)&F.l39), ((uint8_t *)&gm_l69), 56);
                    } else {
                        void * t338 = F.l0;
                        void * t339 = gm_l1;
                        void * t340 = gm_l21;
                        gm_tl874t2atnlh3 t341 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t340) + 72));
                        gm_b0_1 t342 = gm_f_escape_stmt_g02tr5c_sso7d0d((void *)NULL, cx, NULL, t338, t339, t341);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t343 = F.l0;
                        void * t344 = gm_l22;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l40, (void *)NULL, cx, NULL, t343, t344);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t345 = F.l0;
                    void * t346 = gm_l22;
                    uint8_t t347 = gm_f_diverges_p3okmol(t345, t346);
                    if (t347) {
                        gm_l70 = ((uint8_t)1);
                    } else {
                        void * t348 = F.l0;
                        void * t349 = GM_LD(void *, ((uint8_t *)t348));
                        void * t350 = gm_l22;
                        gm_t88rcucg1b7uk t351 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t350));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l71, (void *)NULL, cx, NULL, t349, t351);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t352 = GM_LD(uint64_t, ((uint8_t *)&gm_l71));
                        uint8_t t353 = ((t352 == ((uint64_t)0ULL)));
                        gm_l70 = t353;
                    }
                    uint8_t t354 = gm_l70;
                    if (t354) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    {
                        void * t355 = F.l0;
                        gm_tlg23kb3oj23s t356 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l39));
                        gm_t7b7esi3n9r90 t357 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l40));
                        gm_t6fp3q71vjrmk t358;
                        GM_ST(uint64_t, (uint8_t *)&t358 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t358 + 0), t356);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t358 + 64), t357);
                        void * t359 = gm_l22;
                        gm_tl874t2atnlh3 t360 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t359) + 72));
                        gm_t9i5p4vfocfbn t361;
                        memset(&t361, 0, sizeof t361);
                        GM_ST(uint8_t, ((uint8_t *)&t361 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t361 + 16), t358);
                        gm_b0_1 t362 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t355, &t361, t360);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t363 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t364 = (uint8_t)(t363 == ((uint8_t)3ULL));
                    if (!t364) {
                        goto gm_lb33;
                    }
                    gm_b16_8 t365 = GM_LD(gm_b16_8, (((uint8_t *)t49) + 8));
                    gm_l41 = t365;
                    void * t366 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 16));
                    gm_l42 = t366;
                    {
                        gm_trqfvmjtt4sij t367;
                        gm_f_list_mgqfh8v_sso7d0d((void *)&t367, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l43 = t367;
                    }
                    gm_b16_8 t368 = gm_l41;
                    gm_l44 = t368;
                    gm_l45 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t370 = gm_l45;
                            uint64_t t371 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                            uint8_t t372 = (t370 < t371);
                            if (!t372) {
                                goto gm_lb34;
                            }
                            {
                                void * t373 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                uint64_t t375 = gm_l45;
                                {
                                    {
                                        void * t376 = GM_LD(void *, (((uint8_t *)t373) + (uintptr_t)t375 * 8));
                                        gm_l46 = t376;
                                        uint8_t t377 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l46)) != 0);
                                        if (t377) {
                                            void * t378 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                            gm_l47 = t378;
                                        } else {
                                            void * t379 = (void *)((uint8_t *)&F.l43);
                                            gm_tfonjjajjj3jq t380;
                                            memset(&t380, 0, sizeof t380);
                                            gm_b0_1 t381 = gm_f_push_2v345ri_sso7d0d((void *)NULL, cx, NULL, t379, &t380);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                            goto gm_lb36;
                                        }
                                        void * t382 = F.l0;
                                        void * t383 = gm_l47;
                                        uint8_t t384 = gm_f_bits_field_cdqu5on(t382, t383);
                                        if (t384) {
                                            void * t385 = F.l0;
                                            void * t386 = gm_l1;
                                            void * t387 = gm_l42;
                                            gm_tl874t2atnlh3 t388 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t387) + 72));
                                            gm_b0_1 t389 = gm_f_escape_stmt_g02tr5c_sso7d0d((void *)NULL, cx, NULL, t385, t386, t388);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                            F.ret = GM_ZERO(gm_b0_1);
                                            goto gm_fret;
                                        }
                                        {
                                            void * t390 = (void *)((uint8_t *)&F.l43);
                                            void * t391 = F.l0;
                                            void * t392 = gm_l47;
                                            gm_f_place_oohr45n_sso7d0d((void *)&gm_l73, (void *)NULL, cx, NULL, t391, t392);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                            uint8_t t393 = (uint8_t)((((uint8_t *)&gm_l73))[56] != 0);
                                            if (t393) {
                                                memmove(((uint8_t *)&gm_l72), ((uint8_t *)&gm_l73), 56);
                                            } else {
                                                void * t394 = F.l0;
                                                void * t395 = gm_l1;
                                                void * t396 = gm_l42;
                                                gm_tl874t2atnlh3 t397 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t396) + 72));
                                                gm_b0_1 t398 = gm_f_escape_stmt_g02tr5c_sso7d0d((void *)NULL, cx, NULL, t394, t395, t397);
                                                if (gm_unw.kind) {
                                                    goto gm_ll369;
                                                }
                                                F.ret = GM_ZERO(gm_b0_1);
                                                goto gm_fret;
                                            }
                                            gm_tlg23kb3oj23s t399 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&gm_l72));
                                            gm_tfonjjajjj3jq t400;
                                            GM_ST(uint8_t, (uint8_t *)&t400 + 57, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t400 + 58, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t400 + 60, 0);
                                            GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t400), t399);
                                            ((uint8_t *)&t400)[56] = 1;
                                            gm_b0_1 t401 = gm_f_push_2v345ri_sso7d0d((void *)NULL, cx, NULL, t390, &t400);
                                            if (gm_unw.kind) {
                                                goto gm_ll369;
                                            }
                                        }
                                        goto gm_lb37;
                                    }
gm_lb38:;
                                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 164, 13);
                                }
gm_lb37:;
                            }
gm_lb36:;
                            uint64_t t402 = gm_l45;
                            uint64_t t403 = (uint64_t)((uint64_t)t402 + (uint64_t)((uint64_t)1ULL));
                            gm_l45 = t403;
                        }
                    }
                    goto gm_ls404;
gm_ll369:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                    if (gm_unw.kind == GM_BREAK) {
                    gm_unw.kind = GM_NONE; goto gm_lb34; }
                    if (gm_unw.kind == GM_CONTINUE) {
                    gm_unw.kind = GM_NONE; goto gm_lb36; }
                    }
                    goto gm_lad;
gm_ls404:;
gm_lb34:;
                    {
                        void * t405 = F.l0;
                        void * t406 = gm_l42;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l48, (void *)NULL, cx, NULL, t405, t406);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t407 = F.l0;
                    void * t408 = gm_l42;
                    uint8_t t409 = gm_f_diverges_p3okmol(t407, t408);
                    if (t409) {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
                    void * t410 = F.l0;
                    void * t411 = gm_l42;
                    gm_t88rcucg1b7uk t412 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t411));
                    uint32_t t413 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t410, t412);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l49 = t413;
                    {
                        void * t414 = F.l0;
                        uint32_t t415 = gm_l49;
                        gm_tlg23kb3oj23s t416;
                        gm_f_local_place_qnf3mb2((void *)&t416, t415);
                        gm_t7b7esi3n9r90 t417 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l48));
                        gm_t6fp3q71vjrmk t418;
                        GM_ST(uint64_t, (uint8_t *)&t418 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t418 + 0), t416);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t418 + 64), t417);
                        void * t419 = gm_l42;
                        gm_tl874t2atnlh3 t420 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t419) + 72));
                        gm_t9i5p4vfocfbn t421;
                        memset(&t421, 0, sizeof t421);
                        GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t421 + 16), t418);
                        gm_b0_1 t422 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t414, &t421, t420);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t423 = F.l0;
                        void * t424 = GM_LD(void *, ((uint8_t *)t423));
                        void * t425 = gm_l42;
                        gm_t88rcucg1b7uk t426 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t425));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l74, (void *)NULL, cx, NULL, t424, t426);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t427 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l74) + 16));
                    gm_l50 = t427;
                    {
                        {
                            void * t428 = F.l0;
                            void * t429 = GM_LD(void *, ((uint8_t *)t428));
                            void * t430 = (void *)(((uint8_t *)t429) + 8);
                            void * t431 = gm_l42;
                            gm_t88rcucg1b7uk t432 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t431));
                            gm_f_kind_jcnt4hm((void *)&gm_l75, t430, GM_CONV(gm_csguankko4lmhd, t432));
                            uint8_t t433 = GM_LD(uint8_t, (((uint8_t *)&gm_l75) + 0));
                            uint8_t t434 = (uint8_t)(t433 == ((uint8_t)12ULL));
                            if (!t434) {
                                goto gm_lb40;
                            }
                            gm_b16_8 t435 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l75) + 8));
                            gm_l51 = t435;
                            gm_b16_8 t436 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                            gm_b16_8 t437 = GM_LD(gm_b16_8, ((uint8_t *)&t436));
                            gm_l52 = t437;
                            gm_l53 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t439 = gm_l53;
                                    uint64_t t440 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                    uint8_t t441 = (t439 < t440);
                                    if (!t441) {
                                        goto gm_lb41;
                                    }
                                    {
                                        {
                                            uint64_t t442 = gm_l53;
                                            void * t443 = GM_LD(void *, ((uint8_t *)&gm_l52));
                                            uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)&gm_l52) + 8));
                                            uint64_t t445 = gm_l53;
                                            gm_tfonjjajjj3jq t446 = GM_LD(gm_tfonjjajjj3jq, (((uint8_t *)t443) + (uintptr_t)t445 * 64));
                                            GM_ST(uint64_t, ((uint8_t *)&gm_l76 + 0), t442);
                                            GM_ST(gm_tfonjjajjj3jq, ((uint8_t *)&gm_l76 + 8), t446);
                                        }
                                        {
                                            {
                                                uint64_t t447 = GM_LD(uint64_t, ((uint8_t *)&gm_l76));
                                                gm_l54 = t447;
                                                {
                                                    memmove(((uint8_t *)&F.l55), (((uint8_t *)&gm_l76) + 8), 64);
                                                }
                                                uint8_t t448 = (uint8_t)((((uint8_t *)&F.l55))[56] != 0);
                                                if (t448) {
                                                    memmove(((uint8_t *)&F.l56), ((uint8_t *)&F.l55), 56);
                                                } else {
                                                    goto gm_lb43;
                                                }
                                                {
                                                    void * t449 = F.l0;
                                                    void * t450 = GM_LD(void *, ((uint8_t *)t449));
                                                    void * t451 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                                    uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                                    uint64_t t453 = gm_l54;
                                                    if ((uintptr_t)t453 >= (uintptr_t)(t452)) gm_trap_index((uintptr_t)t453, t452, gm_src273937kcgkuc, 186, 32);
                                                    gm_t88rcucg1b7uk t454 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t451) + (uintptr_t)t453 * 4));
                                                    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l77, (void *)NULL, cx, NULL, t450, t454);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                }
                                                uint64_t t455 = GM_LD(uint64_t, ((uint8_t *)&gm_l77));
                                                uint8_t t456 = ((t455 == ((uint64_t)0ULL)));
                                                if (t456) {
                                                    goto gm_lb43;
                                                }
                                                {
                                                    void * t457 = F.l0;
                                                    uint32_t t458 = gm_l49;
                                                    gm_tlg23kb3oj23s t459;
                                                    gm_f_local_place_qnf3mb2((void *)&t459, t458);
                                                    uint64_t t460 = gm_l54;
                                                    if (!((uint64_t)(t460) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src273937kcgkuc, 187, 61);
                                                    uint32_t t461 = (uint32_t)t460;
                                                    void * t462 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                    uint64_t t463 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                    uint64_t t464 = gm_l54;
                                                    if ((uintptr_t)t464 >= (uintptr_t)(t463)) gm_trap_index((uintptr_t)t464, t463, gm_src273937kcgkuc, 187, 72);
                                                    uint64_t t465 = GM_LD(uint64_t, (((uint8_t *)t462) + (uintptr_t)t464 * 8));
                                                    gm_tb31k5l794t7p t466;
                                                    GM_ST(uint32_t, (uint8_t *)&t466 + 4, 0);
                                                    GM_ST(uint32_t, ((uint8_t *)&t466 + 0), t461);
                                                    GM_ST(uint64_t, ((uint8_t *)&t466 + 8), t465);
                                                    gm_tfqmtuprvunod t467;
                                                    memset(&t467, 0, sizeof t467);
                                                    GM_ST(uint8_t, ((uint8_t *)&t467 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t467 + 16), t466);
                                                    gm_tlg23kb3oj23s t468;
                                                    gm_f_project_6hpd48e_sso7d0d((void *)&t468, (void *)NULL, cx, NULL, &t459, &t467);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                    void * t469 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                                    uint64_t t470 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                                    uint64_t t471 = gm_l54;
                                                    if ((uintptr_t)t471 >= (uintptr_t)(t470)) gm_trap_index((uintptr_t)t471, t470, gm_src273937kcgkuc, 187, 83);
                                                    gm_t88rcucg1b7uk t472 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t469) + (uintptr_t)t471 * 4));
                                                    void * t473 = gm_l42;
                                                    gm_tl874t2atnlh3 t474 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t473) + 72));
                                                    gm_f_load_go4fgkp_sso7d0d((void *)&F.l57, (void *)NULL, cx, NULL, t457, &t468, t472, t474);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                }
                                                {
                                                    void * t475 = F.l0;
                                                    gm_tlg23kb3oj23s t476 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l56));
                                                    gm_t7b7esi3n9r90 t477 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l57));
                                                    gm_t6fp3q71vjrmk t478;
                                                    GM_ST(uint64_t, (uint8_t *)&t478 + 56, 0);
                                                    GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t478 + 0), t476);
                                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t478 + 64), t477);
                                                    void * t479 = gm_l42;
                                                    gm_tl874t2atnlh3 t480 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t479) + 72));
                                                    gm_t9i5p4vfocfbn t481;
                                                    memset(&t481, 0, sizeof t481);
                                                    GM_ST(uint8_t, ((uint8_t *)&t481 + 0), ((uint8_t)25ULL));
                                                    GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t481 + 16), t478);
                                                    gm_b0_1 t482 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t475, &t481, t480);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll438;
                                                    }
                                                }
                                                goto gm_lb44;
                                            }
gm_lb45:;
                                            gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 184, 13);
                                        }
gm_lb44:;
                                    }
gm_lb43:;
                                    uint64_t t483 = gm_l53;
                                    uint64_t t484 = (uint64_t)((uint64_t)t483 + (uint64_t)((uint64_t)1ULL));
                                    gm_l53 = t484;
                                }
                            }
                            goto gm_ls485;
gm_ll438:;
                            if (gm_unw.frame == &F.h && gm_unw.label == 5) {
                            if (gm_unw.kind == GM_BREAK) {
                            gm_unw.kind = GM_NONE; goto gm_lb41; }
                            if (gm_unw.kind == GM_CONTINUE) {
                            gm_unw.kind = GM_NONE; goto gm_lb43; }
                            }
                            goto gm_lad;
gm_ls485:;
gm_lb41:;
                            goto gm_lb39;
                        }
gm_lb40:;
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb39:;
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t486 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t487 = (uint8_t)(t486 == ((uint8_t)4ULL));
                    if (!t487) {
                        goto gm_lb46;
                    }
                    void * t488 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    gm_l58 = t488;
                    void * t489 = F.l0;
                    void * t490 = gm_l58;
                    gm_t7b7esi3n9r90 t491;
                    gm_f_expr_tp86bm9_sso7d0d((void *)&t491, (void *)NULL, cx, NULL, t489, t490);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb46:;
                {
                    uint8_t t492 = GM_LD(uint8_t, (((uint8_t *)t49) + 0));
                    uint8_t t493 = (uint8_t)(t492 == ((uint8_t)5ULL));
                    if (!t493) {
                        goto gm_lb47;
                    }
                    uint8_t t494 = GM_LD(uint8_t, (((uint8_t *)t49) + 8));
                    gm_l59 = t494;
                    void * t495 = GM_LD(void *, ((((uint8_t *)t49) + 8) + 8));
                    F.l60 = t495;
                    void * t496 = F.l0;
                    gm_closure t497 = ((gm_closure){(void *)gm_f_fn_ojgkr7b, (void *)&F.h, cx});
                    gm_b16_8 t498 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t496, t497);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l61 = t498;
                    {
                        void * t499 = F.l0;
                        uint8_t t500 = gm_l59;
                        gm_b16_8 t501 = gm_l61;
                        gm_thervm8j23qet t502;
                        GM_ST(uint8_t, (uint8_t *)&t502 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t502 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t502 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t502 + 0), t500);
                        GM_ST(gm_b16_8, ((uint8_t *)&t502 + 8), t501);
                        void * t503 = F.l60;
                        gm_tl874t2atnlh3 t504 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t503) + 72));
                        gm_t9i5p4vfocfbn t505;
                        memset(&t505, 0, sizeof t505);
                        GM_ST(uint8_t, ((uint8_t *)&t505 + 0), ((uint8_t)33ULL));
                        GM_ST(gm_thervm8j23qet, ((uint8_t *)&t505 + 16), t502);
                        gm_b0_1 t506 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t499, &t505, t504);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb47:;
                gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 80, 5);
            }
        }
gm_lb1:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stmts_ctl06qt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmts_ctl06qt F;
    void * gm_l0; /* lw */
    void * gm_l1; /* b */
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
                        if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_src273937kcgkuc, 76, 40);
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 32);
                        gm_b0_1 t19 = gm_f_stmt_k90qtjr((void *)NULL, cx, NULL, t13, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 76, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stmts_ctl06qt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_stmts_ctl06qt F;
    void * gm_l0; /* lw */
    void * gm_l1; /* b */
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
                        if ((uintptr_t)t17 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t17, t16, gm_src273937kcgkuc, 76, 40);
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 32);
                        gm_b0_1 t19 = gm_f_stmt_k90qtjr_sso7d0d((void *)NULL, cx, NULL, t13, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 76, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l3;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_store_result_fiq5f1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, void * a2) {
    struct gm_fr_store_result_fiq5f1j F;
    void * gm_l0; /* lw */
    gm_t9805qtonbsag gm_l1; /* res */
    void * gm_l2; /* e */
    uint32_t gm_l4; /* r */
    GM_STACK_CHECK(&F, 522u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l2;
        gm_f_expr_tp86bm9((void *)&F.l3, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l1))[4] != 0);
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_l4 = t5;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l2;
    uint8_t t8 = gm_f_diverges_p3okmol(t6, t7);
    if (t8) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t9 = gm_l0;
        uint32_t t10 = gm_l4;
        gm_tlg23kb3oj23s t11;
        gm_f_local_place_qnf3mb2((void *)&t11, t10);
        gm_t7b7esi3n9r90 t12 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l3));
        gm_t6fp3q71vjrmk t13;
        GM_ST(uint64_t, (uint8_t *)&t13 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t13 + 0), t11);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t13 + 64), t12);
        void * t14 = gm_l2;
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t14) + 72));
        gm_t9i5p4vfocfbn t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t16 + 16), t13);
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
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_try_expr_2gjs5f7 F;
    uint32_t gm_l4; /* target */
    uint32_t gm_l8; /* present */
    gm_b16_8 gm_l11; /* fail */
    GM_STACK_CHECK(&F, 1502u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_t9805qtonbsag gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    gm_tfonjjajjj3jq gm_l14;
    gm_tbccvikg6b96e gm_l15;
    void * t5 = F.l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    F.l3 = t6;
    void * t7 = F.l3;
    void * t8 = F.l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 8));
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
    gm_t9805qtonbsag t11 = gm_f_ancestor_o28bfm6(t7, t9, t10);
    gm_l12 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
    if (t12) {
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
        gm_l4 = t13;
    } else {
        void * t14 = F.l0;
        void * t15 = F.l1;
        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t16 = F.l3;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 440));
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 440) + 8));
    uint32_t t19 = gm_l4;
    if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src273937kcgkuc, 405, 12);
    gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t17) + (uintptr_t)t19 * 200) + 56));
    F.l5 = t20;
    {
        void * t21 = F.l3;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l13, t22, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)14ULL));
            if (!t26) {
                goto gm_lb2;
            }
            F.l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            F.l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 406, 18);
    }
gm_lb1:;
    {
        void * t27 = F.l0;
        void * t28 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_f_operand_place_cdle4ls((void *)&gm_l14, (void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l14))[56] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)&gm_l14), 56);
    } else {
        void * t30 = F.l0;
        void * t31 = F.l1;
        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t30, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t32 = F.l0;
    void * t33 = F.l3;
    void * t34 = (void *)(((uint8_t *)t33) + 8);
    gm_t88rcucg1b7uk t35 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t36 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t32, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t36;
    {
        void * t37 = F.l0;
        uint32_t t38 = gm_l8;
        uint8_t t39 = F.l6;
        gm_tlg23kb3oj23s t40 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l7));
        gm_t3349g713hmcr t41;
        GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t41 + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 68, 0);
        GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t38);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t41 + 8), t40);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 64), t39);
        void * t42 = F.l1;
        gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + 72));
        gm_t9i5p4vfocfbn t44;
        memset(&t44, 0, sizeof t44);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)23ULL));
        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t44 + 16), t41);
        gm_b0_1 t45 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t37, &t44, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t46 = F.l0;
    void * t47 = GM_LD(void *, ((uint8_t *)&F.l2));
    gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
    uint64_t t49 = gm_f_payload_off_o6q9s7n((void *)NULL, cx, NULL, t46, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l9 = t49;
    gm_closure t50 = ((gm_closure){(void *)gm_f_leave_h31n044, (void *)&F.h, cx});
    F.l10 = t50;
    void * t51 = F.l0;
    gm_closure t52 = ((gm_closure){(void *)gm_f_fn_114lrf9, (void *)&F.h, cx});
    gm_b16_8 t53 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t53;
    {
        void * t54 = F.l0;
        uint32_t t55 = gm_l8;
        gm_t7b7esi3n9r90 t56;
        memset(&t56, 0, sizeof t56);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 16), t55);
        gm_b16_8 t57 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t58 = gm_l11;
        gm_t1s3s9ds8udn4 t59;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t59 + 0), t56);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 48), t57);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 64), t58);
        void * t60 = F.l1;
        gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t60) + 72));
        gm_t9i5p4vfocfbn t62;
        memset(&t62, 0, sizeof t62);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t62 + 16), t59);
        gm_b0_1 t63 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t54, &t62, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t64 = F.l3;
        void * t65 = F.l1;
        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
        gm_f_layout_a5ovnrm((void *)&gm_l15, (void *)NULL, cx, NULL, t64, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t67 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
    uint8_t t68 = ((t67 == ((uint64_t)0ULL)));
    if (t68) {
        void * t69 = F.l1;
        gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t69));
        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t70));
        goto gm_fdone;
    }
    {
        void * t71 = F.l0;
        uint64_t t72 = F.l9;
        void * t73 = F.l1;
        gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t73));
        gm_tlcm4lvu3g1a8 t75;
        GM_ST(uint32_t, (uint8_t *)&t75 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t75 + 0), t72);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t75 + 8), t74);
        gm_tfqmtuprvunod t76;
        memset(&t76, 0, sizeof t76);
        GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)4ULL));
        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t76 + 16), t75);
        gm_tlg23kb3oj23s t77;
        gm_f_project_6hpd48e((void *)&t77, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l7)), &t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t78 = F.l1;
        gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t78));
        void * t80 = F.l1;
        gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t80) + 72));
        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t71, &t77, t79, t81);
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
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_try_expr_2gjs5f7 F;
    uint32_t gm_l4; /* target */
    uint32_t gm_l8; /* present */
    gm_b16_8 gm_l11; /* fail */
    GM_STACK_CHECK(&F, 1502u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_t9805qtonbsag gm_l12;
    gm_tlehlk3mrhb8h gm_l13;
    gm_tfonjjajjj3jq gm_l14;
    gm_tbccvikg6b96e gm_l15;
    void * t5 = F.l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    F.l3 = t6;
    void * t7 = F.l3;
    void * t8 = F.l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 8));
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&F.l2) + 16));
    gm_t9805qtonbsag t11 = gm_f_ancestor_o28bfm6(t7, t9, t10);
    gm_l12 = t11;
    uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
    if (t12) {
        uint32_t t13 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
        gm_l4 = t13;
    } else {
        void * t14 = F.l0;
        void * t15 = F.l1;
        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t16 = F.l3;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 440));
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 440) + 8));
    uint32_t t19 = gm_l4;
    if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_src273937kcgkuc, 405, 12);
    gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t17) + (uintptr_t)t19 * 200) + 56));
    F.l5 = t20;
    {
        void * t21 = F.l3;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l13, t22, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l13) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)14ULL));
            if (!t26) {
                goto gm_lb2;
            }
            F.l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            F.l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src273937kcgkuc, 406, 18);
    }
gm_lb1:;
    {
        void * t27 = F.l0;
        void * t28 = GM_LD(void *, ((uint8_t *)&F.l2));
        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l14))[56] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)&gm_l14), 56);
    } else {
        void * t30 = F.l0;
        void * t31 = F.l1;
        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t30, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t32 = F.l0;
    void * t33 = F.l3;
    void * t34 = (void *)(((uint8_t *)t33) + 8);
    gm_t88rcucg1b7uk t35 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t36 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t32, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t36;
    {
        void * t37 = F.l0;
        uint32_t t38 = gm_l8;
        uint8_t t39 = F.l6;
        gm_tlg23kb3oj23s t40 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l7));
        gm_t3349g713hmcr t41;
        GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t41 + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 68, 0);
        GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t38);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t41 + 8), t40);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 64), t39);
        void * t42 = F.l1;
        gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + 72));
        gm_t9i5p4vfocfbn t44;
        memset(&t44, 0, sizeof t44);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)23ULL));
        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t44 + 16), t41);
        gm_b0_1 t45 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t37, &t44, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t46 = F.l0;
    void * t47 = GM_LD(void *, ((uint8_t *)&F.l2));
    gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
    uint64_t t49 = gm_f_payload_off_o6q9s7n_sso7d0d((void *)NULL, cx, NULL, t46, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l9 = t49;
    gm_closure t50 = ((gm_closure){(void *)gm_f_leave_h31n044, (void *)&F.h, cx});
    F.l10 = t50;
    void * t51 = F.l0;
    gm_closure t52 = ((gm_closure){(void *)gm_f_fn_114lrf9, (void *)&F.h, cx});
    gm_b16_8 t53 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t53;
    {
        void * t54 = F.l0;
        uint32_t t55 = gm_l8;
        gm_t7b7esi3n9r90 t56;
        memset(&t56, 0, sizeof t56);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t56 + 16), t55);
        gm_b16_8 t57 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t58 = gm_l11;
        gm_t1s3s9ds8udn4 t59;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t59 + 0), t56);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 48), t57);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 64), t58);
        void * t60 = F.l1;
        gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t60) + 72));
        gm_t9i5p4vfocfbn t62;
        memset(&t62, 0, sizeof t62);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t62 + 16), t59);
        gm_b0_1 t63 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t54, &t62, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t64 = F.l3;
        void * t65 = F.l1;
        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t64, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t67 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
    uint8_t t68 = ((t67 == ((uint64_t)0ULL)));
    if (t68) {
        void * t69 = F.l1;
        gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t69));
        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t70));
        goto gm_fdone;
    }
    {
        void * t71 = F.l0;
        uint64_t t72 = F.l9;
        void * t73 = F.l1;
        gm_t88rcucg1b7uk t74 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t73));
        gm_tlcm4lvu3g1a8 t75;
        GM_ST(uint32_t, (uint8_t *)&t75 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t75 + 0), t72);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t75 + 8), t74);
        gm_tfqmtuprvunod t76;
        memset(&t76, 0, sizeof t76);
        GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)4ULL));
        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t76 + 16), t75);
        gm_tlg23kb3oj23s t77;
        gm_f_project_6hpd48e_sso7d0d((void *)&t77, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l7)), &t76);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t78 = F.l1;
        gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t78));
        void * t80 = F.l1;
        gm_tl874t2atnlh3 t81 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t80) + 72));
        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t71, &t77, t79, t81);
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
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_with_expr_g16bcnu F;
    void * gm_l1; /* e */
    void * gm_l5; /* st */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* install */
    gm_b16_8 gm_l9; /* body */
    GM_STACK_CHECK(&F, 922u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * t7 = F.l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    F.l3 = t8;
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 24)) != 0);
            if (!t9) {
                goto gm_lb2;
            }
            void * t10 = GM_LD(void *, (((uint8_t *)&F.l2) + 24));
            gm_l5 = t10;
            {
                void * t11 = F.l0;
                void * t12 = gm_l5;
                gm_t7b7esi3n9r90 t13;
                gm_f_expr_tp86bm9((void *)&t13, (void *)NULL, cx, NULL, t11, t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&F.l4 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l4), t13);
                ((uint8_t *)&F.l4)[48] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t14 = F.l0;
    void * t15 = gm_l1;
    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t15));
    gm_t9805qtonbsag t17 = gm_f_result_local_pp1s755((void *)NULL, cx, NULL, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t17;
    void * t18 = F.l0;
    uint32_t t19 = gm_f_label_3373lil(t18);
    gm_l7 = t19;
    {
        void * t20 = F.l0;
        void * t21 = (void *)(((uint8_t *)t20) + 144);
        uint32_t t22 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        uint32_t t23 = gm_l7;
        uint32_t t24 = gm_l7;
        gm_t9805qtonbsag t25 = F.l6;
        gm_tp4rm55bg84ue t26;
        GM_ST(uint32_t, ((uint8_t *)&t26 + 0), t22);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 4), t23);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 8), t24);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t26 + 12), t25);
        gm_b0_1 t27 = gm_f_push_e2qt8as((void *)NULL, cx, NULL, t21, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t29 = F.l0;
            uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t29) + 192) + 8));
            uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
            uint64_t t32 = (uint64_t)t31;
            uint8_t t33 = (t30 <= t32);
            if (!t33) {
                goto gm_lb3;
            }
            {
                void * t34 = F.l0;
                void * t35 = (void *)(((uint8_t *)t34) + 192);
                gm_t9805qtonbsag t36;
                memset(&t36, 0, sizeof t36);
                gm_b0_1 t37 = gm_f_push_r4haklv((void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_ll28;
                }
            }
gm_lb5:;
        }
    }
    goto gm_ls38;
gm_ll28:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb5; }
    }
    goto gm_lad;
gm_ls38:;
gm_lb3:;
    void * t39 = F.l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 192));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 192) + 8));
    uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_src273937kcgkuc, 457, 5);
    gm_t9805qtonbsag t43 = F.l6;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t40) + (uintptr_t)t42 * 8), t43);
    void * t44 = F.l0;
    gm_closure t45 = ((gm_closure){(void *)gm_f_fn_p46os9k, (void *)&F.h, cx});
    gm_b16_8 t46 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t44, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t46;
    void * t47 = F.l0;
    gm_closure t48 = ((gm_closure){(void *)gm_f_fn_e2gqq97, (void *)&F.h, cx});
    gm_b16_8 t49 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t49;
    {
        void * t50 = F.l0;
        uint32_t t51 = gm_l7;
        uint32_t t52 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        gm_b16_8 t53 = gm_l8;
        gm_b16_8 t54 = gm_l9;
        gm_tf8kfhcnval78 t55 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l4));
        gm_tvdggnhat0k99 t56;
        GM_ST(uint64_t, (uint8_t *)&t56 + 24, 0);
        GM_ST(uint32_t, ((uint8_t *)&t56 + 0), t51);
        GM_ST(uint32_t, ((uint8_t *)&t56 + 4), t52);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 8), t53);
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t56 + 32), t55);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 96), t54);
        void * t57 = gm_l1;
        gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t57) + 72));
        gm_t9i5p4vfocfbn t59;
        memset(&t59, 0, sizeof t59);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)37ULL));
        GM_ST(gm_tvdggnhat0k99, ((uint8_t *)&t59 + 16), t56);
        gm_b0_1 t60 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t50, &t59, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t61 = F.l0;
        gm_t9805qtonbsag t62 = F.l6;
        void * t63 = gm_l1;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t63));
        void * t65 = gm_l1;
        gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
        gm_f_read_result_8csahoh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t61, t62, t64, t66);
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
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_with_expr_g16bcnu F;
    void * gm_l1; /* e */
    void * gm_l5; /* st */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* install */
    gm_b16_8 gm_l9; /* body */
    GM_STACK_CHECK(&F, 922u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    void * t7 = F.l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    F.l3 = t8;
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l2) + 24)) != 0);
            if (!t9) {
                goto gm_lb2;
            }
            void * t10 = GM_LD(void *, (((uint8_t *)&F.l2) + 24));
            gm_l5 = t10;
            {
                void * t11 = F.l0;
                void * t12 = gm_l5;
                gm_t7b7esi3n9r90 t13;
                gm_f_expr_tp86bm9_sso7d0d((void *)&t13, (void *)NULL, cx, NULL, t11, t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&F.l4 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l4), t13);
                ((uint8_t *)&F.l4)[48] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t14 = F.l0;
    void * t15 = gm_l1;
    gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t15));
    gm_t9805qtonbsag t17 = gm_f_result_local_pp1s755_sso7d0d((void *)NULL, cx, NULL, t14, t16);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t17;
    void * t18 = F.l0;
    uint32_t t19 = gm_f_label_3373lil(t18);
    gm_l7 = t19;
    {
        void * t20 = F.l0;
        void * t21 = (void *)(((uint8_t *)t20) + 144);
        uint32_t t22 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        uint32_t t23 = gm_l7;
        uint32_t t24 = gm_l7;
        gm_t9805qtonbsag t25 = F.l6;
        gm_tp4rm55bg84ue t26;
        GM_ST(uint32_t, ((uint8_t *)&t26 + 0), t22);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 4), t23);
        GM_ST(uint32_t, ((uint8_t *)&t26 + 8), t24);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t26 + 12), t25);
        gm_b0_1 t27 = gm_f_push_e2qt8as_sso7d0d((void *)NULL, cx, NULL, t21, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t29 = F.l0;
            uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t29) + 192) + 8));
            uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
            uint64_t t32 = (uint64_t)t31;
            uint8_t t33 = (t30 <= t32);
            if (!t33) {
                goto gm_lb3;
            }
            {
                void * t34 = F.l0;
                void * t35 = (void *)(((uint8_t *)t34) + 192);
                gm_t9805qtonbsag t36;
                memset(&t36, 0, sizeof t36);
                gm_b0_1 t37 = gm_f_push_r4haklv_sso7d0d((void *)NULL, cx, NULL, t35, t36);
                if (gm_unw.kind) {
                    goto gm_ll28;
                }
            }
gm_lb5:;
        }
    }
    goto gm_ls38;
gm_ll28:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb5; }
    }
    goto gm_lad;
gm_ls38:;
gm_lb3:;
    void * t39 = F.l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 192));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 192) + 8));
    uint32_t t42 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_src273937kcgkuc, 457, 5);
    gm_t9805qtonbsag t43 = F.l6;
    GM_ST(gm_t9805qtonbsag, (((uint8_t *)t40) + (uintptr_t)t42 * 8), t43);
    void * t44 = F.l0;
    gm_closure t45 = ((gm_closure){(void *)gm_f_fn_p46os9k, (void *)&F.h, cx});
    gm_b16_8 t46 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t44, t45);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t46;
    void * t47 = F.l0;
    gm_closure t48 = ((gm_closure){(void *)gm_f_fn_e2gqq97, (void *)&F.h, cx});
    gm_b16_8 t49 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t47, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t49;
    {
        void * t50 = F.l0;
        uint32_t t51 = gm_l7;
        uint32_t t52 = GM_LD(uint32_t, ((uint8_t *)&F.l2));
        gm_b16_8 t53 = gm_l8;
        gm_b16_8 t54 = gm_l9;
        gm_tf8kfhcnval78 t55 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l4));
        gm_tvdggnhat0k99 t56;
        GM_ST(uint64_t, (uint8_t *)&t56 + 24, 0);
        GM_ST(uint32_t, ((uint8_t *)&t56 + 0), t51);
        GM_ST(uint32_t, ((uint8_t *)&t56 + 4), t52);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 8), t53);
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t56 + 32), t55);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 96), t54);
        void * t57 = gm_l1;
        gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t57) + 72));
        gm_t9i5p4vfocfbn t59;
        memset(&t59, 0, sizeof t59);
        GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)37ULL));
        GM_ST(gm_tvdggnhat0k99, ((uint8_t *)&t59 + 16), t56);
        gm_b0_1 t60 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t50, &t59, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t61 = F.l0;
        gm_t9805qtonbsag t62 = F.l6;
        void * t63 = gm_l1;
        gm_t88rcucg1b7uk t64 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t63));
        void * t65 = gm_l1;
        gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
        gm_f_read_result_8csahoh_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t61, t62, t64, t66);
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
